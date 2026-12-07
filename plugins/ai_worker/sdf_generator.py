#!/usr/bin/env python3
"""BlendRay AI Native SDF Schematic Generator (Semantic Layout DSL + Vulkan llama.cpp + Ollama)."""

import argparse
import base64
import importlib.util
import json
import math
import os
import re
import subprocess
import sys
import tempfile
import urllib.error
import urllib.request

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
if SCRIPT_DIR not in sys.path:
    sys.path.insert(0, SCRIPT_DIR)

from layout_solver import MATERIAL_PRESETS, shapes_to_dsl, solve_layout  # noqa: E402

PRIMITIVES = {
    "sphere": "sphere",
    "box": "box",
    "cube": "box",
    "torus": "torus",
    "ring": "torus",
    "cylinder": "cylinder",
    "capsule": "capsule",
    "cone": "cone",
    "ellipsoid": "ellipsoid",
    "hexprism": "hexprism",
    "hex": "hexprism",
    "pyramid": "pyramid",
    "trapezoid": "trapezoid",
    "curve": "curve",
    "polygon": "polygon",
    "polyline": "polygon",
    "helix": "helix",
    "sweep": "sweep",
}

CSG_OPS = {
    "union": "union",
    "add": "union",
    "subtract": "subtract",
    "sub": "subtract",
    "cut": "subtract",
    "intersect": "intersect",
    "int": "intersect",
    "paint": "paint",
}

PROC_MATS = {
    "none": "none",
    "wood": "wood",
    "fabric": "fabric",
    "stone": "stone",
    "metal": "metal",
    "painted": "painted",
    "plastic": "plastic",
}

ARRAY_MODES = {
    "none": 0,
    "linear": 1,
    "radial": 2,
}

