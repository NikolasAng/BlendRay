#!/usr/bin/env python3
"""Generate augmented generation & refinement (prompt -> BlendRay SDF JSON) chat pairs for LoRA training."""

import argparse
import copy
import json
import math
import os
import random
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
if SCRIPT_DIR not in sys.path:
    sys.path.insert(0, SCRIPT_DIR)

from layout_solver import shapes_to_dsl, solve_layout  # noqa: E402
from sdf_generator import SYSTEM_PROMPT  # noqa: E402

COLORS = [
    ("obsidian", [0.09, 0.10, 0.14]),
    ("gold", [0.85, 0.68, 0.25]),
    ("crimson", [0.78, 0.16, 0.18]),
    ("emerald", [0.14, 0.68, 0.34]),
    ("cobalt blue", [0.18, 0.42, 0.85]),
    ("amethyst purple", [0.58, 0.28, 0.82]),
    ("copper", [0.78, 0.42, 0.25]),
    ("matte white", [0.90, 0.90, 0.92]),
    ("walnut", [0.42, 0.25, 0.14]),
    ("cyber cyan", [0.16, 0.84, 0.92]),
    ("sandstone", [0.78, 0.65, 0.46]),
    ("bronze", [0.68, 0.48, 0.22]),
]

MATERIALS = [
    ("brushed metal", {"metallic": 0.9, "roughness": 0.26, "procMat": "metal", "edgeWear": 0.25}),
    ("wooden", {"metallic": 0.0, "roughness": 0.56, "procMat": "wood", "edgeWear": 0.08}),
    ("translucent glass", {"metallic": 0.0, "roughness": 0.08, "transmission": 0.85, "ior": 1.52, "clearcoat": 0.7}),
    ("weathered stone", {"metallic": 0.0, "roughness": 0.84, "procMat": "stone", "edgeWear": 0.32}),
    ("glossy painted", {"metallic": 0.0, "roughness": 0.20, "procMat": "painted", "clearcoat": 0.85}),
    ("matte plastic", {"metallic": 0.0, "roughness": 0.48, "procMat": "plastic"}),
]

PHRASINGS = [
    "Create a {adj} {name} in {color} {mat}",
    "{adj} {color} {mat} {name}",
    "A BlendRay 3D {name}, {color}, {mat} finish",
    "Design a stylized {name} made of {color} {mat}",
    "Model a {adj} {name} featuring {color} {mat} surfaces",
]


def _rotate_xz(pt: list, deg: float) -> list:
    if abs(deg) < 1e-4:
        return [round(pt[0], 4), round(pt[1], 4), round(pt[2], 4)]
    rad = math.radians(deg)
    c, s = math.cos(rad), math.sin(rad)
    x = pt[0] * c + pt[2] * s
    z = -pt[0] * s + pt[2] * c
    return [round(x, 4), round(pt[1], 4), round(z, 4)]


def mutate_entry(base_obj: dict, rng: random.Random) -> tuple[str, str, dict]:
    obj = copy.deepcopy(base_obj)
    name = obj.get("group_name", "Object")
    cname, crgb = rng.choice(COLORS)
    mname, mprops = rng.choice(MATERIALS)
    scale_x, scale_y, scale_z = 1.0, 1.0, 1.0
    adj = rng.choice(["compact", "tall", "stylized", "detailed", "wide", "sleek", "chunky"])
    if adj == "tall":
        scale_y = 1.24
    elif adj == "wide":
        scale_x, scale_z = 1.22, 1.22
    elif adj == "compact":
        scale_x = scale_y = scale_z = 0.82
    elif adj == "sleek":
        scale_x, scale_z = 0.86, 0.90
        scale_y = 1.12
    elif adj == "chunky":
        scale_x, scale_y, scale_z = 1.18, 0.94, 1.18

    yaw_deg = rng.choice([0.0, 0.0, -15.0, 15.0, 30.0])
    glow = rng.random() < 0.30
    smooth = adj == "stylized" and rng.random() < 0.5
    shapes = obj.get("shapes", [])
    for idx, s in enumerate(shapes):
        pos = s.get("pos", [0.0, 0.0, 0.0])
        sz = s.get("size", [0.3, 0.3, 0.3])
        scaled_pos = [pos[0] * scale_x, pos[1] * scale_y, pos[2] * scale_z]
        s["pos"] = _rotate_xz(scaled_pos, yaw_deg)
        s["size"] = [
            round(max(0.02, min(4.0, sz[0] * scale_x)), 4),
            round(max(0.02, min(4.0, sz[1] * scale_y)), 4),
            round(max(0.02, min(4.0, sz[2] * scale_z)), 4),
        ]
        if yaw_deg != 0.0:
            rot = list(s.get("rot", [0.0, 0.0, 0.0]))
            ry = rot[1] + yaw_deg
            if ry > 180.0:
                ry -= 360.0
            elif ry < -180.0:
                ry += 360.0
            s["rot"] = [round(rot[0], 4), round(ry, 4), round(rot[2], 4)]
        if s.get("cp"):
            s["cp"] = [_rotate_xz([p[0] * scale_x, p[1] * scale_y, p[2] * scale_z], yaw_deg) for p in s["cp"]]
        if idx % 2 == 0 or len(shapes) <= 2:
            s["col"] = crgb
            for k, v in mprops.items():
                s[k] = v
        if smooth and s.get("op", "union") == "union" and idx > 0:
            s["k"] = round(max(float(s.get("k", 0.0)), 0.06), 4)
        if glow and idx == len(shapes) - 1:
            s["emission"] = 2.8
            s["emissiveCol"] = crgb

    prompt = rng.choice(PHRASINGS).format(adj=adj, name=name.lower(), color=cname, mat=mname)
    edit_instr = f"Make it {adj} with a {cname} {mname} finish"
    if glow:
        prompt += " with glowing accents"
        edit_instr += " and add glowing accents"
    obj["group_name"] = f"{cname.title()} {name}"[:48]
    return prompt, edit_instr, obj


