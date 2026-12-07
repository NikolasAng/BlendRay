#!/usr/bin/env python3
"""BlendRay AI Native SDF Schematic Generator (Local Ollama client + strict JSON validator)."""

import argparse
import base64
import importlib.util
import json
import math
import os
import re
import sys
import urllib.error
import urllib.request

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
Convert the user's description (and optional reference image) into a clean multi-part BlendRay native SDF schematic JSON object.

COORDINATE SYSTEM:
- Right-handed Y-up: +Y is up, +Z is front (facing viewer), +X is right.
- Ground plane sits at y = -1.0. Objects are centered horizontally around x = 0, z = 0, spanning roughly y = -1.0 to +0.8 (height ~1.2 to 2.2 units).
- Positions in "shapes" are local to the group at origin (0, 0, 0).

PRIMITIVE TYPES ("type"):
- "sphere": size [r, r, r]
- "ellipsoid": size [rx, ry, rz]
- "box": size [hx, hy, hz] (half-extents! rnd = corner bevel radius 0..0.15)
- "cylinder": size [r, halfHeight, r] (taper = -0.9..0.9 narrows top; hole = 0..0.8 makes hollow pipe)
- "capsule": size [r, halfHeight, r]
- "cone": size [r, halfHeight, r]
- "torus": size [majorR, tubeR, tubeR] (lies in XZ plane by default; rot [90,0,0] faces forward)
- "hexprism": size [r, halfHeight, r]
- "pyramid": size [halfBase, halfHeight, halfBase]
- "trapezoid": size [hx, hy, hz], trapTopWidth (0..1.0)
- "curve": spline tube defined by cp: [[x,y,z], ...] (3..8 points) and cr: [r0, ...] radii

CSG OPS ("op"):
- "union" (default; set k > 0 e.g. 0.04..0.18 for smooth organic blending with previous shapes!)
- "subtract" (carves/hollows out previous shapes; place AFTER the solid it cuts)
- "intersect" (keeps overlap)
- "paint" (recolors surface without changing geometry)

MODIFIERS:
- mirror: [boolX, boolY, boolZ] (use mirror: [true, false, false] for symmetric eyes, arms, spikes, legs!)
- shell: 0..0.25 (hollows surface)
- arrayMode: "none" | "linear" | "radial", arrayCount: 2..12, arraySpacing: 0.2..3.0 (great for crown spikes, ribs, pillars, bolts!)

PBR MATERIALS:
- col: "#rrggbb" hex OR [r, g, b] in 0..1
- roughness: 0.05..0.98
- metallic: 0.0..1.0
- emission: 0.0..6.0, emissiveCol: "#rrggbb" (great for glowing crystals, eyes, energy cores!)
- transmission: 0.0..1.0, ior: 1.0..2.5 (glass/gems)
- clearcoat: 0.0..1.0, edgeWear: 0.0..0.6
- procMat: "none" | "wood" | "fabric" | "stone" | "metal" | "painted" | "plastic"

OUTPUT FORMAT (STRICT JSON ONLY, NO PROSE):
{
  "group_name": "Short Title",
  "shapes": [
    {
      "name": "Base Pedestal",
      "type": "cylinder",
      "op": "union",
      "pos": [0.0, -0.75, 0.0],
      "size": [0.45, 0.22, 0.45],
      "rot": [0.0, 0.0, 0.0],
      "rnd": 0.03,
      "k": 0.05,
      "col": "#242632",
      "roughness": 0.35,
      "metallic": 0.85,
      "procMat": "metal",
      "edgeWear": 0.25
    }
  ]
}

EXAMPLE 1 ("glowing amethyst chalice relic with gold face stem"):
{
  "group_name": "Amethyst Relic Chalice",
  "shapes": [
    {"name": "Foot Base", "type": "cylinder", "pos": [0, -0.82, 0], "size": [0.42, 0.14, 0.42], "taper": 0.35, "rnd": 0.02, "col": "#1c1f2b", "roughness": 0.32, "metallic": 0.85, "procMat": "metal", "edgeWear": 0.2},
    {"name": "Gold Stem Face", "type": "ellipsoid", "pos": [0, -0.45, 0.02], "size": [0.19, 0.26, 0.18], "col": "#d4a63a", "roughness": 0.24, "metallic": 0.92, "k": 0.04},
    {"name": "Brow Band", "type": "box", "pos": [0, -0.22, 0.05], "size": [0.16, 0.04, 0.14], "rnd": 0.02, "col": "#b88628", "roughness": 0.28, "metallic": 0.90},
    {"name": "Crown Cup", "type": "cylinder", "pos": [0, 0.16, 0], "size": [0.48, 0.32, 0.48], "taper": -0.22, "rnd": 0.03, "col": "#1b1d28", "roughness": 0.34, "metallic": 0.82, "procMat": "metal", "edgeWear": 0.28},
    {"name": "Cup Hollow", "type": "cylinder", "op": "subtract", "pos": [0, 0.26, 0], "size": [0.39, 0.28, 0.39], "col": "#1b1d28"},
    {"name": "Gold Trim Ring", "type": "torus", "pos": [0, 0.02, 0], "size": [0.46, 0.035, 0.035], "col": "#e0b347", "roughness": 0.20, "metallic": 0.95},
    {"name": "Crown Spikes", "type": "cone", "pos": [0.42, 0.52, 0], "size": [0.09, 0.26, 0.09], "arrayMode": "radial", "arrayCount": 8, "col": "#252938", "roughness": 0.30, "metallic": 0.88},
    {"name": "Amethyst Core Orb", "type": "sphere", "pos": [0, 0.38, 0], "size": [0.28, 0.28, 0.28], "col": "#a65cff", "roughness": 0.08, "transmission": 0.82, "ior": 1.55, "emission": 2.4, "emissiveCol": "#b46cff", "clearcoat": 0.8}
  ]
}

