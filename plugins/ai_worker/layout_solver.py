#!/usr/bin/env python3
"""BlendRay Semantic Layout DSL + Deterministic 3D Constraint Solver.

Eliminates LLM 3D coordinate math errors by translating high-level spatial relations
(on: "ground", above, below, front_of, back_of, left_of, right_of, sides_of,
face_pair, under_corners, inside, nested_in, around, ring_on_top, bias/offset)
and compact material presets ("mat") into grounded BlendRay shapes[] JSON.
"""

import argparse
import copy
import json
import math
import os
import re
import sys

MATERIAL_PRESETS = {
    "dark_metal": {"col": [0.11, 0.12, 0.17], "roughness": 0.34, "metallic": 0.85, "procMat": "metal", "edgeWear": 0.24},
    "gold": {"col": [0.85, 0.66, 0.23], "roughness": 0.22, "metallic": 0.94, "procMat": "metal"},
    "silver": {"col": [0.81, 0.84, 0.89], "roughness": 0.20, "metallic": 0.95, "procMat": "metal"},
    "bronze": {"col": [0.71, 0.49, 0.23], "roughness": 0.28, "metallic": 0.90, "procMat": "metal", "edgeWear": 0.18},
    "copper": {"col": [0.76, 0.43, 0.25], "roughness": 0.26, "metallic": 0.90, "procMat": "metal"},
    "iron": {"col": [0.36, 0.39, 0.44], "roughness": 0.42, "metallic": 0.85, "procMat": "metal", "edgeWear": 0.28},
    "obsidian": {"col": [0.09, 0.10, 0.14], "roughness": 0.22, "metallic": 0.15, "clearcoat": 0.70},
    "oak_wood": {"col": [0.49, 0.31, 0.17], "roughness": 0.50, "procMat": "wood"},
    "walnut_wood": {"col": [0.31, 0.19, 0.11], "roughness": 0.44, "procMat": "wood", "clearcoat": 0.25},
    "stone": {"col": [0.44, 0.45, 0.48], "roughness": 0.84, "procMat": "stone", "edgeWear": 0.28},
    "marble": {"col": [0.91, 0.90, 0.87], "roughness": 0.18, "clearcoat": 0.80, "procMat": "stone"},
    "fabric_red": {"col": [0.62, 0.14, 0.18], "roughness": 0.80, "procMat": "fabric", "sheen": 0.45},
    "fabric_blue": {"col": [0.16, 0.30, 0.54], "roughness": 0.80, "procMat": "fabric", "sheen": 0.45},
    "fabric_green": {"col": [0.15, 0.42, 0.26], "roughness": 0.80, "procMat": "fabric", "sheen": 0.45},
    "fabric_purple": {"col": [0.44, 0.19, 0.56], "roughness": 0.78, "procMat": "fabric", "sheen": 0.45},
    "leather": {"col": [0.30, 0.18, 0.12], "roughness": 0.62, "sheen": 0.20},
    "matte_white": {"col": [0.92, 0.93, 0.95], "roughness": 0.45, "procMat": "painted"},
    "plastic_black": {"col": [0.10, 0.11, 0.14], "roughness": 0.48, "procMat": "plastic"},
    "glass": {"col": [0.85, 0.95, 1.0], "roughness": 0.04, "transmission": 0.88, "ior": 1.50, "clearcoat": 1.0},
    "water": {"col": [0.22, 0.72, 0.94], "roughness": 0.05, "transmission": 0.85, "ior": 1.33, "clearcoat": 0.9},
    "amethyst_glow": {"col": [0.65, 0.36, 1.0], "roughness": 0.08, "transmission": 0.75, "ior": 1.56, "emission": 2.6, "emissiveCol": [0.71, 0.42, 1.0]},
    "cyan_glow": {"col": [0.26, 0.88, 1.0], "roughness": 0.10, "emission": 3.4, "emissiveCol": [0.26, 0.88, 1.0]},
    "amber_glow": {"col": [1.0, 0.74, 0.28], "roughness": 0.12, "emission": 3.6, "emissiveCol": [1.0, 0.68, 0.22]},
    "emerald_glow": {"col": [0.22, 0.92, 0.48], "roughness": 0.10, "emission": 3.0, "emissiveCol": [0.22, 0.92, 0.48]},
    "crimson_glow": {"col": [0.98, 0.22, 0.26], "roughness": 0.10, "emission": 3.0, "emissiveCol": [0.98, 0.22, 0.26]},
}

MATERIAL_ALIASES = {
    "brass": "bronze",
    "wood": "oak_wood",
    "wooden": "oak_wood",
    "timber": "walnut_wood",
    "metal": "dark_metal",
    "steel": "silver",
    "chrome": "silver",
    "rock": "stone",
    "granite": "stone",
    "white": "matte_white",
    "black": "plastic_black",
    "red": "fabric_red",
    "crimson": "fabric_red",
    "blue": "fabric_blue",
    "green": "fabric_green",
    "purple": "fabric_purple",
    "violet": "fabric_purple",
    "crystal": "amethyst_glow",
    "glow": "cyan_glow",
    "cyan": "cyan_glow",
    "amber": "amber_glow",
    "fire": "amber_glow",
    "emerald": "emerald_glow",
}

