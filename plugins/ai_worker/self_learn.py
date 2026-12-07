#!/usr/bin/env python3
"""BlendRay Recursive Self-Learning Orchestrator (Phases 4-5).

Manages closed-loop self-improvement without model collapse:
- `mine`: Failure-driven curriculum prompt fuzzer -> persistent Vulkan stochastic miner + evolutionary breeding -> replay buffers
- `mix`:  Golden-Anchor (>=45%) + Replay SFT + Auto-Repair + Structural DPO package builder
- `eval`: Deterministic frozen 50-prompt benchmark evaluation (`eval_50.jsonl`) with per-category breakdown & 4-view gallery
- `promote`: Strict improvement gate promoting `blendray-sdf-1.5b-active.gguf` only when eval_50 improves
"""

import argparse
from concurrent.futures import ThreadPoolExecutor
import copy
import html
import json
import os
import random
import shutil
import subprocess
import sys
import time

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
if SCRIPT_DIR not in sys.path:
    sys.path.insert(0, SCRIPT_DIR)

from layout_solver import shapes_to_dsl, solve_layout  # noqa: E402
from reward_critic import VisionCritic, score_candidate  # noqa: E402
from sdf_generator import (  # noqa: E402
    SYSTEM_PROMPT,
    extract_json_text,
    validate_and_normalize_schematic,
)
from stochastic_miner import (  # noqa: E402
    LlamaServerSession,
    _discover_blendray_exe,
    _run_blendray_eval_batch,
    _try_compile_candidate,
)

CATEGORY_TEMPLATES = {
    "Furniture": [
        ("antique", "carved", "writing desk", "brass drawer pulls and inkwell"),
        ("modern", "curved", "lounge armchair", "upholstered ottoman"),
        ("rustic", "spindle", "dining bench", "tapered wooden legs"),
        ("ornate", "canopy", "vanity dressing table", "gold-framed mirror"),
        ("minimalist", "glass", "bookshelf display tower", "warm ambient lamp"),
    ],
    "Characters": [
        ("armored", "clockwork", "knight sentinel", "glowing visor and shield"),
        ("mystic", "hooded", "alchemist wizard", "amethyst crystal staff"),
        ("stylized", "cute", "forest owl spirit", "lantern collar and golden beak"),
        ("steampunk", "copper", "octopus merchant", "goggles and cyan gem belt"),
        ("ancient", "mossy", "stone golem guardian", "emerald shoulder shards"),
    ],
    "Nature": [
        ("gnarled", "blooming", "cherry sakura bonsai", "glazed ceramic pot"),
        ("glowing", "bioluminescent", "mushroom cluster", "mossy stone rock"),
        ("alpine", "frosted", "cedar pine tree", "snowy granite boulder"),
        ("radiant", "violet", "amethyst crystal spire", "basalt stone pedestal"),
        ("tropical", "coral", "ocean reef pillar", "glowing sea anemone"),
    ],
    "Architecture": [
        ("sacred", "vermilion", "temple torii gate", "carved stone pillar bases"),
        ("tall", "octagonal", "stone watchtower", "copper pyramid spire"),
        ("tiered", "crimson", "eastern pagoda pavilion", "golden roof finial"),
        ("classical", "marble", "garden fountain shrine", "clear basin water"),
        ("cozy", "timber", "alpine mountain cabin", "brick chimney and glowing window"),
    ],
    "Vehicles": [
        ("aerodynamic", "crimson", "formula racing car", "twin front wings and spoiler"),
        ("vintage", "iron", "steam locomotive train", "tall funnel and cowcatcher"),
        ("tactical", "obsidian", "stealth jet fighter", "glowing cyan afterburners"),
        ("sturdy", "painted", "wooden hull sailboat", "tall mast and sail"),
        ("heavy", "armored", "tracked battle tank", "rotating hex turret"),
    ],
    "Tech & Electronics": [
        ("retro", "neon", "coin-op arcade cabinet", "glowing screen and joystick"),
        ("brushed", "aluminum", "analog synth keyboard", "rows of dials and OLED screen"),
        ("tempered", "glass", "gaming PC workstation", "triple glowing cooling rings"),
        ("vintage", "brass", "tripod field camera", "cyan crystal glass lens"),
        ("precision", "gantry", "3D printer machine", "glowing extruder and filament spool"),
    ],
    "Kitchen & Food": [
        ("chrome", "barista", "espresso coffee machine", "portafilter and ceramic mug"),
        ("glazed", "lacquer", "ramen noodle bowl", "egg toppings and chopsticks"),
        ("gilded", "crimson", "porcelain teapot urn", "curved spout and side handle"),
        ("baked", "berry", "artisan fruit tart", "golden crust on porcelain plate"),
        ("translucent", "amber", "glass syrup decanter", "wooden cork stopper"),
    ],
    "Tools & Weapons": [
        ("runic", "obsidian", "paladin greatsword", "winged gold crossguard"),
        ("heavy", "dwarven", "warhammer battle maul", "brass socket and iron head"),
        ("curved", "elven", "recurve longbow", "nocked steel-tipped arrow"),
        ("heraldic", "cobalt", "knight kite shield", "golden trim and center boss"),
        ("cordless", "yellow", "workshop power drill", "twisted steel bit"),
    ],
    "Sci-Fi & Space": [
        ("swept-wing", "white", "orbital starfighter", "twin glowing cyan thrusters"),
        ("spinning", "titanium", "fusion gyro reactor", "glowing amber plasma core"),
        ("cylindrical", "glass", "cryo stasis chamber", "levitating emerald specimen"),
        ("autonomous", "gold-foil", "mars explorer rover", "solar wings and twin optics"),
        ("armored", "hexagonal", "laser defense turret", "dual plasma barrels"),
    ],
    "Decor & Sports": [
        ("gothic", "obsidian", "relic chalice goblet", "gold spikes and amethyst orb"),
        ("corked", "glass", "alchemist mana potion flask", "glowing sapphire liquid"),
        ("wrought-iron", "fantasy", "street cage lantern", "warm flickering ember core"),
        ("sunburst", "lacquered", "acoustic violin", "brass bridge on studio stand"),
        ("antique", "brass", "celestial armillary globe", "marble pedestal base"),
    ],
}