SYSTEM_PROMPT = """You are an expert 3D SDF modeler for BlendRay.
Build any object as semantic "parts" attached with spatial relations — BlendRay's solver computes all exact 3D coordinates automatically!

PRIMITIVES ("type"):
"sphere" (size:[r,r,r]), "ellipsoid" (size:[rx,ry,rz]), "box" (size:[hx,hy,hz], rnd:0..0.15),
"cylinder" (size:[r,hy,r], taper:-0.9..0.9, hole:0..0.8), "capsule" (size:[r,hy,r]),
"cone" (size:[r,hy,r]), "torus" (size:[majorR,tubeR,tubeR] or use "around"),
"hexprism" (size:[r,hy,r]), "pyramid" (size:[hb,hy,hb]), "trapezoid" (size:[hx,hy,hz], trapTopWidth:0..1).

CSG & SMOOTHNESS:
- "op": "union" (default) | "subtract" (hollows/cuts when placed with "inside") | "paint"
- "k": 0.03..0.15 for smooth organic blending; "rot": [rx,ry,rz] degrees.

SPATIAL RELATIONS (choose ONE per part; optional "bias":[dx,dy,dz], "overlap":0.02, "at_y":0..1):
- "on":"ground" -> rests cleanly on floor
- "above":"<id>" / "below":"<id>" -> stacked vertically on <id>
- "front_of":"<id>" / "back_of":"<id>" / "left_of":"<id>" / "right_of":"<id>"
- "sides_of":"<id>" -> auto-mirrored L/R pair (arms, wheels, handles, ears)
- "face_pair":"<id>" -> symmetric front pair ("spread":0.2..0.8, eyes/headlights)
- "under_corners":"<id>" -> 4 corner legs reaching the ground ("inset":0.04)
- "inside":"<id>" -> auto-fitted inner cavity/cutout ("inset":0.06)
- "nested_in":"<id>" -> centered inside cavity (gems, bulbs, potion liquid, cores)
- "around":"<id>" -> auto-sized collar/belt ring ("tube":0.03, "at_y":0.5)
- "ring_on_top":"<id>" -> radial ring on top rim ("count":4..12, spikes/petals/pillars)

MATERIAL PRESETS ("mat", or custom "col":"#rrggbb", "roughness", "metallic", "emission"):
dark_metal, gold, silver, bronze, copper, iron, obsidian, oak_wood, walnut_wood, stone, marble,
fabric_red, fabric_blue, fabric_green, fabric_purple, leather, matte_white, plastic_black,
glass, water, amethyst_glow, cyan_glow, amber_glow, emerald_glow, crimson_glow.

OUTPUT STRICT JSON ONLY ({"group_name": "...", "parts": [...]}):

EXAMPLE 1 ("glowing amethyst chalice relic"):
{
  "group_name": "Amethyst Relic Chalice",
  "parts": [
    {"id": "base", "type": "cylinder", "size": [0.42, 0.14, 0.42], "taper": 0.35, "rnd": 0.02, "on": "ground", "mat": "dark_metal"},
    {"id": "stem", "type": "ellipsoid", "size": [0.18, 0.25, 0.17], "above": "base", "overlap": 0.04, "k": 0.04, "mat": "gold"},
    {"id": "cup", "type": "cylinder", "size": [0.46, 0.30, 0.46], "taper": -0.22, "above": "stem", "overlap": 0.04, "mat": "dark_metal"},
    {"id": "hollow", "type": "cylinder", "op": "subtract", "inside": "cup", "inset": 0.08, "bias": [0, 0.08, 0]},
    {"id": "trim", "type": "torus", "around": "cup", "at_y": 0.32, "tube": 0.035, "mat": "gold"},
    {"id": "spikes", "type": "cone", "size": [0.08, 0.22, 0.08], "ring_on_top": "cup", "count": 8, "mat": "dark_metal"},
    {"id": "orb", "type": "sphere", "size": [0.24, 0.24, 0.24], "nested_in": "cup", "at_y": 0.65, "mat": "amethyst_glow"}
  ]
}

EXAMPLE 2 ("purple stylized octopus merchant with glowing cyan gems"):
{
  "group_name": "Octopus Merchant",
  "parts": [
    {"id": "pedestal", "type": "cylinder", "size": [0.56, 0.08, 0.56], "on": "ground", "mat": "stone"},
    {"id": "tentacles", "type": "capsule", "size": [0.09, 0.28, 0.09], "rot": [0, 0, -52], "ring_on_top": "pedestal", "inset": 0.18, "count": 6, "k": 0.08, "mat": "fabric_purple"},
    {"id": "body", "type": "ellipsoid", "size": [0.34, 0.36, 0.32], "above": "pedestal", "overlap": 0.02, "k": 0.06, "mat": "fabric_purple"},
    {"id": "vest", "type": "cylinder", "size": [0.35, 0.18, 0.35], "nested_in": "body", "at_y": 0.42, "mat": "leather"},
    {"id": "belt", "type": "torus", "around": "vest", "at_y": 0.35, "tube": 0.035, "mat": "gold"},
    {"id": "head", "type": "sphere", "size": [0.30, 0.28, 0.29], "above": "body", "overlap": 0.08, "k": 0.06, "mat": "fabric_purple"},
    {"id": "eyes", "type": "sphere", "size": [0.055, 0.065, 0.04], "face_pair": "head", "spread": 0.44, "at_y": 0.60, "mat": "amber_glow"},
    {"id": "hat", "type": "cone", "size": [0.30, 0.26, 0.30], "above": "head", "overlap": 0.04, "mat": "fabric_blue"},
    {"id": "arms", "type": "capsule", "size": [0.065, 0.22, 0.065], "rot": [0, 0, -32], "sides_of": "body", "at_y": 0.60, "k": 0.05, "mat": "fabric_purple"},
    {"id": "chest_gem", "type": "sphere", "size": [0.075, 0.075, 0.075], "front_of": "vest", "at_y": 0.55, "mat": "cyan_glow"}
  ]
}

Design 6 to 20 well-proportioned semantic parts representing the user request cleanly. Output ONLY valid JSON."""


def fail(code: int, msg: str) -> None:
    single = " ".join(str(msg).strip().splitlines())
    sys.stderr.write(f"ERROR: {single}\n")
    sys.stderr.flush()
    sys.exit(code)


def clamp_f(v, lo: float, hi: float, default: float) -> float:
    try:
        f = float(v)
        if not math.isfinite(f):
            return default
        return max(lo, min(hi, f))
    except Exception:
        return default


def clamp_i(v, lo: int, hi: int, default: int) -> int:
    try:
        return max(lo, min(hi, int(round(float(v)))))
    except Exception:
        return default


def parse_vec3(v, lo: float, hi: float, default) -> list:
    if isinstance(v, (list, tuple)) and len(v) >= 3:
        return [
            round(clamp_f(v[0], lo, hi, default[0]), 4),
            round(clamp_f(v[1], lo, hi, default[1]), 4),
            round(clamp_f(v[2], lo, hi, default[2]), 4),
        ]
    return [float(default[0]), float(default[1]), float(default[2])]