RELATION_KEYS = (
    "on", "above", "below", "front_of", "back_of", "left_of", "right_of",
    "sides_of", "face_pair", "under_corners", "inside", "nested_in", "around", "ring_on_top",
)


def _clamp(v: float, lo: float, hi: float) -> float:
    return max(lo, min(hi, float(v)))


def _vec3(v, default=(0.0, 0.0, 0.0)) -> list:
    if isinstance(v, (list, tuple)) and len(v) >= 3:
        try:
            return [float(v[0]), float(v[1]), float(v[2])]
        except Exception:
            pass
    return [float(default[0]), float(default[1]), float(default[2])]


def _lerp(a: float, b: float, t: float) -> float:
    return a + (b - a) * float(t)


def _effective_extents(typ: str, size: list, rot: list) -> tuple[float, float, float, float]:
    """Return (hx, hy, hz, rad_xz) taking torus geometry & cardinal 90-deg rotations into account."""
    if typ == "torus":
        major = max(0.03, float(size[0]))
        tube = max(0.01, float(size[1]))
        rx, _, rz = abs(rot[0]) % 180.0, abs(rot[1]) % 180.0, abs(rot[2]) % 180.0
        if 45.0 < rx < 135.0:
            return major + tube, major + tube, tube, major
        if 45.0 < rz < 135.0:
            return tube, major + tube, major + tube, tube
        return major + tube, tube, major + tube, major

    sx, sy, sz = float(size[0]), float(size[1]), float(size[2])
    if typ in ("cylinder", "capsule", "cone", "hexprism", "pyramid"):
        sz = sx
    rx, _, rz = abs(rot[0]) % 180.0, abs(rot[1]) % 180.0, abs(rot[2]) % 180.0
    if 65.0 < rx < 115.0:
        sy, sz = sz, sy
    if 65.0 < rz < 115.0:
        sx, sy = sy, sx
    return max(0.02, sx), max(0.02, sy), max(0.02, sz), max(sx, sz)


def _expand_material(part: dict) -> dict:
    mat_props = {}
    mat_name = str(part.get("mat", "")).strip().lower().replace(" ", "_")
    mat_name = MATERIAL_ALIASES.get(mat_name, mat_name)
    if mat_name in MATERIAL_PRESETS:
        mat_props = copy.deepcopy(MATERIAL_PRESETS[mat_name])

    out = {}
    out["col"] = part.get("col", mat_props.get("col", [0.78, 0.78, 0.80]))
    out["roughness"] = part.get("roughness", mat_props.get("roughness", 0.45))
    for k in (
        "metallic", "emission", "emissiveCol", "transmission", "ior",
        "sss", "clearcoat", "procMat", "procScale", "edgeWear", "sheen",
    ):
        if k in part:
            out[k] = part[k]
        elif k in mat_props:
            out[k] = mat_props[k]
    return out


def _part_dependency(part: dict) -> str:
    for rk in RELATION_KEYS:
        if rk in part:
            val = str(part[rk]).strip()
            if rk == "on" and val.lower() == "ground":
                return ""
            return val
    return ""


