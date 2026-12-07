#!/usr/bin/env python3
"""Persistent Vulkan Stochastic Miner & Evolutionary DSL Breeder for BlendRay.

Keeps llama-server.exe hot on the GPU (with CPU fallback), samples stochastic DSL candidates
across diverse temperatures/seeds, evaluates all candidates cleanly in one GPU pass via
BlendRay.exe --eval-sdf-batch, evolves top candidates via subtree crossover + jitter,
and mines 3 ready-to-train JSONL datasets (SFT winners, DPO preference pairs, Auto-Repair pairs)
plus an interactive 4-view HTML gallery.
"""

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import copy
import html
import json
import os
import random
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
if SCRIPT_DIR not in sys.path:
    sys.path.insert(0, SCRIPT_DIR)

from layout_solver import MATERIAL_PRESETS, solve_layout  # noqa: E402
from reward_critic import VisionCritic, score_candidate  # noqa: E402
from sdf_generator import (  # noqa: E402
    SYSTEM_PROMPT,
    _discover_gguf,
    extract_json_text,
    validate_and_normalize_schematic,
)

DEFAULT_PROMPT_BANK = [
    "Glowing gothic chalice with dark metal crown spikes and amethyst crystal orb",
    "Purple stylized octopus merchant with gold belt and glowing cyan eyes",
    "Ancient Japanese vermilion torii shrine gate on stone plinths",
    "Copper espresso coffee maker with pressure gauge and porcelain cup",
    "Sleek cyberpunk hoverbike racer with glowing cyan thrusters",
    "Clockwork brass standing floor telescope on oak tripod",
    "Alchemist glowing emerald potion flask with cork stopper and gold collar",
    "Crystal stone golem guardian with glowing amethyst shoulder shards",
    "Classic walnut rocking chair with red quilted cushion",
    "Victorian wrought-iron street lantern glowing with warm amber flame",
    "Three-tier temple pagoda with crimson roofs and golden finial spire",
    "Racing Formula car with rear spoiler and silver rims",
    "Armored medieval paladin sword with winged gold crossguard and ruby pommel",
    "Cozy timber log cabin with chimney and glowing warm windows",
    "Glowing fusion gyro reactor inside dual rotating metal rings",
    "Bonsai cherry blossom tree in glazed blue ceramic pot",
    "Cute rounded white companion robot with glowing cyan visor and antenna",
    "Steampunk grandfather clock with brass pendulum and glowing dial",
    "Glass display cabinet holding a golden championship trophy",
    "Articulated modern desk lamp in walnut wood and brushed brass",
]


def _pick_free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return int(s.getsockname()[1])


def _discover_llama_server(script_dir: str) -> str:
    for nm in ("llama-server.exe", "llama-server"):
        p = os.path.join(script_dir, "llama_bin", nm)
        if os.path.isfile(p):
            return p
    return ""


def _discover_blendray_exe(script_dir: str) -> str:
    root = os.path.abspath(os.path.join(script_dir, "..", ".."))
    for cand in (
        os.path.join(root, "native", "build", "BlendRay.exe"),
        os.path.join(root, "BlendRay.exe"),
    ):
        if os.path.isfile(cand):
            return cand
    return ""