def parse_color(v, default=(0.8, 0.8, 0.8)) -> list:
    if isinstance(v, str):
        s = v.strip().lstrip("#")
        if len(s) == 3:
            s = "".join(ch * 2 for ch in s)
        if len(s) == 6:
            try:
                r = int(s[0:2], 16) / 255.0
                g = int(s[2:4], 16) / 255.0
                b = int(s[4:6], 16) / 255.0
                return [round(r, 4), round(g, 4), round(b, 4)]
            except ValueError:
                pass
    if isinstance(v, (list, tuple)) and len(v) >= 3:
        vals = [clamp_f(v[i], 0.0, 255.0, default[i]) for i in range(3)]
        if max(vals) > 1.0:
            vals = [x / 255.0 for x in vals]
        return [round(clamp_f(x, 0.0, 1.0, default[i]), 4) for i, x in enumerate(vals)]
    return [float(default[0]), float(default[1]), float(default[2])]


def extract_json_text(raw: str) -> str:
    txt = raw.strip()
    fence = re.search(r"```(?:json)?\s*([\s\S]*?)```", txt, flags=re.IGNORECASE)
    if fence:
        txt = fence.group(1).strip()
    start = txt.find("{")
    if start < 0:
        return txt
    depth = 0
    in_str = False
    esc = False
    for i in range(start, len(txt)):
        ch = txt[i]
        if esc:
            esc = False
            continue
        if in_str:
            if ch == "\\":
                esc = True
            elif ch == '"':
                in_str = False
            continue
        if ch == '"':
            in_str = True
        elif ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return txt[start : i + 1]
    end = txt.rfind("}")
    if end > start:
        return txt[start : end + 1]
    return txt[start:]