def _resolve_single_part(part: dict, resolved: dict, idx: int) -> tuple[dict, dict]:
    typ = str(part.get("type", "sphere")).strip().lower()
    if typ == "cube":
        typ = "box"
    elif typ == "ring":
        typ = "torus"
    elif typ == "hex":
        typ = "hexprism"

    name = str(part.get("name") or part.get("id") or f"Part {idx + 1}").strip()[:40]
    rot = _vec3(part.get("rot"), (0.0, 0.0, 0.0))
    size = _vec3(part.get("size"), (0.28, 0.28, 0.28))
    if typ in ("cylinder", "capsule", "cone", "hexprism", "pyramid"):
        size[2] = size[0]

    op = str(part.get("op", "union")).strip().lower()
    mirror = list(part.get("mirror", [False, False, False]))
    if len(mirror) < 3:
        mirror = [False, False, False]

    array_mode = part.get("arrayMode", 0)
    array_count = int(part.get("arrayCount", 3))
    array_spacing = float(part.get("arraySpacing", 1.0))

    overlap = float(part.get("overlap", 0.02))
    at_y = _clamp(part.get("at_y", 0.5), 0.0, 1.0)
    at_z = _clamp(part.get("at_z", 0.0), -1.0, 1.0)

    hx, hy, hz, _ = _effective_extents(typ, size, rot)
    cx, cy, cz = 0.0, -1.0 + hy, 0.0

    rel_found = None
    for rk in RELATION_KEYS:
        if rk in part:
            rel_found = (rk, str(part[rk]).strip())
            break

    if rel_found is not None:
        rk, target_id = rel_found
        t = resolved.get(target_id)
        if rk == "on" and target_id.lower() == "ground":
            cx, cz = 0.0, 0.0
            cy = -1.0 + hy
        elif t is not None:
            if rk in ("above", "on"):
                cx, cz = t["cx"], t["cz"]
                cy = t["max_y"] + hy - overlap
            elif rk == "below":
                cx, cz = t["cx"], t["cz"]
                cy = t["min_y"] - hy + overlap
            elif rk == "front_of":
                cx = t["cx"]
                cy = _lerp(t["min_y"], t["max_y"], at_y)
                cz = t["cz"] + t["hz"] + hz - overlap
            elif rk == "back_of":
                cx = t["cx"]
                cy = _lerp(t["min_y"], t["max_y"], at_y)
                cz = t["cz"] - t["hz"] - hz + overlap
            elif rk == "left_of":
                cx = t["cx"] - t["hx"] - hx + overlap
                cy = _lerp(t["min_y"], t["max_y"], at_y)
                cz = t["cz"]
            elif rk == "right_of":
                cx = t["cx"] + t["hx"] + hx - overlap
                cy = _lerp(t["min_y"], t["max_y"], at_y)
                cz = t["cz"]
            elif rk == "sides_of":
                cx = t["cx"] + t["hx"] + hx - overlap
                cy = _lerp(t["min_y"], t["max_y"], at_y)
                cz = t["cz"] + at_z * t["hz"]
                mirror = [True, False, False]
            elif rk == "face_pair":
                spread = _clamp(part.get("spread", 0.42), 0.1, 0.95)
                fy = _clamp(part.get("at_y", 0.62), 0.0, 1.0)
                cx = t["cx"] + max(0.03, t["hx"] * spread)
                cy = _lerp(t["min_y"], t["max_y"], fy)
                cz = t["cz"] + t["hz"] + hz * 0.25 - overlap
                mirror = [True, False, False]
            elif rk == "under_corners":
                inset = float(part.get("inset", 0.04))
                to_ground = bool(part.get("to_ground", True))
                if to_ground and t["min_y"] > -0.92:
                    leg_h = _clamp((t["min_y"] + overlap - (-1.0)) * 0.5, 0.04, 1.5)
                    size[1] = round(leg_h, 4)
                    hx, hy, hz, _ = _effective_extents(typ, size, rot)
                    cy = -1.0 + hy
                else:
                    cy = t["min_y"] - hy + overlap
                cx = t["cx"] + max(0.05, t["hx"] - inset - hx)
                cz = t["cz"] + max(0.05, t["hz"] - inset - hz)
                mirror = [True, False, True]
            elif rk == "inside":
                if "size" not in part:
                    inset = float(part.get("inset", 0.06))
                    size = [
                        round(max(0.02, t["hx"] - inset), 4),
                        round(max(0.02, t["hy"] - inset * 0.5), 4),
                        round(max(0.02, t["hz"] - inset), 4),
                    ]
                    if typ in ("cylinder", "capsule", "cone", "hexprism", "pyramid"):
                        size[2] = size[0]
                    hx, hy, hz, _ = _effective_extents(typ, size, rot)
                cx, cy, cz = t["cx"], t["cy"], t["cz"]
            elif rk == "nested_in":
                cx = t["cx"]
                cy = _lerp(t["min_y"], t["max_y"], at_y)
                cz = t["cz"]
            elif rk == "around":
                typ = "torus"
                tube = _clamp(part.get("tube", size[1]), 0.012, 0.25)
                expand = float(part.get("expand", 0.0))
                major = _clamp(t["rad_xz"] + tube * 0.35 + expand, 0.05, 3.0)
                size = [round(major, 4), round(tube, 4), round(tube, 4)]
                hx, hy, hz, _ = _effective_extents(typ, size, rot)
                cx = t["cx"]
                cy = _lerp(t["min_y"], t["max_y"], at_y)
                cz = t["cz"]
            elif rk == "ring_on_top":
                count = max(2, min(12, int(part.get("count", part.get("arrayCount", 8)))))
                inset = float(part.get("inset", 0.04))
                r_ring = _clamp(t["rad_xz"] - inset, 0.06, 3.0)
                cx = t["cx"] + r_ring
                cy = t["max_y"] + hy - overlap
                cz = t["cz"]
                array_mode = "radial"
                array_count = count
        elif "pos" in part:
            cx, cy, cz = _vec3(part.get("pos"), (0.0, -1.0 + hy, 0.0))
    elif "pos" in part:
        cx, cy, cz = _vec3(part.get("pos"), (0.0, -1.0 + hy, 0.0))

    bias = _vec3(part.get("bias") or part.get("offset"), (0.0, 0.0, 0.0))
    cx += bias[0]
    cy += bias[1]
    cz += bias[2]

    shape = {
        "name": name,
        "type": typ,
        "op": op,
        "pos": [round(cx, 4), round(cy, 4), round(cz, 4)],
        "size": [round(max(0.02, min(4.0, s)), 4) for s in size],
        "rot": [round(r, 4) for r in rot],
        "mirror": [bool(mirror[0]), bool(mirror[1]), bool(mirror[2])],
    }
    shape.update(_expand_material(part))

    for opt in (
        "rnd", "k", "shell", "hole", "chamfer", "twist", "bend", "taper",
        "spherePower", "trapTopWidth", "trapTopOffset", "curve2D",
    ):
        if opt in part:
            shape[opt] = part[opt]

    if array_mode and array_mode != "none":
        shape["arrayMode"] = array_mode
        shape["arrayCount"] = array_count
        shape["arraySpacing"] = array_spacing

    if typ == "curve" and isinstance(part.get("cp"), list):
        shape["cp"] = part["cp"]
        if "cr" in part:
            shape["cr"] = part["cr"]

    hx, hy, hz, rad_xz = _effective_extents(typ, shape["size"], rot)
    if typ == "curve" and shape.get("cp"):
        xs = [p[0] for p in shape["cp"]]
        ys = [p[1] for p in shape["cp"]]
        zs = [p[2] for p in shape["cp"]]
        r0 = max(shape.get("cr", [0.06]))
        aabb = {
            "cx": (min(xs) + max(xs)) * 0.5,
            "cy": (min(ys) + max(ys)) * 0.5,
            "cz": (min(zs) + max(zs)) * 0.5,
            "hx": max(0.04, (max(xs) - min(xs)) * 0.5 + r0),
            "hy": max(0.04, (max(ys) - min(ys)) * 0.5 + r0),
            "hz": max(0.04, (max(zs) - min(zs)) * 0.5 + r0),
            "min_y": min(ys) - r0,
            "max_y": max(ys) + r0,
            "rad_xz": max(0.05, max((max(xs) - min(xs)) * 0.5, (max(zs) - min(zs)) * 0.5) + r0),
        }
    else:
        aabb = {
            "cx": cx,
            "cy": cy,
            "cz": cz,
            "hx": hx,
            "hy": hy,
            "hz": hz,
            "min_y": cy - hy,
            "max_y": cy + hy,
            "rad_xz": rad_xz,
        }
    return shape, aabb


