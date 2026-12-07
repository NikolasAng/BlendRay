#!/usr/bin/env python3
"""Generate augmented (prompt -> BlendRay SDF JSON) training pairs for LoRA fine-tuning."""

import argparse
import copy
import json
import os
import random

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
]

MATERIALS = [
    ("brushed metal", {"metallic": 0.9, "roughness": 0.26, "procMat": "metal", "edgeWear": 0.25}),
    ("wooden", {"metallic": 0.0, "roughness": 0.56, "procMat": "wood", "edgeWear": 0.08}),
    ("translucent glass", {"metallic": 0.0, "roughness": 0.08, "transmission": 0.85, "ior": 1.52, "clearcoat": 0.7}),
    ("weathered stone", {"metallic": 0.0, "roughness": 0.84, "procMat": "stone", "edgeWear": 0.32}),
    ("glossy painted", {"metallic": 0.0, "roughness": 0.20, "procMat": "painted", "clearcoat": 0.85}),
]

PHRASINGS = [
    "Create a {adj} {name} in {color} {mat}",
    "{adj} {color} {mat} {name}",
    "A BlendRay 3D {name}, {color}, {mat} finish",
    "Design a stylized {name} made of {color} {mat}",
]


def mutate_entry(base_obj: dict, rng: random.Random) -> tuple[str, dict]:
    obj = copy.deepcopy(base_obj)
    name = obj.get("group_name", "Object")
    cname, crgb = rng.choice(COLORS)
    mname, mprops = rng.choice(MATERIALS)
    scale_x, scale_y, scale_z = 1.0, 1.0, 1.0
    adj = rng.choice(["compact", "tall", "stylized", "detailed", "wide", "ornate"])
    if adj == "tall":
        scale_y = 1.25
    elif adj == "wide":
        scale_x, scale_z = 1.22, 1.22
    elif adj == "compact":
        scale_x = scale_y = scale_z = 0.82

    glow = rng.random() < 0.30
    shapes = obj.get("shapes", [])
    for idx, s in enumerate(shapes):
        pos = s.get("pos", [0.0, 0.0, 0.0])
        sz = s.get("size", [0.3, 0.3, 0.3])
        s["pos"] = [round(pos[0] * scale_x, 4), round(pos[1] * scale_y, 4), round(pos[2] * scale_z, 4)]
        s["size"] = [
            round(max(0.02, min(4.0, sz[0] * scale_x)), 4),
            round(max(0.02, min(4.0, sz[1] * scale_y)), 4),
            round(max(0.02, min(4.0, sz[2] * scale_z)), 4),
        ]
        if idx % 2 == 0 or len(shapes) <= 2:
            s["col"] = crgb
            for k, v in mprops.items():
                s[k] = v
        if glow and idx == len(shapes) - 1:
            s["emission"] = 2.8
            s["emissiveCol"] = crgb

    prompt = rng.choice(PHRASINGS).format(adj=adj, name=name.lower(), color=cname, mat=mname)
    if glow:
        prompt += " with glowing accents"
    obj["group_name"] = f"{cname.title()} {name}"[:48]
    return prompt, obj


def main() -> None:
    parser = argparse.ArgumentParser(description="Augment exported BlendRay schematics JSONL for LoRA training")
    parser.add_argument("--in", dest="inp", required=True, help="Base JSONL exported via BlendRay --export-schematics-dataset")
    parser.add_argument("--out", required=True, help="Augmented output JSONL path")
    parser.add_argument("--per-item", type=int, default=14, help="Augmented samples per base schematic")
    parser.add_argument("--seed", type=int, default=42)
    args = parser.parse_args()

    rng = random.Random(args.seed)
    base_records = []
    with open(args.inp, "r", encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            rec = json.loads(line)
            base_records.append(rec)

    out_records = []
    for rec in base_records:
        out_records.append({
            "messages": [
                {"role": "user", "content": rec["prompt"]},
                {"role": "assistant", "content": json.dumps(rec["output"], separators=(",", ":"))},
            ]
        })
        for _ in range(max(1, args.per_item)):
            p_txt, mut_obj = mutate_entry(rec["output"], rng)
            out_records.append({
                "messages": [
                    {"role": "user", "content": p_txt},
                    {"role": "assistant", "content": json.dumps(mut_obj, separators=(",", ":"))},
                ]
            })

    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "w", encoding="utf-8") as f:
        for r in out_records:
            f.write(json.dumps(r) + "\n")
    print(f"Wrote {len(out_records)} training pairs from {len(base_records)} base schematics -> {args.out}")


if __name__ == "__main__":
    main()