def validate_and_normalize_schematic(raw_text: str) -> dict:
    json_str = extract_json_text(raw_text)
    try:
        data = json.loads(json_str)
    except Exception as exc:
        raise ValueError(f"Model returned invalid JSON: {exc}")

    if isinstance(data, list):
        if data and isinstance(data[0], dict) and any(k in data[0] for k in ("on", "above", "below", "front_of", "back_of", "sides_of", "face_pair", "under_corners", "inside", "nested_in", "around", "ring_on_top", "mat")):
            data = {"group_name": "AI Schematic", "parts": data}
        else:
            data = {"group_name": "AI Schematic", "shapes": data}
    if not isinstance(data, dict):
        raise ValueError("Top-level JSON must be an object with 'parts' or 'shapes'.")

    # Dual-mode: if Semantic Layout DSL ("parts") is provided, solve constraints into exact shapes[]
    if isinstance(data.get("parts"), list) and len(data["parts"]) > 0 and not data.get("shapes"):
        data = solve_layout(data)

    raw_shapes = data.get("shapes")
    if not isinstance(raw_shapes, list) or len(raw_shapes) == 0:
        raise ValueError("JSON contains no 'parts' or 'shapes' entries.")

    group_name = str(data.get("group_name") or data.get("name") or "AI Schematic").strip()[:48]
    if not group_name:
        group_name = "AI Schematic"

    clean_shapes = []
    for idx, item in enumerate(raw_shapes[:64]):
        if not isinstance(item, dict):
            continue
        t_raw = str(item.get("type", "sphere")).strip().lower()
        s_type = PRIMITIVES.get(t_raw, "sphere")
        op_raw = str(item.get("op", "union")).strip().lower()
        s_op = CSG_OPS.get(op_raw, "union")
        pm_raw = str(item.get("procMat", "none")).strip().lower()
        s_pm = PROC_MATS.get(pm_raw, "none")

        am_raw = item.get("arrayMode", 0)
        if isinstance(am_raw, str):
            array_mode = ARRAY_MODES.get(am_raw.strip().lower(), 0)
        else:
            array_mode = clamp_i(am_raw, 0, 2, 0)

        mir_raw = item.get("mirror", [False, False, False])
        if isinstance(mir_raw, (list, tuple)) and len(mir_raw) >= 3:
            mirror = [bool(mir_raw[0]), bool(mir_raw[1]), bool(mir_raw[2])]
        else:
            mirror = [False, False, False]

        size = parse_vec3(item.get("size"), 0.02, 4.0, [0.35, 0.35, 0.35])
        if s_type in ("cylinder", "capsule", "cone", "hexprism", "pyramid"):
            size[2] = size[0]

        name = str(item.get("name") or f"Part {idx + 1}").strip()[:40] or f"Part {idx + 1}"

        entry = {
            "name": name,
            "type": s_type,
            "op": s_op,
            "pos": parse_vec3(item.get("pos"), -6.0, 6.0, [0.0, 0.0, 0.0]),
            "size": size,
            "rot": parse_vec3(item.get("rot"), -180.0, 180.0, [0.0, 0.0, 0.0]),
            "rnd": round(clamp_f(item.get("rnd", 0.0), 0.0, 0.5, 0.0), 4),
            "k": round(clamp_f(item.get("k", 0.0), 0.0, 0.5, 0.0), 4),
            "col": parse_color(item.get("col"), (0.78, 0.78, 0.80)),
            "roughness": round(clamp_f(item.get("roughness", 0.45), 0.02, 1.0, 0.45), 4),
            "metallic": round(clamp_f(item.get("metallic", 0.0), 0.0, 1.0, 0.0), 4),
            "emission": round(clamp_f(item.get("emission", 0.0), 0.0, 20.0, 0.0), 4),
            "emissiveCol": parse_color(item.get("emissiveCol"), (1.0, 0.67, 0.27)),
            "transmission": round(clamp_f(item.get("transmission", 0.0), 0.0, 1.0, 0.0), 4),
            "ior": round(clamp_f(item.get("ior", 1.5), 1.0, 2.5, 1.5), 4),
            "sss": round(clamp_f(item.get("sss", 0.0), 0.0, 1.0, 0.0), 4),
            "clearcoat": round(clamp_f(item.get("clearcoat", 0.0), 0.0, 1.0, 0.0), 4),
            "mirror": mirror,
            "shell": round(clamp_f(item.get("shell", 0.0), 0.0, 0.4, 0.0), 4),
            "hole": round(clamp_f(item.get("hole", 0.0), 0.0, 0.9, 0.0), 4),
            "chamfer": bool(item.get("chamfer", False)),
            "twist": round(clamp_f(item.get("twist", 0.0), -3.0, 3.0, 0.0), 4),
            "bend": round(clamp_f(item.get("bend", 0.0), -3.0, 3.0, 0.0), 4),
            "taper": round(clamp_f(item.get("taper", 0.0), -0.95, 0.95, 0.0), 4),
            "arrayMode": array_mode,
            "arrayCount": clamp_i(item.get("arrayCount", 3), 2, 12, 3),
            "arraySpacing": round(clamp_f(item.get("arraySpacing", 1.0), 0.2, 4.0, 1.0), 4),
            "spherePower": round(clamp_f(item.get("spherePower", 2.0), 0.5, 8.0, 2.0), 4),
            "trapTopWidth": round(clamp_f(item.get("trapTopWidth", 0.0), 0.0, 1.0, 0.0), 4),
            "trapTopOffset": round(clamp_f(item.get("trapTopOffset", 0.0), -1.0, 1.0, 0.0), 4),
            "procMat": s_pm,
            "procScale": round(clamp_f(item.get("procScale", 1.0), 0.2, 6.0, 1.0), 4),
            "edgeWear": round(clamp_f(item.get("edgeWear", 0.0), 0.0, 1.0, 0.0), 4),
            "sheen": round(clamp_f(item.get("sheen", 0.0), 0.0, 1.0, 0.0), 4),
        }

        if s_type in ("curve", "polygon", "sweep"):
            raw_cp = item.get("cp")
            raw_cr = item.get("cr")
            pts = []
            rads = []
            min_r = 0.0 if s_type == "polygon" else 0.02
            if isinstance(raw_cp, list) and len(raw_cp) >= 3:
                for p_i, pt in enumerate(raw_cp[:8]):
                    pts.append(parse_vec3(pt, -4.0, 4.0, [0.0, 0.0, 0.0]))
                    r_val = raw_cr[p_i] if (isinstance(raw_cr, list) and p_i < len(raw_cr)) else 0.09
                    rads.append(round(clamp_f(r_val, min_r, 0.8, 0.09), 4))
            while len(pts) < 3:
                pts.append([round((len(pts) - 1) * 0.4, 4), 0.0, 0.0])
                rads.append(0.09)
            entry["curveCount"] = len(pts)
            entry["curve2D"] = bool(item.get("curve2D", s_type == "polygon"))
            if s_type == "polygon":
                entry["polyOpen"] = bool(item.get("polyOpen", False))
            if s_type == "sweep":
                entry["sweepProfile"] = int(max(0, min(5, int(item.get("sweepProfile", 1)))))
            entry["cp"] = pts
            entry["cr"] = rads

        trim_ax = int(max(0, min(6, int(item.get("trimAxis", 0)))))
        if trim_ax > 0:
            entry["trimAxis"] = trim_ax
            entry["trimOffset"] = round(clamp_f(item.get("trimOffset", 0.0), -3.0, 3.0, 0.0), 4)
            entry["trimSmooth"] = round(clamp_f(item.get("trimSmooth", 0.0), 0.0, 0.4, 0.0), 4)

        clean_shapes.append(entry)

    if not clean_shapes:
        raise ValueError("No valid shape objects found inside 'shapes'.")
    return {"group_name": group_name, "shapes": clean_shapes}