def solve_layout(dsl_obj: dict) -> dict:
    """Resolve a Semantic Layout DSL dictionary into grounded BlendRay shapes[] JSON."""
    if not isinstance(dsl_obj, dict):
        raise ValueError("DSL input must be a JSON object.")
    raw_parts = dsl_obj.get("parts")
    if not isinstance(raw_parts, list) or not raw_parts:
        raise ValueError("DSL object has no 'parts' array.")

    group_name = str(dsl_obj.get("group_name") or dsl_obj.get("name") or "AI Schematic").strip()[:48] or "AI Schematic"

    # Dependency-ordered topological passes with cycle/missing-ref graceful fallback
    n = len(raw_parts)
    ids = []
    for i, p in enumerate(raw_parts):
        if isinstance(p, dict):
            pid = str(p.get("id") or p.get("name") or f"part_{i}").strip()
        else:
            pid = f"part_{i}"
        ids.append(pid)

    solved_shapes = [None] * n
    resolved_aabbs = {}
    remaining = list(range(n))

    for _ in range(n + 2):
        if not remaining:
            break
        progressed = False
        next_rem = []
        for idx in remaining:
            p = raw_parts[idx]
            if not isinstance(p, dict):
                continue
            dep = _part_dependency(p)
            if not dep or dep in resolved_aabbs:
                sh, aabb = _resolve_single_part(p, resolved_aabbs, idx)
                solved_shapes[idx] = sh
                resolved_aabbs[ids[idx]] = aabb
                progressed = True
            else:
                next_rem.append(idx)
        remaining = next_rem
        if not progressed:
            break

    # Resolve any leftover cyclic / missing-reference entries via fallback
    for idx in remaining:
        p = raw_parts[idx]
        if not isinstance(p, dict):
            continue
        sh, aabb = _resolve_single_part(p, resolved_aabbs, idx)
        solved_shapes[idx] = sh
        resolved_aabbs[ids[idx]] = aabb

    shapes = [s for s in solved_shapes if s is not None]
    if not shapes:
        raise ValueError("DSL layout produced 0 valid shapes.")

    # Post-solve vertical grounding (lowest solid sits at y = -1.0) & extreme height guard
    min_y = 1e9
    max_y = -1e9
    for s in shapes:
        if s.get("op", "union") == "subtract":
            continue
        if s.get("type") == "curve" and s.get("cp"):
            ys = [pt[1] for pt in s["cp"]]
            r0 = max(s.get("cr", [0.06]))
            min_y = min(min_y, min(ys) - r0)
            max_y = max(max_y, max(ys) + r0)
        else:
            _, hy, _, _ = _effective_extents(s["type"], s["size"], s.get("rot", [0, 0, 0]))
            min_y = min(min_y, s["pos"][1] - hy)
            max_y = max(max_y, s["pos"][1] + hy)

    if min_y < 1e8:
        dy = -1.0 - min_y
        if abs(dy) > 1e-4:
            for s in shapes:
                s["pos"][1] = round(_clamp(s["pos"][1] + dy, -5.8, 5.8), 4)
                if s.get("cp"):
                    s["cp"] = [[pt[0], round(_clamp(pt[1] + dy, -3.9, 3.9), 4), pt[2]] for pt in s["cp"]]
            max_y += dy
            min_y = -1.0

        total_h = max_y - min_y
        scale = 1.0
        if 0.01 < total_h < 0.35:
            scale = 0.65 / total_h
        elif total_h > 3.5:
            scale = 2.5 / total_h
        if abs(scale - 1.0) > 1e-4:
            for s in shapes:
                s["pos"] = [
                    round(_clamp(s["pos"][0] * scale, -5.8, 5.8), 4),
                    round(_clamp(-1.0 + (s["pos"][1] + 1.0) * scale, -5.8, 5.8), 4),
                    round(_clamp(s["pos"][2] * scale, -5.8, 5.8), 4),
                ]
                s["size"] = [round(_clamp(v * scale, 0.02, 4.0), 4) for v in s["size"]]
                if s.get("cp"):
                    s["cp"] = [
                        [round(pt[0] * scale, 4), round(-1.0 + (pt[1] + 1.0) * scale, 4), round(pt[2] * scale, 4)]
                        for pt in s["cp"]
                    ]
                    if s.get("cr"):
                        s["cr"] = [round(_clamp(r * scale, 0.02, 0.8), 4) for r in s["cr"]]

    return {"group_name": group_name, "shapes": shapes}