def make_chat_sample(user_content: str, assistant_obj: dict) -> dict:
    return {
        "messages": [
            {"role": "system", "content": SYSTEM_PROMPT},
            {"role": "user", "content": user_content},
            {"role": "assistant", "content": json.dumps(assistant_obj, separators=(",", ":"))},
        ]
    }


def _load_jsonl(path: str) -> list:
    items = []
    with open(path, "r", encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            rec = json.loads(line)
            if "output" in rec and isinstance(rec["output"], dict):
                items.append(rec)
    return items


def main() -> None:
    parser = argparse.ArgumentParser(description="Augment exported BlendRay schematics JSONL for LoRA training")
    parser.add_argument("--in", dest="inp", required=True, help="Base JSONL exported via BlendRay --export-schematics-dataset")
    parser.add_argument("--user-in", default="", help="Optional user_schematics.jsonl exported from UI")
    parser.add_argument("--train-out", default="", help="Training JSONL output path")
    parser.add_argument("--out", default="", help="Alias for --train-out")
    parser.add_argument("--val-out", default="", help="Optional validation JSONL output path")
    parser.add_argument("--per-item", type=int, default=10, help="Augmented generation samples per base schematic")
    parser.add_argument("--refine-per-item", type=int, default=2, help="Refinement edit samples per base schematic")
    parser.add_argument("--format", default="dsl", choices=["dsl", "raw"], help="Training target format (dsl or raw)")
    parser.add_argument("--val-ratio", type=float, default=0.05, help="Fraction of base schematics held out for --val-out")
    parser.add_argument("--seed", type=int, default=42)
    args = parser.parse_args()

    train_out = args.train_out or args.out
    if not train_out:
        parser.error("Either --train-out or --out must be provided.")

    use_dsl = (args.format == "dsl")
    rng = random.Random(args.seed)
    base_records = _load_jsonl(args.inp)
    if args.user_in and os.path.isfile(args.user_in):
        base_records.extend(_load_jsonl(args.user_in))

    indices = list(range(len(base_records)))
    rng.shuffle(indices)
    if args.val_out and len(indices) >= 2:
        val_count = max(1, min(len(indices) - 1, round(len(indices) * max(0.01, min(0.5, args.val_ratio)))))
        val_set = set(indices[:val_count])
    else:
        val_set = set()

    def _to_target(obj: dict) -> dict:
        if not use_dsl:
            return obj
        dsl = shapes_to_dsl(obj)
        solve_layout(dsl)
        return dsl

    train_records = []
    val_records = []
    for idx, rec in enumerate(base_records):
        bucket = val_records if idx in val_set else train_records
        base_out = rec["output"]
        base_target = _to_target(base_out)
        base_prompt = rec.get("prompt") or f"Create a {base_out.get('group_name', 'Object')}"
        bucket.append(make_chat_sample(base_prompt, base_target))

        base_json_compact = json.dumps(base_target, separators=(",", ":"))
        for _ in range(max(0, args.per_item)):
            p_txt, _, mut_obj = mutate_entry(base_out, rng)
            bucket.append(make_chat_sample(p_txt, _to_target(mut_obj)))

        for _ in range(max(0, args.refine_per_item)):
            _, edit_txt, mut_obj = mutate_entry(base_out, rng)
            tag = "EXISTING GROUP DSL:" if use_dsl else "EXISTING GROUP JSON:"
            refine_user = f"{tag}\n{base_json_compact}\n\nUSER REQUEST:\n{edit_txt}"
            bucket.append(make_chat_sample(refine_user, _to_target(mut_obj)))

    os.makedirs(os.path.dirname(os.path.abspath(train_out)), exist_ok=True)
    with open(train_out, "w", encoding="utf-8") as f:
        for r in train_records:
            f.write(json.dumps(r, separators=(",", ":")) + "\n")

    if args.val_out:
        os.makedirs(os.path.dirname(os.path.abspath(args.val_out)), exist_ok=True)
        with open(args.val_out, "w", encoding="utf-8") as f:
            for r in val_records:
                f.write(json.dumps(r, separators=(",", ":")) + "\n")
        print(
            f"Wrote {len(train_records)} train + {len(val_records)} val chat pairs "
            f"from {len(base_records)} base schematics -> {train_out} / {args.val_out}"
        )
    else:
        print(f"Wrote {len(train_records)} training pairs from {len(base_records)} base schematics -> {train_out}")


if __name__ == "__main__":
    main()