MATERIAL_TAGS = [
    "dark metal and gold", "walnut wood and bronze", "weathered stone and copper",
    "obsidian and amethyst crystal", "marble and brushed silver", "crimson painted steel",
    "emerald ceramic and brass", "matte white and cyan glow",
]


def _default_work_dir() -> str:
    return os.path.join(SCRIPT_DIR, "dataset", "self_learn")


def _load_state(work_dir: str) -> dict:
    sp = os.path.join(work_dir, "state.json")
    if os.path.isfile(sp):
        with open(sp, "r", encoding="utf-8") as f:
            return json.load(f)
    return {
        "current_gen": 0,
        "champion_tag": "gen0",
        "champion_gguf": "",
        "champion_mean_reward": 0.0,
        "category_scores": {},
        "history": [],
    }


def _save_state(work_dir: str, st: dict) -> None:
    os.makedirs(work_dir, exist_ok=True)
    with open(os.path.join(work_dir, "state.json"), "w", encoding="utf-8") as f:
        json.dump(st, f, indent=2)


def _load_eval_50(eval_file: str) -> list[dict]:
    items = []
    with open(eval_file, "r", encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            items.append(json.loads(line))
    return items


def generate_curriculum_prompts(category_scores: dict, count: int, seed: int, eval_file: str) -> list[str]:
    """Failure-driven prompt fuzzer allocating ~2x budget to weaker categories."""
    rng = random.Random(seed)
    forbidden = set()
    if eval_file and os.path.isfile(eval_file):
        for r in _load_eval_50(eval_file):
            forbidden.add(r["prompt"].strip().lower())

    cats = list(CATEGORY_TEMPLATES.keys())
    scores = [float(category_scores.get(c, 0.7)) for c in cats]
    mean_sc = sum(scores) / len(scores)
    weights = []
    for sc in scores:
        w = 2.0 if (category_scores and sc < mean_sc) else 1.0
        weights.append(w)

    prompts = []
    seen = set(forbidden)
    attempts = 0
    while len(prompts) < count and attempts < count * 20:
        attempts += 1
        cat = rng.choices(cats, weights=weights, k=1)[0]
        adj, sty, obj, feat = rng.choice(CATEGORY_TEMPLATES[cat])
        mat = rng.choice(MATERIAL_TAGS)
        cand = f"Create a {adj} {sty} {obj} in {mat} with {feat}"
        if cand.lower() in seen:
            continue
        seen.add(cand.lower())
        prompts.append(cand)
    return prompts


def _append_dedup_jsonl(src_path: str, dst_path: str, key_fields: tuple[str, ...]) -> int:
    if not os.path.isfile(src_path):
        return 0
    existing_keys = set()
    if os.path.isfile(dst_path):
        with open(dst_path, "r", encoding="utf-8") as df:
            for line in df:
                line = line.strip()
                if not line:
                    continue
                try:
                    obj = json.loads(line)
                    k = _extract_dedup_key(obj, key_fields)
                    existing_keys.add(k)
                except Exception:
                    pass

    added = 0
    os.makedirs(os.path.dirname(os.path.abspath(dst_path)), exist_ok=True)
    with open(src_path, "r", encoding="utf-8") as sf, open(dst_path, "a", encoding="utf-8") as df:
        for line in sf:
            line = line.strip()
            if not line:
                continue
            try:
                obj = json.loads(line)
            except Exception:
                continue
            k = _extract_dedup_key(obj, key_fields)
            if k in existing_keys:
                continue
            existing_keys.add(k)
            df.write(json.dumps(obj, separators=(",", ":")) + "\n")
            added += 1
    return added


def _extract_dedup_key(obj: dict, key_fields: tuple[str, ...]) -> str:
    if "messages" in obj and isinstance(obj["messages"], list):
        u = next((m.get("content", "") for m in obj["messages"] if m.get("role") == "user"), "")
        a = next((m.get("content", "") for m in obj["messages"] if m.get("role") == "assistant"), "")
        return u[:160] + "||" + a[:160]
    return "||".join(str(obj.get(kf, ""))[:160] for kf in key_fields)


# ---------------------------------------------------------------------------
# Subcommand: mine
# ---------------------------------------------------------------------------
def cmd_mine(args) -> int:
    os.makedirs(args.work_dir, exist_ok=True)
    st = _load_state(args.work_dir)
    eval_file = os.path.join(SCRIPT_DIR, "eval_50.jsonl")
    prompts = generate_curriculum_prompts(st.get("category_scores") or {}, args.prompts_per_round, args.seed + args.gen * 37, eval_file)
    prompts_txt = os.path.join(args.work_dir, f"gen{args.gen}_prompts.txt")
    with open(prompts_txt, "w", encoding="utf-8") as pf:
        pf.write("\n".join(prompts) + "\n")

    mined_dir = os.path.join(args.work_dir, f"gen{args.gen}_mined")
    cmd = [
        sys.executable,
        os.path.join(SCRIPT_DIR, "stochastic_miner.py"),
        "--prompts", prompts_txt,
        "--max-prompts", str(args.prompts_per_round),
        "--samples-per-prompt", str(args.samples_per_prompt),
        "--evolve-mutants", str(args.evolve_mutants),
        "--res", args.res,
        "--render-samples", str(args.render_samples),
        "--vision", args.vision,
        "--seed", str(args.seed + args.gen * 101),
        "--out-dir", mined_dir,
    ]
    if args.gguf_path:
        cmd.extend(["--gguf-path", args.gguf_path])
    if args.blendray_exe:
        cmd.extend(["--blendray-exe", args.blendray_exe])

    proc = subprocess.run(cmd)
    if proc.returncode != 0:
        return proc.returncode

    add_sft = _append_dedup_jsonl(os.path.join(mined_dir, "mined_sft.jsonl"), os.path.join(args.work_dir, "replay_sft.jsonl"), ("messages",))
    add_dpo = _append_dedup_jsonl(os.path.join(mined_dir, "mined_dpo.jsonl"), os.path.join(args.work_dir, "replay_dpo.jsonl"), ("prompt", "chosen"))
    add_rep = _append_dedup_jsonl(os.path.join(mined_dir, "mined_repair.jsonl"), os.path.join(args.work_dir, "replay_repair.jsonl"), ("messages",))

    st["current_gen"] = max(st.get("current_gen", 0), args.gen)
    st.setdefault("history", []).append({
        "action": "mine",
        "gen": args.gen,
        "prompts": len(prompts),
        "added_sft": add_sft,
        "added_dpo": add_dpo,
        "added_repair": add_rep,
        "ts": int(time.time()),
    })
    _save_state(args.work_dir, st)
    print(f"MINE_ROUND_DONE gen={args.gen} added_sft={add_sft} added_dpo={add_dpo} added_repair={add_rep} out={mined_dir}")
    return 0


# ---------------------------------------------------------------------------
# Subcommand: mix (Golden Anchor Safeguard + Synthetic Structural Contrast DPO)
# ---------------------------------------------------------------------------
def _read_jsonl(path: str) -> list[dict]:
    if not path or not os.path.isfile(path):
        return []
    out = []
    with open(path, "r", encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if line:
                out.append(json.loads(line))
    return out


def _make_synthetic_rejected_dsl(dsl_obj: dict, rng: random.Random) -> dict:
    """Deliberately introduce realistic structural/material errors for DPO negative contrast."""
    bad = copy.deepcopy(dsl_obj)
    parts = bad.get("parts") or []
    if not parts:
        return bad
    mode = rng.choice(["floating_top", "strip_materials", "collapse_parts"])
    if mode == "floating_top" and len(parts) >= 2:
        parts[-1]["bias"] = [round(rng.uniform(0.65, 1.35), 2), round(rng.uniform(0.75, 1.45), 2), 0.0]
    elif mode == "strip_materials":
        for p in parts:
            p.pop("mat", None)
            p["col"] = [0.65, 0.65, 0.65]
            p.pop("emission", None)
    else:
        bad["parts"] = parts[: max(1, min(2, len(parts) // 3))]
    return bad


def cmd_mix(args) -> int:
    rng = random.Random(args.seed + args.gen * 13)
    golden_train = _read_jsonl(args.golden_train)
    golden_val = _read_jsonl(args.golden_val)
    if not golden_train:
        print(f"ERROR: Golden train dataset empty or missing: {args.golden_train}", file=sys.stderr)
        return 1

    # Convert user-saved UI schematics (if any) into DSL chat samples & boost 3x
    user_rows = []
    for urec in _read_jsonl(args.user_in):
        prompt = urec.get("prompt") or "Create a custom BlendRay object"
        out = urec.get("output") or {}
        if isinstance(out.get("shapes"), list) and not out.get("parts"):
            dsl = shapes_to_dsl(out)
        elif isinstance(out.get("parts"), list):
            dsl = out
        else:
            continue
        try:
            solve_layout(dsl)
        except Exception:
            continue
        chat = {
            "messages": [
                {"role": "system", "content": SYSTEM_PROMPT},
                {"role": "user", "content": prompt},
                {"role": "assistant", "content": json.dumps(dsl, separators=(",", ":"))},
            ]
        }
        user_rows.extend([chat] * 3)

    golden_pool = golden_train + user_rows
    replay_sft = _read_jsonl(os.path.join(args.work_dir, "replay_sft.jsonl"))
    replay_rep = _read_jsonl(os.path.join(args.work_dir, "replay_repair.jsonl"))
    self_pool = replay_sft + replay_rep

    # Anti-Collapse Safeguard: Golden share >= min_golden_ratio
    ratio = max(0.40, min(0.95, args.min_golden_ratio))
    max_self = int(len(golden_pool) * (1.0 - ratio) / ratio)
    if len(self_pool) > max_self:
        rng.shuffle(self_pool)
        self_pool = self_pool[:max_self]

    combined_sft = golden_pool + self_pool
    rng.shuffle(combined_sft)
    golden_pct = len(golden_pool) / max(1, len(combined_sft))

    # Build DPO dataset: mined DPO pairs + synthetic structural-contrast DPO from Golden set if < 60
    dpo_rows = _read_jsonl(os.path.join(args.work_dir, "replay_dpo.jsonl"))
    need_syn = max(0, 60 - len(dpo_rows))
    if need_syn > 0:
        cand_golden = list(golden_train)
        rng.shuffle(cand_golden)
        for rec in cand_golden:
            if len(dpo_rows) >= 60:
                break
            msgs = rec.get("messages") or []
            if len(msgs) < 3 or msgs[1]["content"].startswith("EXISTING GROUP"):
                continue
            try:
                chosen_obj = json.loads(msgs[2]["content"])
            except Exception:
                continue
            if not isinstance(chosen_obj.get("parts"), list) or len(chosen_obj["parts"]) < 3:
                continue
            rej_obj = _make_synthetic_rejected_dsl(chosen_obj, rng)
            dpo_rows.append({
                "system": SYSTEM_PROMPT,
                "prompt": msgs[1]["content"],
                "chosen": json.dumps(chosen_obj, separators=(",", ":")),
                "rejected": json.dumps(rej_obj, separators=(",", ":")),
                "chosen_score": 0.90,
                "rejected_score": 0.25,
            })

    pkg_dir = os.path.join(args.work_dir, f"gen{args.gen}_train_pkg")
    os.makedirs(pkg_dir, exist_ok=True)
    for fn, rows in (
        ("train_sft.jsonl", combined_sft),
        ("val_sft.jsonl", golden_val),
        ("train_dpo.jsonl", dpo_rows),
    ):
        with open(os.path.join(pkg_dir, fn), "w", encoding="utf-8") as f:
            for r in rows:
                f.write(json.dumps(r, separators=(",", ":")) + "\n")

    manifest = {
        "gen": args.gen,
        "golden_count": len(golden_pool),
        "self_mined_count": len(self_pool),
        "total_sft": len(combined_sft),
        "golden_ratio": round(golden_pct, 4),
        "val_sft": len(golden_val),
        "train_dpo": len(dpo_rows),
    }
    with open(os.path.join(pkg_dir, "package_manifest.json"), "w", encoding="utf-8") as mf:
        json.dump(manifest, mf, indent=2)

    print(
        f"MIX_PKG_DONE gen={args.gen} sft={len(combined_sft)} golden_pct={golden_pct:.3f} "
        f"val={len(golden_val)} dpo={len(dpo_rows)} dir={pkg_dir}"
    )
    return 0


# ---------------------------------------------------------------------------
# Subcommand: eval (Frozen Held-Out 50-Prompt Benchmark)
# ---------------------------------------------------------------------------
def _write_eval_gallery(out_dir: str, tag: str, report: dict, rows: list[dict]) -> str:
    gp = os.path.join(out_dir, f"eval_gallery_{tag}.html")
    cards = []
    for r in rows:
        imgs = []
        if r.get("eval_dir"):
            for vn in ("view_iso.png", "view_front.png", "view_side.png", "view_top.png"):
                vp = os.path.join(r["eval_dir"], vn)
                if os.path.isfile(vp):
                    rel = os.path.relpath(vp, out_dir).replace("\\", "/")
                    imgs.append(f'<img src="{html.escape(rel)}" alt="{vn}"/>')
        copy_btn = ""
        if r.get("compiled") and r.get("dsl"):
            gline = json.dumps({"prompt": r["prompt"], "output": r["dsl"]}, separators=(",", ":"))
            copy_btn = (
                f'<button class="copy-btn" data-jsonl="{html.escape(gline)}" '
                f'onclick="copyGolden(this)">Copy Golden JSONL</button>'
            )
        cls = "ok" if r.get("connected") else "bad"
        cards.append(
            f'<div class="card {cls}">'
            f'<div class="hdr"><b>[{html.escape(r["category"])}]</b> {html.escape(r["prompt"])} {copy_btn}</div>'
            f'<div class="meta">Reward: <b>{r["reward"]:.3f}</b> | Compiled: {r["compiled"]} | '
            f'Components: {r["components"]} | Shapes: {r["shapes"]}</div>'
            f'<div class="views">{"".join(imgs)}</div></div>'
        )
    doc = f"""<!doctype html>
<html><head><meta charset="utf-8"><title>BlendRay Eval Benchmark ({html.escape(tag)})</title>
<style>
body {{ font-family: system-ui, sans-serif; background:#101319; color:#e6eaf2; margin:24px; }}
.card {{ background:#181c26; border:1px solid #2b3242; border-radius:10px; padding:14px; margin-bottom:14px; }}
.card.ok {{ border-color:#2e8e56; }}
.card.bad {{ border-color:#8e3434; }}
.hdr {{ font-size:14px; margin-bottom:6px; }}
.meta {{ font-size:12px; color:#9aa4b4; margin-bottom:8px; }}
.views {{ display:grid; grid-template-columns:repeat(4, 160px); gap:8px; }}
.views img {{ width:160px; border-radius:6px; background:#0d1016; }}
.copy-btn {{ float:right; background:#2b3242; color:#ffd084; border:1px solid #444f66; border-radius:5px; padding:2px 8px; cursor:pointer; font-size:11px; }}
</style>
<script>
function copyGolden(btn) {{
  var txt = btn.getAttribute('data-jsonl');
  if (navigator.clipboard) navigator.clipboard.writeText(txt);
  btn.textContent = 'Copied!';
  setTimeout(function() {{ btn.textContent = 'Copy Golden JSONL'; }}, 1500);
}}
</script></head><body>
<h1>BlendRay Eval Benchmark: {html.escape(tag)}</h1>
<p>Mean Reward: <b>{report["mean_reward"]:.4f}</b> | Compile: <b>{report["compile_pct"]*100:.1f}%</b> | Connected: <b>{report["connected_pct"]*100:.1f}%</b></p>
{"".join(cards)}</body></html>
"""
    with open(gp, "w", encoding="utf-8") as f:
        f.write(doc)
    return gp


def cmd_eval(args) -> int:
    blendray_exe = args.blendray_exe if (args.blendray_exe and os.path.isfile(args.blendray_exe)) else _discover_blendray_exe(SCRIPT_DIR)
    if not blendray_exe:
        print("ERROR: BlendRay.exe not found in native/build/", file=sys.stderr)
        return 1

    items = _load_eval_50(args.eval_file)
    if args.limit > 0:
        items = items[: args.limit]
    if not items:
        print("ERROR: Evaluation prompt list is empty.", file=sys.stderr)
        return 1

    eval_dir = os.path.join(args.work_dir, f"eval_{args.tag}")
    if os.path.isdir(eval_dir):
        shutil.rmtree(eval_dir, ignore_errors=True)
    os.makedirs(eval_dir, exist_ok=True)

    rows = []
    with LlamaServerSession(args.gguf_path, parallel_slots=args.parallel_slots) as srv:
        with ThreadPoolExecutor(max_workers=args.parallel_slots) as pool:
            futs = [
                (i, it, pool.submit(srv.chat_json, it["prompt"], 0.25, 42 + i))
                for i, it in enumerate(items)
            ]
            manifest = []
            for i, it, fut in sorted(futs, key=lambda x: x[0]):
                rec = {
                    "id": it.get("id", f"eval_{i:02d}"),
                    "category": it.get("category", "General"),
                    "prompt": it["prompt"],
                    "compiled": False,
                    "connected": False,
                    "components": 99,
                    "shapes": 0,
                    "reward": 0.0,
                    "sft_eligible": False,
                    "dsl": None,
                    "eval_dir": "",
                }
                try:
                    raw = fut.result()
                    comp = _try_compile_candidate(raw)
                except Exception:
                    comp = None
                if comp is not None:
                    raw_dsl, solved = comp
                    cdir = os.path.join(eval_dir, rec["id"])
                    os.makedirs(cdir, exist_ok=True)
                    sdf_path = os.path.join(cdir, "sdf.json")
                    with open(sdf_path, "w", encoding="utf-8") as sf:
                        json.dump(solved, sf, separators=(",", ":"))
                    rec["compiled"] = True
                    rec["dsl"] = raw_dsl
                    rec["eval_dir"] = cdir
                    manifest.append({"in": sdf_path, "out_dir": cdir})
                rows.append(rec)

    _run_blendray_eval_batch(blendray_exe, manifest, os.path.join(eval_dir, "manifest.jsonl"), args.res, args.render_samples)
    critic = VisionCritic(mode=args.vision)
    cat_buckets = {}
    for r in rows:
        if r["compiled"] and r["eval_dir"]:
            sc = score_candidate(r["eval_dir"], r["prompt"], critic)
            r["reward"] = float(sc["reward"])
            r["components"] = int(sc["connected_components"])
            r["shapes"] = int(sc["shape_count"])
            r["sft_eligible"] = bool(sc["sft_eligible"])
            r["connected"] = (r["components"] == 1)
        cat_buckets.setdefault(r["category"], []).append(r["reward"])

    n = len(rows)
    compiled_n = sum(1 for r in rows if r["compiled"])
    conn_n = sum(1 for r in rows if r["connected"])
    sft_n = sum(1 for r in rows if r["sft_eligible"])
    mean_r = sum(r["reward"] for r in rows) / max(1, n)
    per_cat = {c: round(sum(vals) / len(vals), 4) for c, vals in cat_buckets.items()}

    report = {
        "tag": args.tag,
        "total_prompts": n,
        "compiled_count": compiled_n,
        "compile_pct": round(compiled_n / max(1, n), 4),
        "connected_count": conn_n,
        "connected_pct": round(conn_n / max(1, n), 4),
        "sft_eligible_pct": round(sft_n / max(1, n), 4),
        "mean_reward": round(mean_r, 4),
        "per_category": per_cat,
    }
    report_path = os.path.join(eval_dir, f"eval_report_{args.tag}.json")
    with open(report_path, "w", encoding="utf-8") as rf:
        json.dump(report, rf, indent=2)
    gal_path = _write_eval_gallery(eval_dir, args.tag, report, rows)

    st = _load_state(args.work_dir)
    st["category_scores"].update(per_cat)
    st.setdefault("history", []).append({"action": "eval", **report, "ts": int(time.time())})
    _save_state(args.work_dir, st)
    print(
        f"EVAL_BENCH_DONE tag={args.tag} total={n} compiled={compiled_n} ({report['compile_pct']*100:.1f}%) "
        f"connected={conn_n} ({report['connected_pct']*100:.1f}%) mean_reward={report['mean_reward']:.4f} "
        f"report={report_path} gallery={gal_path}"
    )
    return 0


# ---------------------------------------------------------------------------
# Subcommand: promote
# ---------------------------------------------------------------------------
def cmd_promote(args) -> int:
    cand_rep_p = os.path.join(args.work_dir, f"eval_{args.candidate_tag}", f"eval_report_{args.candidate_tag}.json")
    base_rep_p = os.path.join(args.work_dir, f"eval_{args.baseline_tag}", f"eval_report_{args.baseline_tag}.json")
    if not os.path.isfile(cand_rep_p) or not os.path.isfile(base_rep_p):
        print(f"ERROR: Missing eval report(s): {cand_rep_p} / {base_rep_p}", file=sys.stderr)
        return 1
    if not os.path.isfile(args.candidate_gguf):
        print(f"ERROR: Candidate GGUF not found: {args.candidate_gguf}", file=sys.stderr)
        return 1

    with open(cand_rep_p, "r", encoding="utf-8") as f:
        cand = json.load(f)
    with open(base_rep_p, "r", encoding="utf-8") as f:
        base = json.load(f)

    dr = cand["mean_reward"] - base["mean_reward"]
    dc = cand["connected_pct"] - base["connected_pct"]
    dp = cand["compile_pct"] - base["compile_pct"]
    ok = (dr >= args.min_gain) and (dc >= -0.02) and (dp >= -0.02)

    if ok:
        active_dst = os.path.join(SCRIPT_DIR, "models", "blendray-sdf-1.5b-active.gguf")
        if not args.dry_run:
            os.makedirs(os.path.dirname(active_dst), exist_ok=True)
            shutil.copy2(args.candidate_gguf, active_dst)
            st = _load_state(args.work_dir)
            st["champion_tag"] = args.candidate_tag
            st["champion_gguf"] = active_dst
            st["champion_mean_reward"] = cand["mean_reward"]
            st.setdefault("history", []).append({
                "action": "promote",
                "candidate": args.candidate_tag,
                "baseline": args.baseline_tag,
                "delta_reward": round(dr, 4),
                "ts": int(time.time()),
            })
            _save_state(args.work_dir, st)
        print(
            f"PROMOTE_ACCEPTED cand={args.candidate_tag} base={args.baseline_tag} "
            f"delta_reward={dr:+.4f} delta_conn={dc:+.4f} delta_compile={dp:+.4f} dry_run={args.dry_run}"
        )
    else:
        print(
            f"PROMOTE_REJECTED cand={args.candidate_tag} base={args.baseline_tag} "
            f"delta_reward={dr:+.4f} (need >= {args.min_gain:+.4f}) delta_conn={dc:+.4f} delta_compile={dp:+.4f}"
        )
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="BlendRay Recursive Self-Learning Orchestrator")
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_mine = sub.add_parser("mine", help="Run curriculum mining + evolutionary DSL breeding")
    p_mine.add_argument("--gen", type=int, default=0)
    p_mine.add_argument("--work-dir", default=_default_work_dir())
    p_mine.add_argument("--gguf-path", default="")
    p_mine.add_argument("--blendray-exe", default="")
    p_mine.add_argument("--prompts-per-round", type=int, default=12)
    p_mine.add_argument("--samples-per-prompt", type=int, default=8)
    p_mine.add_argument("--evolve-mutants", type=int, default=4)
    p_mine.add_argument("--res", default="256x256")
    p_mine.add_argument("--render-samples", type=int, default=2)
    p_mine.add_argument("--vision", default="auto", choices=["auto", "on", "off"])
    p_mine.add_argument("--seed", type=int, default=1337)

    p_mix = sub.add_parser("mix", help="Build training package with Golden Anchor safeguard & DPO pairs")
    p_mix.add_argument("--gen", type=int, default=0)
    p_mix.add_argument("--work-dir", default=_default_work_dir())
    p_mix.add_argument("--golden-train", default=os.path.join(SCRIPT_DIR, "dataset", "train.jsonl"))
    p_mix.add_argument("--golden-val", default=os.path.join(SCRIPT_DIR, "dataset", "val.jsonl"))
    p_mix.add_argument("--user-in", default=os.path.join(SCRIPT_DIR, "dataset", "user_schematics.jsonl"))
    p_mix.add_argument("--min-golden-ratio", type=float, default=0.45)
    p_mix.add_argument("--seed", type=int, default=42)

    p_eval = sub.add_parser("eval", help="Evaluate model deterministically on frozen eval_50.jsonl")
    p_eval.add_argument("--tag", required=True)
    p_eval.add_argument("--work-dir", default=_default_work_dir())
    p_eval.add_argument("--gguf-path", default="")
    p_eval.add_argument("--blendray-exe", default="")
    p_eval.add_argument("--eval-file", default=os.path.join(SCRIPT_DIR, "eval_50.jsonl"))
    p_eval.add_argument("--limit", type=int, default=0)
    p_eval.add_argument("--res", default="256x256")
    p_eval.add_argument("--render-samples", type=int, default=2)
    p_eval.add_argument("--vision", default="auto", choices=["auto", "on", "off"])
    p_eval.add_argument("--parallel-slots", type=int, default=4)

    p_prom = sub.add_parser("promote", help="Promote candidate GGUF only if held-out eval improves")
    p_prom.add_argument("--candidate-tag", required=True)
    p_prom.add_argument("--candidate-gguf", required=True)
    p_prom.add_argument("--baseline-tag", required=True)
    p_prom.add_argument("--work-dir", default=_default_work_dir())
    p_prom.add_argument("--min-gain", type=float, default=0.01)
    p_prom.add_argument("--dry-run", action="store_true")

    args = parser.parse_args()
    if args.cmd == "mine":
        return cmd_mine(args)
    if args.cmd == "mix":
        return cmd_mix(args)
    if args.cmd == "eval":
        return cmd_eval(args)
    if args.cmd == "promote":
        return cmd_promote(args)
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