# ---------------------------------------------------------------------------
# Reverse Relation Inferrer: standard BlendRay shapes[] -> compact DSL parts[]
# ---------------------------------------------------------------------------
def _slugify(name: str, used: set) -> str:
    base = re.sub(r"[^a-z0-9]+", "_", name.lower()).strip("_") or "part"
    cand = base
    k = 2
    while cand in used:
        cand = f"{base}_{k}"
        k += 1
    used.add(cand)
    return cand


def _match_material_preset(shape: dict) -> tuple[str, dict]:
    col = shape.get("col", [0.8, 0.8, 0.8])
    met = float(shape.get("metallic", 0.0))
    em = float(shape.get("emission", 0.0))
    tr = float(shape.get("transmission", 0.0))
    pm = str(shape.get("procMat", "none")).lower()

    best_name = ""
    best_score = 1e9
    for mname, mp in MATERIAL_PRESETS.items():
        if (em > 0.2) != (mp.get("emission", 0.0) > 0.2):
            continue
        if (tr > 0.2) != (mp.get("transmission", 0.0) > 0.2):
            continue
        mc = mp["col"]
        d_col = sum(abs(col[i] - mc[i]) for i in range(3))
        d_met = abs(met - mp.get("metallic", 0.0)) * 0.45
        d_pm = 0.0 if pm == mp.get("procMat", "none") else 0.12
        score = d_col + d_met + d_pm
        if score < best_score:
            best_score = score
            best_name = mname

    overrides = {}
    if best_name and best_score < 0.38:
        mp = MATERIAL_PRESETS[best_name]
        if sum(abs(col[i] - mp["col"][i]) for i in range(3)) > 0.09:
            overrides["col"] = col
        if abs(float(shape.get("roughness", 0.45)) - mp.get("roughness", 0.45)) > 0.14:
            overrides["roughness"] = shape["roughness"]
        if abs(met - mp.get("metallic", 0.0)) > 0.15:
            overrides["metallic"] = met
        if abs(em - mp.get("emission", 0.0)) > 0.4:
            overrides["emission"] = em
            if "emissiveCol" in shape:
                overrides["emissiveCol"] = shape["emissiveCol"]
        return best_name, overrides

    overrides["col"] = col
    overrides["roughness"] = shape.get("roughness", 0.45)
    for k in ("metallic", "emission", "emissiveCol", "transmission", "ior", "sss", "clearcoat", "procMat", "edgeWear", "sheen"):
        if k in shape and shape[k] not in (0, 0.0, "none"):
            overrides[k] = shape[k]
    return "", overrides