def _discover_gguf(script_dir: str, explicit_path: str = "") -> str:
    if explicit_path and os.path.isfile(explicit_path):
        return explicit_path
    models_dir = os.path.join(script_dir, "models")
    if not os.path.isdir(models_dir):
        return ""
    ggufs = sorted([f for f in os.listdir(models_dir) if f.lower().endswith(".gguf")])
    for f in ggufs:
        if f.lower().startswith("blendray-sdf"):
            return os.path.join(models_dir, f)
    return os.path.join(models_dir, ggufs[0]) if ggufs else ""


def _discover_llama_cli(script_dir: str) -> str:
    llama_dir = os.path.join(script_dir, "llama_bin")
    for exe in ("llama-completion.exe", "llama-cli.exe", "llama-completion", "llama-cli"):
        cand = os.path.join(llama_dir, exe)
        if os.path.isfile(cand):
            return cand
    return ""


def _probe_gguf(script_dir: str, explicit_path: str = "") -> str:
    mpath = _discover_gguf(script_dir, explicit_path)
    if not mpath:
        return "GGUF:MISSING:No .gguf model in plugins/ai_worker/models"
    cli = _discover_llama_cli(script_dir)
    if cli:
        return f"GGUF:OK:{os.path.basename(mpath)} (Vulkan)"
    if importlib.util.find_spec("llama_cpp") is None:
        return "GGUF:MISSING:llama.cpp runtime not installed — click Install Small Model"
    # Isolated check so AVX-512 wheels (0xC000001d on Zen2/etc.) never crash --probe
    try:
        cflags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
        rc = subprocess.run(
            [sys.executable, "-c", "import llama_cpp; llama_cpp.llama_print_system_info()"],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            timeout=6,
            creationflags=cflags,
        ).returncode
        if rc != 0:
            return "GGUF:MISSING:Incompatible llama-cpp CPU build — click Install Small Model"
    except Exception:
        return "GGUF:MISSING:Incompatible llama-cpp CPU build — click Install Small Model"
    return f"GGUF:OK:{os.path.basename(mpath)}"


def probe_all(base_url: str, gguf_path: str = "") -> int:
    gguf_line = _probe_gguf(os.path.dirname(os.path.abspath(__file__)), gguf_path)
    sys.stdout.write(gguf_line + "\n")
    url = base_url.rstrip("/") + "/api/tags"
    ollama_ok = False
    try:
        req = urllib.request.Request(url, method="GET")
        with urllib.request.urlopen(req, timeout=2.0) as resp:
            payload = json.loads(resp.read().decode("utf-8", errors="replace"))
        models = [m.get("name", "") for m in (payload.get("models") or []) if m.get("name")]
        sys.stdout.write("OLLAMA:OK:" + ",".join(models) + "\n")
        ollama_ok = True
    except Exception as exc:
        single = " ".join(str(exc).strip().splitlines())
        sys.stdout.write(f"OLLAMA:OFFLINE:{single}\n")
    sys.stdout.flush()
    return 0 if (ollama_ok or gguf_line.startswith("GGUF:OK:")) else 2