EXAMPLE 2 ("warm wooden desk lamp"):
{
  "group_name": "Studio Desk Lamp",
  "shapes": [
    {"name": "Weighted Base", "type": "cylinder", "pos": [0, -0.92, 0], "size": [0.38, 0.07, 0.38], "rnd": 0.02, "col": "#6e472b", "roughness": 0.55, "procMat": "wood"},
    {"name": "Lower Arm", "type": "capsule", "pos": [0, -0.52, -0.10], "size": [0.04, 0.36, 0.04], "rot": [-18, 0, 0], "col": "#2c2f36", "roughness": 0.35, "metallic": 0.8},
    {"name": "Upper Arm", "type": "capsule", "pos": [0, -0.04, 0.02], "size": [0.035, 0.34, 0.035], "rot": [28, 0, 0], "col": "#2c2f36", "roughness": 0.35, "metallic": 0.8, "k": 0.03},
    {"name": "Shade Outer", "type": "cone", "pos": [0, 0.24, 0.22], "size": [0.26, 0.20, 0.26], "rot": [40, 0, 0], "col": "#d88d3a", "roughness": 0.38, "metallic": 0.35, "clearcoat": 0.4},
    {"name": "Shade Cutout", "type": "cone", "op": "subtract", "pos": [0, 0.19, 0.26], "size": [0.22, 0.18, 0.22], "rot": [40, 0, 0]},
    {"name": "Warm Bulb", "type": "sphere", "pos": [0, 0.17, 0.27], "size": [0.09, 0.09, 0.09], "col": "#fff0c8", "emission": 4.5, "emissiveCol": "#ffd584"}
  ]
}

Design 6 to 36 clean, well-proportioned shapes representing the subject thoroughly. Output ONLY valid JSON."""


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
    end = txt.rfind("}")
    if start >= 0 and end > start:
        return txt[start : end + 1]
    return txt


def validate_and_normalize_schematic(raw_text: str) -> dict:
    json_str = extract_json_text(raw_text)
    try:
        data = json.loads(json_str)
    except Exception as exc:
        raise ValueError(f"Model returned invalid JSON: {exc}")

    if isinstance(data, list):
        data = {"group_name": "AI Schematic", "shapes": data}
    if not isinstance(data, dict):
        raise ValueError("Top-level JSON must be an object with a 'shapes' array.")

    raw_shapes = data.get("shapes")
    if not isinstance(raw_shapes, list) or len(raw_shapes) == 0:
        raise ValueError("JSON contains no 'shapes' entries.")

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

        if s_type == "curve":
            raw_cp = item.get("cp")
            raw_cr = item.get("cr")
            pts = []
            rads = []
            if isinstance(raw_cp, list) and len(raw_cp) >= 3:
                for p_i, pt in enumerate(raw_cp[:8]):
                    pts.append(parse_vec3(pt, -4.0, 4.0, [0.0, 0.0, 0.0]))
                    r_val = raw_cr[p_i] if (isinstance(raw_cr, list) and p_i < len(raw_cr)) else 0.09
                    rads.append(round(clamp_f(r_val, 0.02, 0.8, 0.09), 4))
            while len(pts) < 3:
                pts.append([round((len(pts) - 1) * 0.4, 4), 0.0, 0.0])
                rads.append(0.09)
            entry["curveCount"] = len(pts)
            entry["curve2D"] = bool(item.get("curve2D", False))
            entry["cp"] = pts
            entry["cr"] = rads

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


def _probe_gguf(script_dir: str, explicit_path: str = "") -> str:
    if importlib.util.find_spec("llama_cpp") is None:
        return "GGUF:MISSING:llama-cpp-python not installed"
    mpath = _discover_gguf(script_dir, explicit_path)
    if not mpath:
        return "GGUF:MISSING:No .gguf model in plugins/ai_worker/models"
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
    try:
        from llama_cpp import Llama
    except ImportError as exc:
        fail(3, f"llama-cpp-python not installed ({exc}). Click 'Install Small Model (~1.1 GB)'.")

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
            temperature=0.35,
            max_tokens=2048,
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
            parts.append("EXISTING BLENDRAY SDF GROUP TO MODIFY/REFINE:\n" + rf.read())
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