def shapes_to_dsl(raw_obj: dict) -> dict:
    """Convert raw BlendRay shapes[] object into Semantic Layout DSL parts[]."""
    group_name = str(raw_obj.get("group_name") or raw_obj.get("name") or "Object").strip()[:48] or "Object"
    shapes = raw_obj.get("shapes") or []
    used_ids = set()
    parts = []
    prev = []  # list of (pid, shape, aabb)

    for s in shapes:
        typ = str(s.get("type", "sphere")).lower()
        name = str(s.get("name", "Part")).strip()
        pid = _slugify(name, used_ids)
        pos = _vec3(s.get("pos"), (0.0, 0.0, 0.0))
        size = _vec3(s.get("size"), (0.3, 0.3, 0.3))
        rot = _vec3(s.get("rot"), (0.0, 0.0, 0.0))
        hx, hy, hz, rad_xz = _effective_extents(typ, size, rot)
        op = str(s.get("op", "union")).lower()
        mirror = s.get("mirror", [False, False, False])
        amode = s.get("arrayMode", 0)

        p = {"id": pid, "name": name, "type": typ}
        if op != "union":
            p["op"] = op
        if rot != [0.0, 0.0, 0.0]:
            p["rot"] = rot

        # Compute exact anchor candidate vs prior parts
        matched_rel = False
        anchor_pos = list(pos)

        if op == "subtract" and prev:
            best_t = min(
                prev,
                key=lambda item: math.dist(pos, [item[2]["cx"], item[2]["cy"], item[2]["cz"]]),
            )
            tid, _, ta = best_t
            if math.dist(pos, [ta["cx"], ta["cy"], ta["cz"]]) < max(ta["hx"], ta["hy"], ta["hz"]) + 0.35:
                p["inside"] = tid
                p["size"] = [round(v, 4) for v in size]
                anchor_pos = [ta["cx"], ta["cy"], ta["cz"]]
                matched_rel = True

        if not matched_rel and (amode in (2, "radial")) and prev:
            best_t = max(prev, key=lambda item: item[2]["max_y"] if item[2]["max_y"] <= pos[1] + hy else -99.0)
            tid, _, ta = best_t
            p["ring_on_top"] = tid
            p["count"] = int(s.get("arrayCount", 6))
            p["size"] = [round(v, 4) for v in size]
            inset = round(ta["rad_xz"] - math.hypot(pos[0] - ta["cx"], pos[2] - ta["cz"]), 4)
            p["inset"] = inset
            anchor_pos = [ta["cx"] + max(0.06, ta["rad_xz"] - inset), ta["max_y"] + hy - 0.02, ta["cz"]]
            matched_rel = True

        if not matched_rel and typ == "torus" and prev:
            best_t = min(
                prev,
                key=lambda item: abs(pos[1] - item[2]["cy"]) + abs(pos[0] - item[2]["cx"]) + abs(pos[2] - item[2]["cz"]),
            )
            tid, _, ta = best_t
            if abs(pos[0] - ta["cx"]) < 0.15 and abs(pos[2] - ta["cz"]) < 0.15 and ta["min_y"] - 0.15 <= pos[1] <= ta["max_y"] + 0.15:
                tube = round(size[1], 4)
                p["around"] = tid
                p["tube"] = tube
                span_y = max(0.05, ta["max_y"] - ta["min_y"])
                at_y = round(_clamp((pos[1] - ta["min_y"]) / span_y, 0.0, 1.0), 3)
                p["at_y"] = at_y
                exp = round(size[0] - (ta["rad_xz"] + tube * 0.35), 4)
                if abs(exp) > 0.015:
                    p["expand"] = exp
                anchor_pos = [ta["cx"], _lerp(ta["min_y"], ta["max_y"], at_y), ta["cz"]]
                matched_rel = True

        if not matched_rel and typ != "curve":
            p["size"] = [round(v, 4) for v in size]
            if not prev and abs((pos[1] - hy) + 1.0) < 0.18:
                p["on"] = "ground"
                anchor_pos = [0.0, -1.0 + hy, 0.0]
                matched_rel = True
            elif prev:
                if mirror == [True, False, True]:
                    t_candidates = [it for it in prev if it[2]["min_y"] > pos[1] - 0.2]
                    best_t = (t_candidates[-1] if t_candidates else prev[-1])
                    tid, _, ta = best_t
                    p["under_corners"] = tid
                    inset = round(ta["hx"] - abs(pos[0] - ta["cx"]) - hx, 4)
                    p["inset"] = inset
                    p["to_ground"] = False
                    anchor_pos = [ta["cx"] + max(0.05, ta["hx"] - inset - hx), ta["min_y"] - hy + 0.02, ta["cz"] + max(0.05, ta["hz"] - inset - hz)]
                    matched_rel = True
                elif mirror == [True, False, False] and pos[0] >= 0.0:
                    best_t = min(prev, key=lambda item: abs(pos[1] - item[2]["cy"]))
                    tid, _, ta = best_t
                    span_y = max(0.05, ta["max_y"] - ta["min_y"])
                    if pos[2] > ta["cz"] + ta["hz"] * 0.5:
                        p["face_pair"] = tid
                        p["spread"] = round(_clamp(pos[0] / max(0.05, ta["hx"]), 0.1, 0.95), 3)
                        p["at_y"] = round(_clamp((pos[1] - ta["min_y"]) / span_y, 0.0, 1.0), 3)
                        anchor_pos = [
                            ta["cx"] + max(0.03, ta["hx"] * p["spread"]),
                            _lerp(ta["min_y"], ta["max_y"], p["at_y"]),
                            ta["cz"] + ta["hz"] + hz * 0.25 - 0.015,
                        ]
                    else:
                        p["sides_of"] = tid
                        p["at_y"] = round(_clamp((pos[1] - ta["min_y"]) / span_y, 0.0, 1.0), 3)
                        anchor_pos = [ta["cx"] + ta["hx"] + hx - 0.02, _lerp(ta["min_y"], ta["max_y"], p["at_y"]), ta["cz"]]
                    matched_rel = True

                if not matched_rel:
                    # Pick best structural anchor (above / below / front_of / back_of / nested_in)
                    tid, _, ta = prev[-1]
                    best_dist = 1e9
                    best_rel = None
                    for cand_id, _, ca in reversed(prev):
                        d = math.dist(pos, [ca["cx"], ca["cy"], ca["cz"]])
                        if d < best_dist:
                            best_dist = d
                            tid, ta = cand_id, ca
                    span_y = max(0.05, ta["max_y"] - ta["min_y"])
                    if abs(pos[0] - ta["cx"]) < ta["hx"] * 0.65 and abs(pos[2] - ta["cz"]) < ta["hz"] * 0.65:
                        if pos[1] >= ta["max_y"] - 0.15:
                            best_rel = ("above", tid, [ta["cx"], ta["max_y"] + hy - 0.02, ta["cz"]])
                        elif pos[1] <= ta["min_y"] + 0.15:
                            best_rel = ("below", tid, [ta["cx"], ta["min_y"] - hy + 0.02, ta["cz"]])
                        else:
                            at_y = round(_clamp((pos[1] - ta["min_y"]) / span_y, 0.0, 1.0), 3)
                            p["at_y"] = at_y
                            best_rel = ("nested_in", tid, [ta["cx"], _lerp(ta["min_y"], ta["max_y"], at_y), ta["cz"]])
                    elif pos[2] >= ta["cz"] + ta["hz"] * 0.6:
                        at_y = round(_clamp((pos[1] - ta["min_y"]) / span_y, 0.0, 1.0), 3)
                        p["at_y"] = at_y
                        best_rel = ("front_of", tid, [ta["cx"], _lerp(ta["min_y"], ta["max_y"], at_y), ta["cz"] + ta["hz"] + hz - 0.02])
                    elif pos[2] <= ta["cz"] - ta["hz"] * 0.6:
                        at_y = round(_clamp((pos[1] - ta["min_y"]) / span_y, 0.0, 1.0), 3)
                        p["at_y"] = at_y
                        best_rel = ("back_of", tid, [ta["cx"], _lerp(ta["min_y"], ta["max_y"], at_y), ta["cz"] - ta["hz"] - hz + 0.02])

                    if best_rel is not None:
                        p[best_rel[0]] = best_rel[1]
                        anchor_pos = best_rel[2]
                        matched_rel = True

        if not matched_rel:
            if "size" not in p:
                p["size"] = [round(v, 4) for v in size]
            p["pos"] = [round(v, 4) for v in pos]
        else:
            dx = round(pos[0] - anchor_pos[0], 4)
            dy = round(pos[1] - anchor_pos[1], 4)
            dz = round(pos[2] - anchor_pos[2], 4)
            if abs(dx) > 0.02 or abs(dy) > 0.02 or abs(dz) > 0.02:
                p["bias"] = [dx, dy, dz]

        mat_name, overrides = _match_material_preset(s)
        if mat_name:
            p["mat"] = mat_name
        p.update(overrides)

        for opt in ("rnd", "k", "shell", "hole", "chamfer", "twist", "bend", "taper", "spherePower", "trapTopWidth", "trapTopOffset", "curve2D"):
            if opt in s and s[opt] not in (0, 0.0, False):
                p[opt] = s[opt]
        if mirror != [False, False, False] and "sides_of" not in p and "face_pair" not in p and "under_corners" not in p:
            p["mirror"] = mirror
        if amode not in (0, "none") and "ring_on_top" not in p:
            p["arrayMode"] = amode
            p["arrayCount"] = int(s.get("arrayCount", 3))
            p["arraySpacing"] = float(s.get("arraySpacing", 1.0))
        if typ == "curve" and s.get("cp"):
            p["cp"] = s["cp"]
            if "cr" in s:
                p["cr"] = s["cr"]

        parts.append(p)
        aabb = {
            "cx": pos[0], "cy": pos[1], "cz": pos[2],
            "hx": hx, "hy": hy, "hz": hz,
            "min_y": pos[1] - hy, "max_y": pos[1] + hy, "rad_xz": rad_xz,
        }
        prev.append((pid, s, aabb))

    return {"group_name": group_name, "parts": parts}