def call_local_gguf(gguf_path: str, user_text: str) -> str:
    script_dir = os.path.dirname(os.path.abspath(__file__))
    mpath = _discover_gguf(script_dir, gguf_path)
    if not mpath:
        fail(3, "No GGUF model found in plugins/ai_worker/models. Click 'Install Small Model (~1.1 GB)'.")

    cli = _discover_llama_cli(script_dir)
    if cli:
        sys.stdout.write("STAGE:loading_model\n")
        sys.stdout.flush()
        chat_prompt = (
            f"<|im_start|>system\n{SYSTEM_PROMPT}<|im_end|>\n"
            f"<|im_start|>user\n{user_text}<|im_end|>\n"
            "<|im_start|>assistant\n"
        )
        fd, tmp_prompt = tempfile.mkstemp(prefix="br_prompt_", suffix=".txt")
        try:
            with os.fdopen(fd, "w", encoding="utf-8") as tf:
                tf.write(chat_prompt)
            sys.stdout.write("STAGE:generating\n")
            sys.stdout.flush()
            cflags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
            threads = str(max(2, (os.cpu_count() or 4) // 2))
            last_err = ""
            for ngl in ("99", "0"):
                cmd = [
                    cli,
                    "-m", mpath,
                    "-f", tmp_prompt,
                    "-no-cnv",
                    "--no-display-prompt",
                    "-t", threads,
                    "-ngl", ngl,
                    "-c", "4096",
                    "-n", "1200",
                    "--temp", "0.25",
                    "-j", '{"type":"object"}',
                ]
                proc = subprocess.run(
                    cmd,
                    cwd=os.path.dirname(cli),
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    errors="replace",
                    timeout=180,
                    creationflags=cflags,
                )
                out = (proc.stdout or "").strip()
                if proc.returncode == 0 and out:
                    return out
                last_err = (proc.stderr or proc.stdout or f"exit={proc.returncode}").strip()
            fail(4, f"llama.cpp inference failed for '{os.path.basename(mpath)}': {last_err[:260]}")
        finally:
            try:
                os.remove(tmp_prompt)
            except OSError:
                pass
        return ""

    try:
        from llama_cpp import Llama
    except ImportError as exc:
        fail(3, f"llama.cpp runtime not installed ({exc}). Click 'Install Small Model (~1.1 GB)'.")

    sys.stdout.write("STAGE:loading_model\n")
    sys.stdout.flush()
    try:
        threads = max(2, (os.cpu_count() or 4) // 2)
        llm = Llama(model_path=mpath, n_ctx=4096, n_threads=threads, verbose=False)
    except Exception as exc:
        fail(4, f"Failed to load GGUF model '{os.path.basename(mpath)}': {exc}")

    sys.stdout.write("STAGE:generating\n")
    sys.stdout.flush()
    try:
        res = llm.create_chat_completion(
            messages=[
                {"role": "system", "content": SYSTEM_PROMPT},
                {"role": "user", "content": user_text},
            ],
            response_format={"type": "json_object"},
            temperature=0.25,
            max_tokens=1400,
        )
        content = (((res.get("choices") or [{}])[0].get("message") or {}).get("content")) or ""
        if not content.strip():
            fail(4, "Local GGUF model returned an empty response.")
        return content
    except Exception as exc:
        fail(4, f"Local GGUF inference failed: {exc}")
    return ""


def call_ollama_chat(base_url: str, model: str, user_text: str, image_path: str = "") -> str:
    url = base_url.rstrip("/") + "/api/chat"
    msg = {"role": "user", "content": user_text}
    if image_path:
        if not os.path.isfile(image_path):
            fail(2, f"Reference image not found: {image_path}")
        with open(image_path, "rb") as f:
            msg["images"] = [base64.b64encode(f.read()).decode("ascii")]

    payload = {
        "model": model,
        "messages": [
            {"role": "system", "content": SYSTEM_PROMPT},
            msg,
        ],
        "stream": False,
        "format": "json",
        "options": {
            "temperature": 0.35,
            "num_predict": 4096,
        },
    }
    req = urllib.request.Request(
        url,
        data=json.dumps(payload).encode("utf-8"),
        method="POST",
        headers={"Content-Type": "application/json"},
    )
    try:
        with urllib.request.urlopen(req, timeout=240.0) as resp:
            res = json.loads(resp.read().decode("utf-8", errors="replace"))
        content = ((res.get("message") or {}).get("content")) or res.get("response") or ""
        if not content.strip():
            fail(4, "Ollama returned an empty response.")
        return content
    except urllib.error.HTTPError as exc:
        body = exc.read().decode("utf-8", errors="replace")
        if exc.code == 404:
            fail(4, f"Ollama model '{model}' not found. Run: ollama pull {model}")
        fail(4, f"Ollama HTTP {exc.code}: {body[:200]}")
    except urllib.error.URLError as exc:
        fail(3, f"Cannot connect to Ollama at {base_url}. Is 'ollama serve' running? ({exc.reason})")
    except Exception as exc:
        fail(3, f"Ollama request failed: {exc}")
    return ""


def main() -> None:
    parser = argparse.ArgumentParser(description="BlendRay AI Native SDF Schematic Generator")
    parser.add_argument("--probe", action="store_true", help="Probe GGUF & Ollama availability")
    parser.add_argument("--validate-in", default="", help="Offline raw LLM JSON input file to validate/normalize")
    parser.add_argument("--engine", default="ollama", choices=["gguf", "ollama"], help="Generation engine")
    parser.add_argument("--gguf-path", default="", help="Explicit path to local .gguf model")
    parser.add_argument("--url", default="http://127.0.0.1:11434", help="Ollama base URL")
    parser.add_argument("--model", default="qwen2.5:7b", help="Ollama model tag")
    parser.add_argument("--prompt", default="", help="Object prompt")
    parser.add_argument("--image", default="", help="Optional reference image for vision models")
    parser.add_argument("--refine-json", default="", help="Optional existing group JSON to refine/edit")
    parser.add_argument("--out", default="", help="Output clean SDF schematic JSON path")
    args = parser.parse_args()

    if args.probe:
        sys.exit(probe_all(args.url, args.gguf_path))

    if args.validate_in:
        if not args.out:
            fail(2, "--out is required with --validate-in.")
        if not os.path.isfile(args.validate_in):
            fail(2, f"Validation input not found: {args.validate_in}")
        with open(args.validate_in, "r", encoding="utf-8") as f:
            raw = f.read()
        try:
            clean = validate_and_normalize_schematic(raw)
        except Exception as exc:
            fail(5, str(exc))
        os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
        with open(args.out, "w", encoding="utf-8") as f:
            json.dump(clean, f, indent=2)
        sys.stdout.write(f"DONE:{os.path.abspath(args.out)}\n")
        sys.stdout.flush()
        return

    if not args.out:
        fail(2, "--out is required.")
    if not args.prompt.strip() and not args.image.strip():
        fail(2, "Provide a text prompt or a reference image.")

    sys.stdout.write("STAGE:connecting\n")
    sys.stdout.flush()

    parts = []
    if args.refine_json and os.path.isfile(args.refine_json):
        with open(args.refine_json, "r", encoding="utf-8") as rf:
            ref_txt = rf.read()
        try:
            ref_obj = json.loads(ref_txt)
            if isinstance(ref_obj, dict) and isinstance(ref_obj.get("shapes"), list):
                ref_dsl = shapes_to_dsl(ref_obj)
                parts.append("EXISTING GROUP DSL:\n" + json.dumps(ref_dsl, separators=(",", ":")))
            else:
                parts.append("EXISTING GROUP DSL:\n" + ref_txt)
        except Exception:
            parts.append("EXISTING GROUP DSL:\n" + ref_txt)
    if args.prompt.strip():
        parts.append("USER REQUEST:\n" + args.prompt.strip())
    elif args.image.strip():
        parts.append("USER REQUEST:\nAnalyze the attached image and reconstruct it cleanly using BlendRay SDF shapes, CSG ops, and PBR materials.")
    if args.image.strip():
        parts.append("Use the attached reference image for exact silhouette, proportions, part hierarchy, and colors.")
    parts.append("Return strictly valid JSON matching the schema.")
    user_msg = "\n\n".join(parts)

    if args.engine == "gguf":
        raw_reply = call_local_gguf(args.gguf_path, user_msg)
    else:
        sys.stdout.write("STAGE:generating\n")
        sys.stdout.flush()
        raw_reply = call_ollama_chat(args.url, args.model.strip() or "qwen2.5:7b", user_msg, args.image.strip())

    sys.stdout.write("STAGE:validating\n")
    sys.stdout.flush()
    try:
        clean = validate_and_normalize_schematic(raw_reply)
    except Exception as exc:
        fail(5, str(exc))

    out_dir = os.path.dirname(os.path.abspath(args.out))
    if out_dir:
        os.makedirs(out_dir, exist_ok=True)
    with open(args.out, "w", encoding="utf-8") as f:
        json.dump(clean, f, indent=2)

    sys.stdout.write(f"DONE:{os.path.abspath(args.out)}\n")
    sys.stdout.flush()


if __name__ == "__main__":
    main()