class LlamaServerSession:
    """Manages a persistent llama-server.exe process on 127.0.0.1."""

    def __init__(self, gguf_path: str, parallel_slots: int = 4, ctx_size: int = 4096):
        self.server_exe = _discover_llama_server(SCRIPT_DIR)
        if not self.server_exe:
            raise RuntimeError("llama-server.exe not found in plugins/ai_worker/llama_bin/. Run setup_local_llm.ps1.")
        self.model_path = _discover_gguf(SCRIPT_DIR, gguf_path)
        if not self.model_path:
            raise RuntimeError("No .gguf model found in plugins/ai_worker/models/.")
        self.parallel_slots = max(1, parallel_slots)
        self.ctx_size = max(ctx_size, 2560 * self.parallel_slots)
        self.port = 0
        self.proc = None
        self._err_fp = None

    def __enter__(self):
        cflags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
        threads = str(max(2, (os.cpu_count() or 4) // 2))
        last_err = ""
        for ngl in ("99", "0"):
            self.port = _pick_free_port()
            self._err_fp = tempfile.TemporaryFile(mode="w+b")
            cmd = [
                self.server_exe,
                "-m", self.model_path,
                "--host", "127.0.0.1",
                "--port", str(self.port),
                "-ngl", ngl,
                "-c", str(self.ctx_size),
                "-np", str(self.parallel_slots),
                "-t", threads,
            ]
            self.proc = subprocess.Popen(
                cmd,
                cwd=os.path.dirname(self.server_exe),
                stdout=subprocess.DEVNULL,
                stderr=self._err_fp,
                creationflags=cflags,
            )
            url = f"http://127.0.0.1:{self.port}/health"
            deadline = time.time() + 45.0
            ready = False
            while time.time() < deadline:
                if self.proc.poll() is not None:
                    break
                try:
                    with urllib.request.urlopen(url, timeout=1.5) as resp:
                        if resp.status == 200:
                            ready = True
                            break
                except Exception:
                    time.sleep(0.35)
            if ready:
                return self
            try:
                self._err_fp.seek(0)
                last_err = (self._err_fp.read() or b"").decode("utf-8", errors="replace")[-300:]
            except Exception:
                pass
            self._kill()
        raise RuntimeError(f"Failed to start llama-server.exe: {last_err}")

    def _kill(self) -> None:
        if self.proc is not None:
            try:
                self.proc.terminate()
                self.proc.wait(timeout=4)
            except Exception:
                try:
                    self.proc.kill()
                except Exception:
                    pass
            self.proc = None
        if self._err_fp is not None:
            try:
                self._err_fp.close()
            except Exception:
                pass
            self._err_fp = None

    def __exit__(self, exc_type, exc, tb):
        self._kill()

    def chat_json(self, user_prompt: str, temperature: float, seed: int, max_tokens: int = 1100) -> str:
        url = f"http://127.0.0.1:{self.port}/v1/chat/completions"
        payload = {
            "messages": [
                {"role": "system", "content": SYSTEM_PROMPT},
                {"role": "user", "content": user_prompt},
            ],
            "temperature": float(temperature),
            "seed": int(seed),
            "max_tokens": int(max_tokens),
            "response_format": {"type": "json_object"},
        }
        req = urllib.request.Request(
            url,
            data=json.dumps(payload).encode("utf-8"),
            method="POST",
            headers={"Content-Type": "application/json"},
        )
        with urllib.request.urlopen(req, timeout=120.0) as resp:
            data = json.loads(resp.read().decode("utf-8", errors="replace"))
        return (((data.get("choices") or [{}])[0].get("message") or {}).get("content")) or ""


# ---------------------------------------------------------------------------
# Evolutionary DSL Breeder (Mutation & Subtree Crossover)
# ---------------------------------------------------------------------------
PRIMITIVE_UPGRADES = {
    "box": ["box", "trapezoid"],
    "cylinder": ["cylinder", "hexprism"],
    "sphere": ["sphere", "ellipsoid"],
    "cone": ["cone", "pyramid"],
}

COHERENT_MAT_GROUPS = [
    ("dark_metal", "gold", "amethyst_glow"),
    ("walnut_wood", "bronze", "amber_glow"),
    ("stone", "silver", "cyan_glow"),
    ("obsidian", "crimson_glow", "gold"),
    ("marble", "gold", "emerald_glow"),
]


def mutate_dsl(dsl_obj: dict, rng: random.Random) -> dict:
    """Apply 1-2 geometry/material mutations to evolve a stronger DSL candidate."""
    mut = copy.deepcopy(dsl_obj)
    parts = mut.get("parts") or []
    if not parts:
        return mut

    pal = rng.choice(COHERENT_MAT_GROUPS)
    op_choice = rng.choice(["jitter_proportions", "upgrade_primitives", "add_trim_or_halo", "palette_polish"])

    if op_choice == "jitter_proportions":
        for idx, p in enumerate(parts):
            if p.get("op", "union") == "subtract" or "around" in p:
                continue
            if "size" in p and isinstance(p["size"], list) and len(p["size"]) >= 3:
                sx = rng.uniform(0.88, 1.16)
                sy = rng.uniform(0.88, 1.18)
                p["size"] = [
                    round(max(0.03, p["size"][0] * sx), 4),
                    round(max(0.03, p["size"][1] * sy), 4),
                    round(max(0.03, p["size"][2] * sx), 4),
                ]
            if idx > 0 and p.get("type") in ("ellipsoid", "sphere", "capsule") and "k" not in p:
                p["k"] = round(rng.uniform(0.03, 0.08), 3)

    elif op_choice == "upgrade_primitives":
        for p in parts:
            t = str(p.get("type", "sphere")).lower()
            if t in PRIMITIVE_UPGRADES and rng.random() < 0.45:
                nt = rng.choice(PRIMITIVE_UPGRADES[t])
                p["type"] = nt
                if nt == "trapezoid" and "trapTopWidth" not in p:
                    p["trapTopWidth"] = round(rng.uniform(0.55, 0.85), 2)
                if nt == "cylinder" and "taper" not in p and rng.random() < 0.4:
                    p["taper"] = round(rng.uniform(-0.25, 0.30), 2)
                if nt == "box" and "rnd" not in p:
                    p["rnd"] = 0.03

    elif op_choice == "add_trim_or_halo":
        existing_ids = {str(p.get("id", f"p{i}")) for i, p in enumerate(parts)}
        solids = [p for p in parts if p.get("op", "union") != "subtract" and "id" in p]
        if solids:
            anchor = solids[min(1, len(solids) - 1)]["id"]
            if "trim_collar_mut" not in existing_ids:
                parts.append({
                    "id": "trim_collar_mut",
                    "name": "Accent Collar",
                    "type": "torus",
                    "around": anchor,
                    "at_y": round(rng.uniform(0.35, 0.78), 2),
                    "tube": 0.028,
                    "mat": pal[1],
                })
            elif "crown_finial_mut" not in existing_ids:
                top_anchor = solids[-1]["id"]
                parts.append({
                    "id": "crown_finial_mut",
                    "name": "Crown Glow Accent",
                    "type": "sphere",
                    "size": [0.065, 0.065, 0.065],
                    "above": top_anchor,
                    "overlap": 0.015,
                    "mat": pal[2],
                })

    else:  # palette_polish
        for i, p in enumerate(parts):
            if p.get("op", "union") == "subtract":
                continue
            if "mat" not in p and "col" not in p:
                p["mat"] = pal[0] if i % 2 == 0 else pal[1]
            elif i == len(parts) - 1 and rng.random() < 0.5:
                p["mat"] = pal[2]

    mut["parts"] = parts
    return mut


def crossover_dsl(dsl_a: dict, dsl_b: dict, rng: random.Random) -> dict:
    """Splice bottom structural subtree from dsl_a with top detail subtree from dsl_b."""
    pa = copy.deepcopy(dsl_a.get("parts") or [])
    pb = copy.deepcopy(dsl_b.get("parts") or [])
    if len(pa) < 3 or len(pb) < 3:
        return mutate_dsl(dsl_a, rng)

    cut_a = max(2, len(pa) // 2)
    cut_b = max(1, len(pb) // 2)
    base_parts = pa[:cut_a]
    top_parts = pb[cut_b:]

    used = {str(p.get("id", f"a{i}")) for i, p in enumerate(base_parts)}
    top_anchor_id = str(base_parts[-1].get("id") or "part_0")
    for idx, tp in enumerate(top_parts):
        if tp.get("op", "union") == "subtract":
            continue
        old_id = str(tp.get("id", f"b{idx}"))
        new_id = old_id if old_id not in used else f"xo_{old_id}_{idx}"
        tp["id"] = new_id
        used.add(new_id)

        # Re-anchor spliced parts cleanly onto the chosen base or prior spliced part
        rel_keys = ("on", "above", "below", "front_of", "back_of", "left_of", "right_of", "sides_of", "face_pair", "under_corners", "inside", "nested_in", "around", "ring_on_top")
        for rk in rel_keys:
            if rk in tp:
                target = str(tp[rk])
                if rk == "on" and target == "ground":
                    del tp[rk]
                    tp["above"] = top_anchor_id
                elif target not in used:
                    tp[rk] = top_anchor_id
                break
        else:
            tp["above"] = top_anchor_id
        if idx == 0:
            for rk in rel_keys:
                if rk in tp and rk not in ("around", "inside", "nested_in"):
                    del tp[rk]
                    tp["above"] = top_anchor_id
                    break

    merged = {
        "group_name": dsl_a.get("group_name", "Hybrid Object"),
        "parts": base_parts + [tp for tp in top_parts if tp.get("op", "union") != "subtract"],
    }
    return merged


# ---------------------------------------------------------------------------
# Batch Candidate Preparation & Evaluation
# ---------------------------------------------------------------------------
def _try_compile_candidate(raw_text: str) -> tuple[dict, dict] | None:
    try:
        jtxt = extract_json_text(raw_text)
        raw_obj = json.loads(jtxt)
        if not isinstance(raw_obj, dict) or not isinstance(raw_obj.get("parts"), list) or not raw_obj["parts"]:
            return None
        solved = validate_and_normalize_schematic(jtxt)
        return raw_obj, solved
    except Exception:
        return None


def _run_blendray_eval_batch(blendray_exe: str, manifest_rows: list[dict], manifest_path: str, res: str, render_samples: int) -> None:
    if not manifest_rows:
        return
    with open(manifest_path, "w", encoding="utf-8") as mf:
        for row in manifest_rows:
            mf.write(json.dumps(row, separators=(",", ":")) + "\n")
    cmd = [
        blendray_exe,
        "--eval-sdf-batch", manifest_path,
        "--res", res,
        "--samples", str(render_samples),
    ]
    proc = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=600)
    if proc.returncode != 0:
        raise RuntimeError(f"BlendRay --eval-sdf-batch failed (rc={proc.returncode}): {(proc.stderr or proc.stdout)[-400:]}")


def _write_gallery_html(out_dir: str, prompt_groups: list[dict]) -> str:
    html_path = os.path.join(out_dir, "gallery.html")
    cards = []
    for g in prompt_groups:
        p = g["prompt"]
        win = g.get("winner")
        los = g.get("loser")
        if not win:
            continue

        def _render_block(title: str, cand: dict, badge_cls: str, is_winner: bool = False) -> str:
            sc = cand["score"]
            vpaths = []
            for vn in ("view_iso.png", "view_front.png", "view_side.png", "view_top.png"):
                vp = os.path.join(cand["eval_dir"], vn)
                if os.path.isfile(vp):
                    rel = os.path.relpath(vp, out_dir).replace("\\", "/")
                    vpaths.append(f'<img src="{html.escape(rel)}" alt="{vn}"/>')
            fb = ", ".join(sc.get("feedback") or []) or "clean"
            copy_btn = ""
            if is_winner:
                golden_line = json.dumps({"prompt": p, "output": cand.get("dsl", {})}, separators=(",", ":"))
                copy_btn = (
                    f' <button class="copy-btn" data-jsonl="{html.escape(golden_line)}" '
                    f'onclick="copyGolden(this)">Copy Golden JSONL</button>'
                )
            return (
                f'<div class="cand {badge_cls}">'
                f'<div class="meta"><strong>{title}</strong> '
                f'Reward: <b>{sc["reward"]:.3f}</b> | '
                f'Shapes: {sc["shape_count"]} | Comps: {sc["connected_components"]} | '
                f'Origin: {html.escape(cand["origin"])}{copy_btn}</div>'
                f'<div class="fb">{html.escape(fb)}</div>'
                f'<div class="views">{"".join(vpaths)}</div>'
                f'</div>'
            )

        win_html = _render_block("WINNER", win, "win", True)
        los_html = _render_block("REJECTED", los, "los", False) if (los and los["cid"] != win["cid"]) else ""
        cards.append(f'<div class="card"><h3>{html.escape(p)}</h3><div class="pair">{win_html}{los_html}</div></div>')

    doc = f"""<!doctype html>
<html><head><meta charset="utf-8"><title>BlendRay Self-Learning Mined Gallery</title>
<style>
body {{ font-family: system-ui, sans-serif; background:#101319; color:#e6eaf2; margin:24px; }}
h1 {{ color:#ffaa44; margin-bottom:6px; }}
.sub {{ color:#9aa4b4; margin-bottom:24px; }}
.card {{ background:#181c26; border:1px solid #2b3242; border-radius:10px; padding:16px; margin-bottom:20px; }}
.card h3 {{ margin:0 0 12px 0; font-size:16px; color:#f4f6fa; }}
.pair {{ display:grid; grid-template-columns:1fr 1fr; gap:14px; }}
.cand {{ background:#12151d; border-radius:8px; padding:12px; border:1px solid #262c3a; }}
.cand.win {{ border-color:#2e8e56; }}
.cand.los {{ border-color:#8e3434; }}
.meta {{ font-size:13px; margin-bottom:6px; }}
.fb {{ font-size:12px; color:#9aa4b4; margin-bottom:10px; }}
.views {{ display:grid; grid-template-columns:repeat(4, 1fr); gap:6px; }}
.views img {{ width:100%; border-radius:6px; background:#0d1016; }}
.copy-btn {{ float:right; background:#2b3242; color:#ffd084; border:1px solid #444f66; border-radius:5px; padding:2px 8px; cursor:pointer; font-size:11px; }}
.copy-btn:hover {{ background:#3a4458; }}
</style>
<script>
function copyGolden(btn) {{
  var txt = btn.getAttribute('data-jsonl');
  if (navigator.clipboard) navigator.clipboard.writeText(txt);
  btn.textContent = 'Copied!';
  setTimeout(function() {{ btn.textContent = 'Copy Golden JSONL'; }}, 1500);
}}
</script></head><body>
<h1>BlendRay Stochastic Mining &amp; Evolutionary SDF Gallery</h1>
<div class="sub">Prompts evaluated: {len(cards)} &bull; 4 canonical GPU renders per winner/loser (Iso / Front / Side / Top)</div>
{"".join(cards)}
</body></html>
"""
    with open(html_path, "w", encoding="utf-8") as f:
        f.write(doc)
    return html_path


def main() -> int:
    parser = argparse.ArgumentParser(description="BlendRay Stochastic Miner + Evolutionary DSL Breeder")
    parser.add_argument("--gguf-path", default="", help="GGUF model path (defaults to plugins/ai_worker/models)")
    parser.add_argument("--prompts", default="", help="Optional text file with one prompt per line")
    parser.add_argument("--max-prompts", type=int, default=8, help="Max prompts to mine in this run")
    parser.add_argument("--samples-per-prompt", type=int, default=8, help="Stochastic LLM draws per prompt")
    parser.add_argument("--evolve-mutants", type=int, default=4, help="Evolutionary mutants/crossovers per prompt")
    parser.add_argument("--parallel-slots", type=int, default=4, help="Concurrent llama-server slots")
    parser.add_argument("--res", default="256x256", help="Render resolution for 4-view evaluation")
    parser.add_argument("--render-samples", type=int, default=2, help="Samples per view (0 = Model mode)")
    parser.add_argument("--vision", default="auto", choices=["auto", "on", "off"], help="SigLIP vision critic mode")
    parser.add_argument("--min-win", type=float, default=0.52, help="Minimum reward for SFT winner")
    parser.add_argument("--seed", type=int, default=1337)
    parser.add_argument("--blendray-exe", default="", help="Optional path to BlendRay.exe evaluator")
    parser.add_argument("--out-dir", default=os.path.join(SCRIPT_DIR, "dataset", "mined"), help="Output dataset directory")
    args = parser.parse_args()

    blendray_exe = args.blendray_exe if (args.blendray_exe and os.path.isfile(args.blendray_exe)) else _discover_blendray_exe(SCRIPT_DIR)
    if not blendray_exe:
        print("ERROR: BlendRay.exe not found in native/build/", file=sys.stderr)
        return 1

    prompts = []
    if args.prompts and os.path.isfile(args.prompts):
        with open(args.prompts, "r", encoding="utf-8") as pf:
            prompts = [ln.strip() for ln in pf if ln.strip()]
    else:
        prompts = list(DEFAULT_PROMPT_BANK)
    prompts = prompts[: max(1, args.max_prompts)]

    rng = random.Random(args.seed)
    os.makedirs(args.out_dir, exist_ok=True)
    cand_root = os.path.join(args.out_dir, "candidates")
    if os.path.isdir(cand_root):
        shutil.rmtree(cand_root, ignore_errors=True)
    os.makedirs(cand_root, exist_ok=True)

    # ---- Stage 1: High-Throughput Persistent Vulkan Sampling ----
    t0 = time.time()
    temps = [0.35, 0.55, 0.72, 0.90]
    nudges = [
        "",
        " Use rich multi-part attachments, bevels, and cohesive PBR materials.",
        " Make sure every part touches cleanly with symmetry or radial detail.",
        " Add glowing crystal or brass trim accents where fitting.",
    ]

    all_candidates = []  # per prompt_idx -> list of cand dicts
    print(f"[1/4] Starting persistent Vulkan llama-server and sampling {len(prompts)} prompts x {args.samples_per_prompt} draws...")
    with LlamaServerSession(args.gguf_path, parallel_slots=args.parallel_slots) as srv:
        tasks = []
        with ThreadPoolExecutor(max_workers=args.parallel_slots) as pool:
            for pi, pr in enumerate(prompts):
                for si in range(max(1, args.samples_per_prompt)):
                    temp = temps[si % len(temps)]
                    seed = args.seed + pi * 101 + si * 17
                    uprompt = pr + nudges[si % len(nudges)]
                    fut = pool.submit(srv.chat_json, uprompt, temp, seed)
                    tasks.append((fut, pi, si, pr, temp, seed))

            per_prompt = [[] for _ in prompts]
            first_err = ""
            http_fails, parse_fails = 0, 0
            for fut, pi, si, pr, temp, seed in tasks:
                try:
                    raw = fut.result()
                except Exception as exc:
                    http_fails += 1
                    if not first_err:
                        first_err = str(exc)
                    continue
                compiled = _try_compile_candidate(raw)
                if compiled is None:
                    parse_fails += 1
                    continue
                raw_dsl, solved = compiled
                cid = f"p{pi:03d}_s{si:02d}"
                cdir = os.path.join(cand_root, cid)
                os.makedirs(cdir, exist_ok=True)
                sdf_path = os.path.join(cdir, "sdf.json")
                with open(sdf_path, "w", encoding="utf-8") as f:
                    json.dump(solved, f, separators=(",", ":"))
                per_prompt[pi].append({
                    "cid": cid,
                    "prompt_idx": pi,
                    "prompt": pr,
                    "origin": f"T={temp:.2f}",
                    "dsl": raw_dsl,
                    "sdf_path": sdf_path,
                    "eval_dir": cdir,
                })

    flat_cands = [c for lst in per_prompt for c in lst]
    err_note = f" (http_fails={http_fails}, parse_fails={parse_fails}, sample_err={first_err[:80]})" if (http_fails or parse_fails) else ""
    print(f"[2/4] Compiled {len(flat_cands)} valid DSL candidates in {time.time() - t0:.1f}s{err_note}. Evaluating 4-view GPU renders...")
    manifest1 = [{"in": c["sdf_path"], "out_dir": c["eval_dir"]} for c in flat_cands]
    _run_blendray_eval_batch(blendray_exe, manifest1, os.path.join(args.out_dir, "manifest_gen.jsonl"), args.res, args.render_samples)

    critic = VisionCritic(mode=args.vision)
    for c in flat_cands:
        c["score"] = score_candidate(c["eval_dir"], c["prompt"], critic)

    # ---- Stage 2: Evolutionary DSL Breeding (Crossover + Mutation) ----
    mutants = []
    if args.evolve_mutants > 0:
        for pi, clist in enumerate(per_prompt):
            if not clist:
                continue
            ranked = sorted(clist, key=lambda x: x["score"]["reward"], reverse=True)
            for mi in range(args.evolve_mutants):
                if len(ranked) >= 2 and mi % 2 == 1:
                    child_dsl = crossover_dsl(ranked[0]["dsl"], ranked[1]["dsl"], rng)
                    origin = "crossover"
                else:
                    parent = ranked[mi % min(2, len(ranked))]["dsl"]
                    child_dsl = mutate_dsl(parent, rng)
                    origin = "mutant"
                try:
                    solved = validate_and_normalize_schematic(json.dumps(child_dsl))
                except Exception:
                    continue
                cid = f"p{pi:03d}_e{mi:02d}"
                cdir = os.path.join(cand_root, cid)
                os.makedirs(cdir, exist_ok=True)
                sdf_path = os.path.join(cdir, "sdf.json")
                with open(sdf_path, "w", encoding="utf-8") as f:
                    json.dump(solved, f, separators=(",", ":"))
                m = {
                    "cid": cid,
                    "prompt_idx": pi,
                    "prompt": prompts[pi],
                    "origin": origin,
                    "dsl": child_dsl,
                    "sdf_path": sdf_path,
                    "eval_dir": cdir,
                }
                mutants.append(m)

        print(f"[3/4] Evolving {len(mutants)} crossover/mutated DSL candidates on GPU...")
        manifest2 = [{"in": m["sdf_path"], "out_dir": m["eval_dir"]} for m in mutants]
        _run_blendray_eval_batch(blendray_exe, manifest2, os.path.join(args.out_dir, "manifest_evo.jsonl"), args.res, args.render_samples)
        for m in mutants:
            m["score"] = score_candidate(m["eval_dir"], m["prompt"], critic)
            per_prompt[m["prompt_idx"]].append(m)

    # ---- Stage 3: Mine SFT Winners, DPO Pairs, Auto-Repair Pairs & Gallery ----
    sft_rows, dpo_rows, repair_rows = [], [], []
    gallery_groups = []

    for pi, clist in enumerate(per_prompt):
        if not clist:
            continue
        ranked = sorted(clist, key=lambda x: x["score"]["reward"], reverse=True)
        best = ranked[0]
        worst = ranked[-1]

        sft_winners = [c for c in ranked if c["score"].get("sft_eligible") and c["score"]["reward"] >= args.min_win]
        for w in sft_winners[:2]:
            sft_rows.append({
                "messages": [
                    {"role": "system", "content": SYSTEM_PROMPT},
                    {"role": "user", "content": w["prompt"]},
                    {"role": "assistant", "content": json.dumps(w["dsl"], separators=(",", ":"))},
                ]
            })

        if best["cid"] != worst["cid"] and (best["score"]["reward"] - worst["score"]["reward"]) >= 0.08 and best["score"].get("sft_eligible"):
            best_txt = json.dumps(best["dsl"], separators=(",", ":"))
            worst_txt = json.dumps(worst["dsl"], separators=(",", ":"))
            dpo_rows.append({
                "system": SYSTEM_PROMPT,
                "prompt": best["prompt"],
                "chosen": best_txt,
                "rejected": worst_txt,
                "chosen_score": best["score"]["reward"],
                "rejected_score": worst["score"]["reward"],
            })
            fb_txt = "; ".join(worst["score"].get("feedback") or []) or "improve proportions, connectivity, and materials"
            repair_user = f"EXISTING GROUP DSL:\n{worst_txt}\n\nDIAGNOSTIC ISSUES: {fb_txt}\n\nUSER REQUEST:\n{best['prompt']}"
            repair_rows.append({
                "messages": [
                    {"role": "system", "content": SYSTEM_PROMPT},
                    {"role": "user", "content": repair_user},
                    {"role": "assistant", "content": best_txt},
                ]
            })

        gallery_groups.append({"prompt": prompts[pi], "winner": best, "loser": worst})

    for fname, rows in (
        ("mined_sft.jsonl", sft_rows),
        ("mined_dpo.jsonl", dpo_rows),
        ("mined_repair.jsonl", repair_rows),
    ):
        with open(os.path.join(args.out_dir, fname), "w", encoding="utf-8") as f:
            for r in rows:
                f.write(json.dumps(r, separators=(",", ":")) + "\n")

    gallery_path = _write_gallery_html(args.out_dir, gallery_groups)
    print(
        f"[4/4] MINED_DONE total_eval={len(flat_cands) + len(mutants)} "
        f"sft={len(sft_rows)} dpo={len(dpo_rows)} repair={len(repair_rows)} "
        f"elapsed={time.time() - t0:.1f}s gallery={gallery_path}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