# ---------------------------------------------------------------------------
# Comprehensive Self-Test
# ---------------------------------------------------------------------------
def run_self_test() -> int:
    # 1) Test all 14 relations + material presets + grounding + cycle fallback
    dsl_test = {
        "group_name": "Full Relation Rig",
        "parts": [
            {"id": "table_top", "type": "box", "size": [0.60, 0.06, 0.45], "pos": [0, 0.20, 0], "mat": "oak_wood"},
            {"id": "legs", "type": "cylinder", "size": [0.05, 0.35, 0.05], "under_corners": "table_top", "mat": "dark_metal"},
            {"id": "plinth", "type": "cylinder", "size": [0.30, 0.08, 0.30], "above": "table_top", "mat": "stone"},
            {"id": "cup", "type": "cylinder", "size": [0.24, 0.22, 0.24], "above": "plinth", "mat": "gold"},
            {"id": "cavity", "type": "cylinder", "op": "subtract", "inside": "cup", "inset": 0.04, "bias": [0, 0.05, 0]},
            {"id": "gem", "type": "sphere", "size": [0.12, 0.12, 0.12], "nested_in": "cup", "mat": "amethyst_glow"},
            {"id": "collar", "type": "torus", "around": "cup", "at_y": 0.6, "tube": 0.025, "mat": "silver"},
            {"id": "spikes", "type": "cone", "size": [0.04, 0.12, 0.04], "ring_on_top": "cup", "count": 6, "mat": "gold"},
            {"id": "handles", "type": "box", "size": [0.08, 0.12, 0.05], "sides_of": "cup", "mat": "bronze"},
            {"id": "nose", "type": "sphere", "size": [0.05, 0.05, 0.05], "front_of": "plinth", "mat": "amber_glow"},
            {"id": "backpack", "type": "box", "size": [0.12, 0.14, 0.08], "back_of": "cup", "mat": "leather"},
            {"id": "left_wing", "type": "box", "size": [0.10, 0.06, 0.10], "left_of": "cup", "mat": "copper"},
            {"id": "right_wing", "type": "box", "size": [0.10, 0.06, 0.10], "right_of": "cup", "mat": "copper"},
            {"id": "eyes", "type": "sphere", "size": [0.03, 0.03, 0.03], "face_pair": "cup", "mat": "cyan_glow"},
            {"id": "sub_base", "type": "box", "size": [0.40, 0.04, 0.30], "below": "table_top", "mat": "iron"},
            {"id": "cyclic_a", "type": "sphere", "size": [0.05, 0.05, 0.05], "above": "missing_id", "mat": "matte_white"},
        ],
    }
    solved = solve_layout(dsl_test)
    shapes = solved["shapes"]
    assert len(shapes) == len(dsl_test["parts"]), f"Expected {len(dsl_test['parts'])}, got {len(shapes)}"
    min_y = min(s["pos"][1] - _effective_extents(s["type"], s["size"], s["rot"])[1] for s in shapes if s["op"] != "subtract")
    assert abs(min_y + 1.0) < 0.01, f"Not grounded properly: min_y={min_y}"

    # Verify legs mirror, handles mirror, spikes radial, collar torus radius
    assert shapes[1]["mirror"] == [True, False, True]
    assert shapes[7]["arrayMode"] == "radial" and shapes[7]["arrayCount"] == 6
    assert shapes[8]["mirror"] == [True, False, False]
    assert shapes[13]["mirror"] == [True, False, False]

    # 2) Round-trip all 450 schematics in schematics_db.jsonl via shapes_to_dsl -> solve_layout
    db_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "schematics_db.jsonl")
    if os.path.isfile(db_path):
        db_cnt = 0
        with open(db_path, "r", encoding="utf-8") as f:
            for line in f:
                rec = json.loads(line)
                dsl = shapes_to_dsl(rec["output"])
                rebuilt = solve_layout(dsl)
                assert len(rebuilt["shapes"]) == len(rec["output"]["shapes"])
                db_cnt += 1
        assert db_cnt == 450, f"Expected 450 DB records, got {db_cnt}"
        print(f"LAYOUT_SOLVER_PASS self_test=16_parts db_roundtrip={db_cnt}/450")
    else:
        print("LAYOUT_SOLVER_PASS self_test=16_parts")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="BlendRay Semantic Layout DSL Solver")
    parser.add_argument("--self-test", action="store_true", help="Run unit tests & 450 schematics round-trip check")
    args = parser.parse_args()
    if args.self_test:
        return run_self_test()
    parser.print_help()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
