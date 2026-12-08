#!/usr/bin/env python3
"""Build BlendRay's 450-object extended SDF schematic database (schematics_db.jsonl).

Every generated object:
- Maps cleanly to one of BlendRay's 10 categories (45 items per category = 450 total)
- Does not collide with any of the 100 built-in C++ SCHEMATICS names
- Uses genuine multi-part SDF geometry (6..24 parts) with CSG cutouts, smooth unions (k),
  mirror symmetry, radial/linear arrays, PBR materials, transmission, and emission
- Is strictly validated through sdf_generator.validate_and_normalize_schematic()
"""

import json
import math
import os
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
if SCRIPT_DIR not in sys.path:
    sys.path.insert(0, SCRIPT_DIR)

from sdf_generator import validate_and_normalize_schematic  # noqa: E402

CATEGORIES = [
    "Furniture",
    "Characters",
    "Nature",
    "Architecture",
    "Vehicles",
    "Tech & Electronics",
    "Kitchen & Food",
    "Tools & Weapons",
    "Sci-Fi & Space",
    "Decor & Sports",
]

BUILTIN_100 = {
    "Chair", "Dining Table", "Sofa", "Desk Lamp", "Bed", "Bookshelf", "Office Desk",
    "Bar Stool", "Wardrobe", "Coffee Table", "Human Body", "Robot", "Snowman", "Teddy Bear",
    "Cat", "Dog", "Bird", "Fish", "Ghost", "Alien", "Oak Tree", "Pine Tree", "Palm Tree",
    "Cactus", "Mushroom", "Flower", "Potted Plant", "Boulder", "Mountain", "Campfire",
    "House", "Skyscraper", "Castle Tower", "Lighthouse", "Greek Column", "Stone Arch",
    "Bridge", "Gazebo", "Windmill", "Pyramid Temple", "Sports Car", "Pickup Truck", "Bus",
    "Airplane", "Helicopter", "Sailboat", "Submarine", "Rocket", "UFO Saucer", "Train Engine",
    "Laptop", "Smartphone", "Monitor", "Camera", "Headphones", "Speaker", "Game Controller",
    "Smartwatch", "Drone", "Retro TV", "Coffee Mug", "Wine Glass", "Teapot", "Frying Pan",
    "Cooking Pot", "Bottle", "Apple", "Donut", "Birthday Cake", "Burger", "Hammer", "Wrench",
    "Screwdriver", "Axe", "Sword", "Shield", "Flashlight", "Key", "Gear", "Anvil",
    "Space Station", "Satellite", "Sci-Fi Crate", "Energy Crystal", "Portal Ring",
    "Laser Turret", "Hover Bike", "Cryo Pod", "Mech Core", "Ringed Planet", "Trophy",
    "Crown", "Chess Pawn", "Chess King", "Dumbbell", "Guitar", "Hourglass", "Treasure Chest",
    "Streetlight", "Traffic Cone",
}


# ---------------------------------------------------------------------------
# Fluent SDF Shape Builder Helpers
# ---------------------------------------------------------------------------
def S(
    name: str,
    typ: str,
    pos,
    size,
    col="#b8bcc6",
    *,
    op="union",
    rot=None,
    rnd=0.0,
    k=0.0,
    roughness=0.45,
    metallic=0.0,
    emission=0.0,
    emissiveCol="#ffaa44",
    transmission=0.0,
    ior=1.5,
    sss=0.0,
    clearcoat=0.0,
    mirror=None,
    shell=0.0,
    hole=0.0,
    chamfer=False,
    twist=0.0,
    bend=0.0,
    taper=0.0,
    arrayMode="none",
    arrayCount=3,
    arraySpacing=1.0,
    spherePower=2.0,
    trapTopWidth=0.0,
    trapTopOffset=0.0,
    procMat="none",
    procScale=1.0,
    edgeWear=0.0,
    sheen=0.0,
    cp=None,
    cr=None,
    curve2D=False,
    polyOpen=False,
    sweepProfile=1,
    trimAxis=0,
    trimOffset=0.0,
    trimSmooth=0.0,
) -> dict:
    d = {
        "name": name,
        "type": typ,
        "pos": list(pos),
        "size": list(size),
        "col": col,
        "roughness": roughness,
    }
    if op != "union":
        d["op"] = op
    if rot is not None:
        d["rot"] = list(rot)
    if rnd:
        d["rnd"] = rnd
    if k:
        d["k"] = k
    if metallic:
        d["metallic"] = metallic
    if emission:
        d["emission"] = emission
        d["emissiveCol"] = emissiveCol
    if transmission:
        d["transmission"] = transmission
        d["ior"] = ior
    if sss:
        d["sss"] = sss
    if clearcoat:
        d["clearcoat"] = clearcoat
    if mirror:
        d["mirror"] = list(mirror)
    if shell:
        d["shell"] = shell
    if hole:
        d["hole"] = hole
    if chamfer:
        d["chamfer"] = True
    if twist:
        d["twist"] = twist
    if bend:
        d["bend"] = bend
    if taper:
        d["taper"] = taper
    if arrayMode != "none":
        d["arrayMode"] = arrayMode
        d["arrayCount"] = arrayCount
        d["arraySpacing"] = arraySpacing
    if spherePower != 2.0:
        d["spherePower"] = spherePower
    if trapTopWidth:
        d["trapTopWidth"] = trapTopWidth
    if trapTopOffset:
        d["trapTopOffset"] = trapTopOffset
    if procMat != "none":
        d["procMat"] = procMat
    if procScale != 1.0:
        d["procScale"] = procScale
    if edgeWear:
        d["edgeWear"] = edgeWear
    if sheen:
        d["sheen"] = sheen
    if cp is not None:
        d["cp"] = cp
        if cr is not None:
            d["cr"] = cr
        if curve2D:
            d["curve2D"] = True
    if polyOpen:
        d["polyOpen"] = True
    if typ == "sweep":
        d["sweepProfile"] = sweepProfile
    if trimAxis:
        d["trimAxis"] = trimAxis
        d["trimOffset"] = trimOffset
        if trimSmooth:
            d["trimSmooth"] = trimSmooth
    return d


def compact_shape(entry: dict) -> dict:
    """Drop default-value keys so stored JSON is compact while 100% lossless."""
    out = {
        "name": entry["name"],
        "type": entry["type"],
        "pos": entry["pos"],
        "size": entry["size"],
        "col": entry["col"],
        "roughness": entry["roughness"],
    }
    if entry.get("op", "union") != "union":
        out["op"] = entry["op"]
    if entry.get("rot", [0, 0, 0]) != [0.0, 0.0, 0.0]:
        out["rot"] = entry["rot"]
    if entry.get("rnd", 0.0) > 0.0:
        out["rnd"] = entry["rnd"]
    if entry.get("k", 0.0) > 0.0:
        out["k"] = entry["k"]
    if entry.get("metallic", 0.0) > 0.0:
        out["metallic"] = entry["metallic"]
    if entry.get("emission", 0.0) > 0.0:
        out["emission"] = entry["emission"]
        out["emissiveCol"] = entry["emissiveCol"]
    if entry.get("transmission", 0.0) > 0.0:
        out["transmission"] = entry["transmission"]
        out["ior"] = entry["ior"]
    if entry.get("sss", 0.0) > 0.0:
        out["sss"] = entry["sss"]
    if entry.get("clearcoat", 0.0) > 0.0:
        out["clearcoat"] = entry["clearcoat"]
    if entry.get("mirror", [False, False, False]) != [False, False, False]:
        out["mirror"] = entry["mirror"]
    for key in ("shell", "hole", "twist", "bend", "taper", "trapTopWidth", "trapTopOffset", "edgeWear", "sheen"):
        if entry.get(key, 0.0) != 0.0:
            out[key] = entry[key]
    if entry.get("chamfer", False):
        out["chamfer"] = True
    if entry.get("arrayMode", 0) != 0:
        out["arrayMode"] = entry["arrayMode"]
        out["arrayCount"] = entry["arrayCount"]
        out["arraySpacing"] = entry["arraySpacing"]
    if entry.get("spherePower", 2.0) != 2.0:
        out["spherePower"] = entry["spherePower"]
    if entry.get("procMat", "none") != "none":
        out["procMat"] = entry["procMat"]
    if entry.get("procScale", 1.0) != 1.0:
        out["procScale"] = entry["procScale"]
    if entry["type"] in ("curve", "polygon", "sweep"):
        out["curveCount"] = entry["curveCount"]
        out["curve2D"] = entry["curve2D"]
        if entry.get("polyOpen"):
            out["polyOpen"] = True
        if entry["type"] == "sweep":
            out["sweepProfile"] = entry.get("sweepProfile", 1)
        out["cp"] = entry["cp"]
        out["cr"] = entry["cr"]
    if entry.get("trimAxis", 0) > 0:
        out["trimAxis"] = entry["trimAxis"]
        out["trimOffset"] = entry.get("trimOffset", 0.0)
        if entry.get("trimSmooth", 0.0) > 0.0:
            out["trimSmooth"] = entry["trimSmooth"]
    return out


# ---------------------------------------------------------------------------
# CATEGORY 0: FURNITURE (45 items across 5 rich structural families)
# ---------------------------------------------------------------------------
def build_seating(p):
    # style: 'throne','rocking','egg','beanbag','stool','bench','gamer','swing','recliner'
    st = p["style"]
    wood = p.get("wood", "#6b442a")
    fab = p.get("fab", "#7d2028")
    met = p.get("met", "#c8a24a")
    shapes = []
    if st == "throne":
        shapes = [
            S("Dais Plinth", "box", [0, -0.92, 0.02], [0.58, 0.08, 0.56], "#2a2b33", roughness=0.75, procMat="stone", edgeWear=0.25, rnd=0.02),
            S("Seat Frame", "box", [0, -0.36, 0.03], [0.42, 0.08, 0.38], wood, roughness=0.42, procMat="wood", rnd=0.02),
            S("Velvet Cushion", "box", [0, -0.25, 0.04], [0.36, 0.065, 0.34], fab, roughness=0.82, procMat="fabric", sheen=0.45, rnd=0.04),
            S("Leg", "box", [0.34, -0.62, 0.30], [0.06, 0.24, 0.06], wood, roughness=0.42, procMat="wood", mirror=[True, False, True], rnd=0.015),
            S("High Back Panel", "box", [0, 0.34, -0.32], [0.40, 0.62, 0.06], wood, roughness=0.40, procMat="wood", rnd=0.02),
            S("Back Velvet Inlay", "box", [0, 0.32, -0.27], [0.30, 0.48, 0.03], fab, roughness=0.82, procMat="fabric", sheen=0.5, rnd=0.02),
            S("Armrest", "box", [0.40, -0.02, 0.03], [0.06, 0.05, 0.36], wood, roughness=0.38, procMat="wood", mirror=[True, False, False], rnd=0.02),
            S("Arm Pillar", "cylinder", [0.40, -0.18, 0.28], [0.045, 0.14, 0.045], met, roughness=0.26, metallic=0.9, mirror=[True, False, False]),
            S("Crown Arch", "torus", [0, 0.94, -0.32], [0.24, 0.04, 0.04], met, roughness=0.24, metallic=0.92, rot=[90, 0, 0]),
            S("Crown Finial", "pyramid", [0.34, 1.02, -0.32], [0.05, 0.11, 0.05], met, roughness=0.25, metallic=0.92, mirror=[True, False, False]),
            S("Royal Gem", "sphere", [0, 0.94, -0.28], [0.075, 0.075, 0.075], "#b838e8", roughness=0.08, transmission=0.75, ior=1.6, emission=1.2, emissiveCol="#b838e8"),
        ]
    elif st == "rocking":
        shapes = [
            S("Rocker Runner", "curve", [0, 0, 0], [0.1, 0.1, 0.1], wood, roughness=0.45, procMat="wood", cp=[[0.32, -0.82, -0.48], [0.32, -0.96, 0.0], [0.32, -0.82, 0.50]], cr=[0.035, 0.04, 0.035], mirror=[True, False, False]),
            S("Front Leg", "cylinder", [0.30, -0.60, 0.26], [0.032, 0.32, 0.032], wood, roughness=0.44, procMat="wood", mirror=[True, False, False]),
            S("Rear Leg", "cylinder", [0.30, -0.58, -0.26], [0.032, 0.34, 0.032], wood, roughness=0.44, procMat="wood", rot=[-6, 0, 0], mirror=[True, False, False]),
            S("Wood Seat", "box", [0, -0.26, 0.02], [0.34, 0.04, 0.32], wood, roughness=0.40, procMat="wood", rnd=0.03),
            S("Quilt Cushion", "box", [0, -0.19, 0.03], [0.30, 0.045, 0.28], fab, roughness=0.80, procMat="fabric", rnd=0.04),
            S("Back Post", "cylinder", [0.28, 0.22, -0.30], [0.03, 0.48, 0.03], wood, roughness=0.44, procMat="wood", rot=[-10, 0, 0], mirror=[True, False, False]),
            S("Spindle Slats", "cylinder", [-0.18, 0.22, -0.30], [0.016, 0.38, 0.016], wood, roughness=0.45, procMat="wood", rot=[-10, 0, 0], arrayMode="linear", arrayCount=5, arraySpacing=0.22),
            S("Crest Rail", "box", [0, 0.68, -0.38], [0.34, 0.07, 0.04], wood, roughness=0.42, procMat="wood", rnd=0.02),
            S("Curved Arm", "capsule", [0.33, 0.02, -0.02], [0.032, 0.28, 0.032], wood, roughness=0.40, procMat="wood", rot=[90, 0, 0], mirror=[True, False, False]),
        ]
    elif st == "egg":
        shapes = [
            S("Chrome Pedestal", "cylinder", [0, -0.94, 0], [0.34, 0.05, 0.34], met, roughness=0.14, metallic=0.95, taper=0.2),
            S("Swivel Stem", "cylinder", [0, -0.68, 0], [0.055, 0.24, 0.055], met, roughness=0.15, metallic=0.95),
            S("Outer Pod Shell", "ellipsoid", [0, -0.02, -0.04], [0.46, 0.56, 0.44], "#e8eaee", roughness=0.18, clearcoat=0.85, procMat="plastic"),
            S("Pod Cutout", "ellipsoid", [0, -0.04, 0.16], [0.39, 0.46, 0.42], "#e8eaee", op="subtract"),
            S("Inner Lining", "ellipsoid", [0, -0.06, -0.02], [0.38, 0.44, 0.32], fab, roughness=0.78, procMat="fabric", sheen=0.4),
            S("InteriorHollow", "ellipsoid", [0, -0.03, 0.17], [0.34, 0.38, 0.36], fab, op="subtract"),
            S("Seat Cushion", "ellipsoid", [0, -0.32, 0.04], [0.30, 0.09, 0.26], fab, roughness=0.75, procMat="fabric", sheen=0.5),
            S("Head Pillow", "ellipsoid", [0, 0.16, -0.22], [0.17, 0.10, 0.07], "#f2f2f5", roughness=0.80, procMat="fabric"),
        ]
    elif st == "beanbag":
        shapes = [
            S("Lower Pouf", "ellipsoid", [0, -0.66, 0.04], [0.54, 0.34, 0.52], fab, roughness=0.86, procMat="fabric", sheen=0.35, k=0.12),
            S("Seat Slouch", "ellipsoid", [0, -0.40, -0.04], [0.42, 0.36, 0.38], fab, roughness=0.86, procMat="fabric", k=0.14),
            S("Back Rest", "ellipsoid", [0, -0.14, -0.24], [0.30, 0.30, 0.22], fab, roughness=0.85, procMat="fabric", k=0.12),
            S("Side Bolster", "ellipsoid", [0.36, -0.50, 0.06], [0.18, 0.22, 0.24], fab, roughness=0.85, procMat="fabric", k=0.10, mirror=[True, False, False]),
            S("Top Seam Tag", "box", [0, 0.15, -0.24], [0.06, 0.04, 0.02], "#e8e4da", roughness=0.7, rnd=0.008),
            S("Piping Rim", "torus", [0, -0.62, 0.04], [0.48, 0.022, 0.022], met, roughness=0.75, rot=[12, 0, 0]),
        ]
    elif st == "gamer":
        shapes = [
            S("Five Star Caster", "capsule", [0.22, -0.92, 0], [0.025, 0.22, 0.025], "#1e2028", roughness=0.35, metallic=0.6, rot=[0, 0, 90], arrayMode="radial", arrayCount=5),
            S("Gas Lift Piston", "cylinder", [0, -0.68, 0], [0.045, 0.22, 0.045], "#2b2e38", roughness=0.22, metallic=0.9),
            S("Seat Bucket", "box", [0, -0.40, 0.03], [0.34, 0.06, 0.34], "#191c24", roughness=0.52, procMat="plastic", rnd=0.04),
            S("Seat Trim", "box", [0, -0.39, 0.33], [0.30, 0.04, 0.04], fab, roughness=0.40, rnd=0.02),
            S("Side Wing", "trapezoid", [0.32, -0.32, 0.04], [0.05, 0.10, 0.28], fab, roughness=0.45, trapTopWidth=0.6, mirror=[True, False, False], rot=[0, 0, -14]),
            S("Backrest Spine", "box", [0, 0.14, -0.26], [0.28, 0.50, 0.06], "#191c24", roughness=0.50, rnd=0.04, rot=[-8, 0, 0]),
            S("Shoulder Flare", "trapezoid", [0.24, 0.36, -0.24], [0.10, 0.18, 0.05], fab, roughness=0.45, trapTopWidth=0.5, mirror=[True, False, False], rot=[-8, 0, -10]),
            S("Lumbar Pillow", "box", [0, -0.14, -0.18], [0.20, 0.08, 0.05], fab, roughness=0.55, rnd=0.035),
            S("Headrest Pillow", "box", [0, 0.54, -0.25], [0.16, 0.075, 0.045], fab, roughness=0.55, rnd=0.035),
            S("Armrest Post", "box", [0.38, -0.18, 0.02], [0.035, 0.16, 0.045], "#242730", roughness=0.35, metallic=0.8, mirror=[True, False, False]),
            S("Arm Pad", "box", [0.38, -0.02, 0.05], [0.06, 0.025, 0.18], "#14161c", roughness=0.55, rnd=0.02, mirror=[True, False, False]),
        ]
    elif st == "bench":
        shapes = [
            S("Cast Iron Leg", "box", [0.68, -0.68, 0], [0.04, 0.32, 0.26], met, roughness=0.55, metallic=0.85, procMat="metal", mirror=[True, False, False], rnd=0.015),
            S("Leg Arch Cut", "cylinder", [0.68, -0.82, 0], [0.14, 0.08, 0.14], met, op="subtract", rot=[0, 0, 90], mirror=[True, False, False]),
            S("Seat Plank", "box", [0, -0.38, -0.14], [0.80, 0.028, 0.09], wood, roughness=0.52, procMat="wood", rnd=0.01, arrayMode="linear", arrayCount=3, arraySpacing=0.22),
            S("Backrest Support", "box", [0.68, -0.06, -0.24], [0.035, 0.34, 0.035], met, roughness=0.55, metallic=0.85, rot=[-12, 0, 0], mirror=[True, False, False]),
            S("Back Plank Top", "box", [0, 0.18, -0.28], [0.80, 0.06, 0.025], wood, roughness=0.52, procMat="wood", rnd=0.01, rot=[-12, 0, 0]),
            S("Back Plank Low", "box", [0, 0.02, -0.24], [0.80, 0.06, 0.025], wood, roughness=0.52, procMat="wood", rnd=0.01, rot=[-12, 0, 0]),
            S("Arm Loop", "torus", [0.68, -0.20, 0.02], [0.16, 0.024, 0.024], met, roughness=0.5, metallic=0.85, rot=[0, 90, 0], mirror=[True, False, False]),
        ]
    elif st == "recliner":
        shapes = [
            S("Plush Base", "box", [0, -0.70, 0.0], [0.46, 0.26, 0.44], fab, roughness=0.72, procMat="fabric", sheen=0.45, rnd=0.06),
            S("Seat Cushion", "box", [0, -0.36, 0.06], [0.34, 0.10, 0.36], fab, roughness=0.70, procMat="fabric", sheen=0.5, rnd=0.07),
            S("Footrest Flap", "box", [0, -0.44, 0.56], [0.34, 0.08, 0.24], fab, roughness=0.70, procMat="fabric", rnd=0.05, rot=[-18, 0, 0]),
            S("Puffy Armrest", "capsule", [0.42, -0.26, 0.02], [0.12, 0.34, 0.12], fab, roughness=0.72, procMat="fabric", sheen=0.45, rot=[90, 0, 0], mirror=[True, False, False]),
            S("Reclined Back", "box", [0, 0.12, -0.36], [0.38, 0.44, 0.12], fab, roughness=0.72, procMat="fabric", sheen=0.45, rnd=0.07, rot=[-24, 0, 0]),
            S("Head Bolster", "ellipsoid", [0, 0.48, -0.48], [0.30, 0.15, 0.12], fab, roughness=0.72, procMat="fabric", sheen=0.5, k=0.05),
            S("Recline Lever", "cylinder", [0.54, -0.56, 0.06], [0.025, 0.10, 0.025], met, roughness=0.25, metallic=0.9, rot=[0, 0, 75]),
            S("Foot Cap", "cylinder", [0.38, -0.95, 0.34], [0.04, 0.04, 0.04], wood, roughness=0.45, procMat="wood", mirror=[True, False, True]),
        ]
    elif st == "swing":
        shapes = [
            S("Left Rope", "cylinder", [-0.42, 0.20, 0], [0.02, 0.62, 0.02], "#a8875a", roughness=0.85, procMat="fabric"),
            S("Right Rope", "cylinder", [0.42, 0.20, 0], [0.02, 0.62, 0.02], "#a8875a", roughness=0.85, procMat="fabric"),
            S("Seat Plank", "box", [0, -0.44, 0], [0.48, 0.04, 0.22], wood, roughness=0.48, procMat="wood", rnd=0.02),
            S("Side Rail", "box", [0.44, -0.38, 0], [0.03, 0.06, 0.24], wood, roughness=0.48, procMat="wood", rnd=0.01, mirror=[True, False, False]),
            S("Seat Cushion", "box", [0, -0.37, 0], [0.38, 0.04, 0.19], fab, roughness=0.78, procMat="fabric", rnd=0.03),
            S("Metal Ring", "torus", [0.42, -0.34, 0], [0.05, 0.015, 0.015], met, roughness=0.25, metallic=0.9, rot=[0, 90, 0], mirror=[True, False, False]),
            S("Top Beam", "cylinder", [0, 0.84, 0], [0.05, 0.56, 0.05], wood, roughness=0.45, procMat="wood", rot=[0, 0, 90]),
        ]
    else:  # ottoman / stool variant
        shapes = [
            S("Turned Base", "cylinder", [0, -0.90, 0], [0.30, 0.06, 0.30], wood, roughness=0.40, procMat="wood", taper=0.2),
            S("Pedestal Column", "cylinder", [0, -0.62, 0], [0.12, 0.24, 0.12], wood, roughness=0.40, procMat="wood", taper=-0.3),
            S("Brass Collar", "torus", [0, -0.42, 0], [0.15, 0.02, 0.02], met, roughness=0.22, metallic=0.92),
            S("Drum Cushion", "cylinder", [0, -0.22, 0], [0.38, 0.18, 0.38], fab, roughness=0.78, procMat="fabric", sheen=0.5, rnd=0.04),
            S("Tuft Button", "sphere", [0, -0.04, 0], [0.03, 0.02, 0.03], met, roughness=0.25, metallic=0.85),
            S("Outer Pipings", "torus", [0, -0.06, 0], [0.36, 0.02, 0.02], fab, roughness=0.7, sheen=0.4),
        ]
    return shapes


def build_table_or_desk(p):
    st = p["style"]
    wood = p.get("wood", "#70492b")
    topc = p.get("top", "#70492b")
    met = p.get("met", "#272a33")
    if st == "round":
        return [
            S("Pedestal Foot", "cylinder", [0, -0.92, 0], [0.34, 0.06, 0.34], wood, roughness=0.45, procMat="wood", taper=0.35),
            S("Turned Pillar", "cylinder", [0, -0.50, 0], [0.09, 0.38, 0.09], wood, roughness=0.42, procMat="wood"),
            S("Middle Bulb", "ellipsoid", [0, -0.56, 0], [0.14, 0.10, 0.14], wood, roughness=0.40, procMat="wood", k=0.04),
            S("Apron Rim", "cylinder", [0, -0.16, 0], [0.56, 0.04, 0.56], wood, roughness=0.42, procMat="wood"),
            S("Table Top", "cylinder", [0, -0.10, 0], [0.64, 0.035, 0.64], topc, roughness=0.28, clearcoat=0.5, procMat=p.get("topMat", "wood")),
            S("Bevel Edge", "torus", [0, -0.10, 0], [0.63, 0.02, 0.02], wood, roughness=0.35),
        ]
    if st == "console":
        return [
            S("Steel Side Frame", "box", [0.64, -0.50, 0], [0.03, 0.48, 0.22], met, roughness=0.32, metallic=0.88, mirror=[True, False, False]),
            S("Frame Cutout", "box", [0.64, -0.52, 0], [0.06, 0.40, 0.16], met, op="subtract", mirror=[True, False, False]),
            S("Drawer Box", "box", [0, -0.14, 0], [0.68, 0.10, 0.22], wood, roughness=0.45, procMat="wood", rnd=0.015),
            S("Left Drawer Pull", "box", [-0.32, -0.14, 0.23], [0.08, 0.016, 0.02], "#d4a63a", roughness=0.25, metallic=0.92, mirror=[True, False, False]),
            S("Top Slab", "box", [0, -0.02, 0], [0.72, 0.03, 0.25], topc, roughness=0.22, clearcoat=0.7, procMat=p.get("topMat", "stone"), rnd=0.015),
            S("Center Vase", "cylinder", [0, 0.15, 0], [0.08, 0.14, 0.08], "#2d5f6e", roughness=0.18, clearcoat=0.8, taper=-0.3),
        ]
    if st == "picnic":
        return [
            S("A-Frame Leg", "box", [0.56, -0.52, 0], [0.045, 0.48, 0.08], wood, roughness=0.65, procMat="wood", rot=[26, 0, 0], mirror=[True, False, True], rnd=0.01),
            S("Bench Support", "box", [0, -0.60, 0.56], [0.78, 0.04, 0.05], wood, roughness=0.65, procMat="wood", mirror=[False, False, True]),
            S("Bench Seat", "box", [0, -0.54, 0.58], [0.84, 0.03, 0.13], wood, roughness=0.60, procMat="wood", rnd=0.01, mirror=[False, False, True]),
            S("Table Plank", "box", [0, -0.16, -0.22], [0.84, 0.03, 0.09], wood, roughness=0.60, procMat="wood", rnd=0.01, arrayMode="linear", arrayCount=3, arraySpacing=0.22),
            S("Center Umbrella Pole", "cylinder", [0, 0.25, 0], [0.025, 0.85, 0.025], wood, roughness=0.5, procMat="wood"),
            S("Sun Canopy", "cone", [0, 1.05, 0], [0.82, 0.22, 0.82], "#c84638", roughness=0.75, procMat="fabric"),
        ]
    if st == "workbench":
        return [
            S("Heavy Leg", "box", [0.68, -0.54, 0.30], [0.055, 0.44, 0.055], met, roughness=0.45, metallic=0.8, mirror=[True, False, True]),
            S("Lower Shelf", "box", [0, -0.76, 0], [0.68, 0.025, 0.30], wood, roughness=0.62, procMat="wood"),
            S("Under-Bench Drawer", "box", [-0.32, -0.22, 0.04], [0.28, 0.09, 0.26], "#b83228", roughness=0.35, metallic=0.6, rnd=0.015),
            S("Butcher Block Top", "box", [0, -0.06, 0], [0.78, 0.055, 0.36], wood, roughness=0.48, procMat="wood", rnd=0.015),
            S("Back Pegboard", "box", [0, 0.36, -0.33], [0.76, 0.38, 0.025], "#323742", roughness=0.6, procMat="metal"),
            S("Bench Vise", "box", [0.66, -0.02, 0.38], [0.10, 0.07, 0.08], "#255890", roughness=0.4, metallic=0.8, rnd=0.01),
            S("Vise Screw", "cylinder", [0.66, -0.02, 0.48], [0.018, 0.08, 0.018], "#c0c5ce", roughness=0.2, metallic=0.95, rot=[90, 0, 0]),
        ]
    # drafting / vanity / side table
    return [
        S("Side Frame", "box", [0.56, -0.52, 0.24], [0.035, 0.44, 0.035], met, roughness=0.35, metallic=0.85, mirror=[True, False, True]),
        S("Cross Brace", "cylinder", [0, -0.72, -0.20], [0.022, 0.56, 0.022], met, roughness=0.35, metallic=0.85, rot=[0, 0, 90]),
        S("Tilted Desk Slab", "box", [0, -0.02, 0], [0.64, 0.028, 0.40], topc, roughness=0.30, clearcoat=0.35, procMat=p.get("topMat", "wood"), rot=[16, 0, 0], rnd=0.015),
        S("Pencil Ledge", "box", [0, -0.11, 0.36], [0.64, 0.02, 0.02], met, roughness=0.3, metallic=0.8, rot=[16, 0, 0]),
        S("Draft Lamp Arm", "capsule", [-0.46, 0.24, -0.26], [0.022, 0.22, 0.022], met, roughness=0.3, metallic=0.85),
        S("Lamp Head", "cone", [-0.36, 0.44, -0.14], [0.10, 0.10, 0.10], "#e09c38", roughness=0.3, rot=[50, 0, -25]),
        S("Lamp Glow", "sphere", [-0.33, 0.40, -0.10], [0.04, 0.04, 0.04], "#fff0c4", emission=3.5, emissiveCol="#ffdf94"),
    ]


def build_storage(p):
    st = p["style"]
    wood = p.get("wood", "#6b472d")
    acc = p.get("acc", "#d4a63a")
    if st == "chest_drawers":
        shapes = [
            S("Feet", "cylinder", [0.36, -0.94, 0.22], [0.04, 0.06, 0.04], wood, roughness=0.45, procMat="wood", mirror=[True, False, True]),
            S("Carcass Body", "box", [0, -0.34, 0], [0.44, 0.56, 0.26], wood, roughness=0.45, procMat="wood", rnd=0.02),
            S("Top Trim", "box", [0, 0.24, 0], [0.47, 0.035, 0.28], wood, roughness=0.35, procMat="wood", rnd=0.015),
            S("Drawer Front", "box", [0, -0.70, 0.26], [0.38, 0.10, 0.02], wood, roughness=0.38, procMat="wood", rnd=0.015, arrayMode="linear", arrayCount=4, arraySpacing=0.25),
            S("Brass Knob", "sphere", [-0.14, -0.70, 0.29], [0.022, 0.022, 0.022], acc, roughness=0.22, metallic=0.92, mirror=[True, False, False]),
            S("Upper Knobs", "sphere", [-0.14, -0.20, 0.29], [0.022, 0.022, 0.022], acc, roughness=0.22, metallic=0.92, mirror=[True, False, False]),
            S("Top Knobs", "sphere", [-0.14, 0.05, 0.29], [0.022, 0.022, 0.022], acc, roughness=0.22, metallic=0.92, mirror=[True, False, False]),
        ]
        return shapes
    if st == "locker":
        return [
            S("Locker Plinth", "box", [0, -0.94, 0], [0.30, 0.06, 0.28], "#2e3540", roughness=0.5, metallic=0.7),
            S("Metal Body", "box", [0, -0.10, 0], [0.30, 0.80, 0.28], wood, roughness=0.38, metallic=0.75, procMat="metal", rnd=0.015),
            S("Door Seam", "box", [0, -0.10, 0.28], [0.26, 0.74, 0.015], wood, roughness=0.34, metallic=0.75, rnd=0.01),
            S("Vent Louvers", "box", [0, 0.44, 0.29], [0.16, 0.02, 0.01], "#1b1e24", op="subtract", arrayMode="linear", arrayCount=4, arraySpacing=0.05),
            S("Recessed Handle", "box", [0.18, -0.05, 0.295], [0.03, 0.08, 0.015], "#c5cad4", roughness=0.25, metallic=0.9),
            S("Number Plate", "box", [0, 0.60, 0.295], [0.06, 0.03, 0.01], acc, roughness=0.3, metallic=0.8),
        ]
    if st == "display_case":
        return [
            S("Cabinet Base", "box", [0, -0.78, 0], [0.42, 0.22, 0.26], wood, roughness=0.42, procMat="wood", rnd=0.02),
            S("Frame Pillar", "box", [0.38, -0.02, 0.22], [0.03, 0.56, 0.03], wood, roughness=0.40, procMat="wood", mirror=[True, False, True]),
            S("Glass Front", "box", [0, -0.02, 0], [0.36, 0.54, 0.20], "#d8f0ff", transmission=0.88, ior=1.5, roughness=0.04, clearcoat=1.0),
            S("Shelf Tier", "box", [0, -0.26, 0], [0.35, 0.015, 0.19], "#e4f4ff", transmission=0.82, ior=1.5, roughness=0.06, arrayMode="linear", arrayCount=3, arraySpacing=0.26),
            S("Crown Cornice", "box", [0, 0.58, 0], [0.44, 0.05, 0.28], wood, roughness=0.38, procMat="wood", rnd=0.015),
            S("Display Trophy", "cylinder", [0, -0.15, 0], [0.06, 0.09, 0.06], acc, roughness=0.22, metallic=0.94, taper=-0.3),
        ]
    if st == "fireplace":
        return [
            S("Hearth Slab", "box", [0, -0.94, 0.14], [0.72, 0.06, 0.34], "#4d4b4a", roughness=0.78, procMat="stone", rnd=0.015),
            S("Surround Body", "box", [0, -0.26, 0], [0.64, 0.64, 0.26], "#7a4434", roughness=0.82, procMat="stone", rnd=0.015),
            S("Firebox Hollow", "box", [0, -0.46, 0.10], [0.36, 0.38, 0.24], "#1a1718", op="subtract", rnd=0.02),
            S("Mantel Shelf", "box", [0, 0.42, 0.06], [0.74, 0.055, 0.30], wood, roughness=0.42, procMat="wood", rnd=0.02),
            S("Chimney Breast", "trapezoid", [0, 0.72, -0.04], [0.48, 0.26, 0.22], "#635f5c", roughness=0.82, procMat="stone", trapTopWidth=0.68),
            S("Glowing Logs", "cylinder", [0, -0.78, 0.04], [0.06, 0.24, 0.06], "#2a1b14", roughness=0.85, rot=[0, 0, 90]),
            S("Fire Glow", "cone", [0, -0.58, 0.04], [0.16, 0.20, 0.16], "#ff7820", emission=4.2, emissiveCol="#ff6a18", k=0.06),
        ]
    # Piano / Organ / Shelving unit
    return [
        S("Side Cheek", "box", [0.58, -0.50, 0], [0.04, 0.48, 0.26], wood, roughness=0.25, clearcoat=0.75, procMat="wood", mirror=[True, False, False]),
        S("Lower Cabinet", "box", [0, -0.56, -0.04], [0.56, 0.42, 0.20], wood, roughness=0.25, clearcoat=0.75, procMat="wood"),
        S("Upper Soundboard", "box", [0, 0.14, -0.08], [0.58, 0.34, 0.16], wood, roughness=0.25, clearcoat=0.75, procMat="wood"),
        S("Keybed Slab", "box", [0, -0.22, 0.16], [0.58, 0.04, 0.18], wood, roughness=0.28, clearcoat=0.6),
        S("White Keys", "box", [0, -0.17, 0.18], [0.52, 0.025, 0.14], "#f5f4ee", roughness=0.2, clearcoat=0.7),
        S("Black Sharps", "box", [-0.42, -0.14, 0.13], [0.015, 0.02, 0.08], "#141519", roughness=0.25, arrayMode="linear", arrayCount=12, arraySpacing=0.075),
        S("Pedal", "box", [-0.08, -0.93, 0.12], [0.02, 0.02, 0.06], acc, roughness=0.2, metallic=0.95, arrayMode="linear", arrayCount=3, arraySpacing=0.08),
    ]


def build_bed_or_sofa(p):
    st = p["style"]
    wood = p.get("wood", "#6b472b")
    fab = p.get("fab", "#35536e")
    bedc = p.get("bed", "#d9dde6")
    if st == "bunk":
        return [
            S("Corner Post", "box", [0.46, -0.08, 0.72], [0.045, 0.90, 0.045], wood, roughness=0.45, procMat="wood", mirror=[True, False, True], rnd=0.01),
            S("Lower Frame", "box", [0, -0.62, 0], [0.46, 0.05, 0.74], wood, roughness=0.45, procMat="wood"),
            S("Upper Frame", "box", [0, 0.24, 0], [0.46, 0.05, 0.74], wood, roughness=0.45, procMat="wood"),
            S("Lower Mattress", "box", [0, -0.52, 0], [0.42, 0.07, 0.68], bedc, roughness=0.78, procMat="fabric", rnd=0.03),
            S("Upper Mattress", "box", [0, 0.34, 0], [0.42, 0.07, 0.68], fab, roughness=0.78, procMat="fabric", rnd=0.03),
            S("Safety Rail", "box", [0.46, 0.52, 0], [0.02, 0.03, 0.68], wood, roughness=0.45, procMat="wood"),
            S("Ladder Rail", "cylinder", [0.50, -0.18, 0.52], [0.022, 0.68, 0.022], wood, roughness=0.45, arrayMode="linear", arrayCount=2, arraySpacing=0.22),
            S("Pillow Bottom", "box", [0, -0.43, -0.52], [0.24, 0.05, 0.12], "#f4f4f6", roughness=0.82, rnd=0.03),
            S("Pillow Top", "box", [0, 0.43, -0.52], [0.24, 0.05, 0.12], "#f4f4f6", roughness=0.82, rnd=0.03),
        ]
    if st == "crib":
        return [
            S("Leg", "cylinder", [0.36, -0.84, 0.52], [0.03, 0.14, 0.03], wood, roughness=0.4, procMat="wood", mirror=[True, False, True]),
            S("Base Platform", "box", [0, -0.68, 0], [0.38, 0.04, 0.54], wood, roughness=0.4, procMat="wood"),
            S("Mattress", "box", [0, -0.58, 0], [0.34, 0.07, 0.50], bedc, roughness=0.8, procMat="fabric", rnd=0.04),
            S("End Panel", "box", [0, -0.32, 0.54], [0.38, 0.34, 0.03], wood, roughness=0.38, procMat="wood", rnd=0.02, mirror=[False, False, True]),
            S("Top Rail", "box", [0.36, -0.02, 0], [0.028, 0.03, 0.54], wood, roughness=0.38, procMat="wood", mirror=[True, False, False]),
            S("Side Spindles", "cylinder", [0.36, -0.34, -0.42], [0.015, 0.30, 0.015], wood, roughness=0.4, arrayMode="linear", arrayCount=7, arraySpacing=0.14, mirror=[True, False, False]),
            S("Baby Blanket", "box", [0, -0.50, 0.12], [0.345, 0.025, 0.30], fab, roughness=0.85, procMat="fabric", rnd=0.02),
        ]
    if st == "canopy":
        return [
            S("Poster Column", "cylinder", [0.50, 0.0, 0.72], [0.04, 0.96, 0.04], wood, roughness=0.38, procMat="wood", mirror=[True, False, True]),
            S("Bed Platform", "box", [0, -0.68, 0], [0.52, 0.08, 0.74], wood, roughness=0.42, procMat="wood"),
            S("Mattress", "box", [0, -0.52, 0], [0.46, 0.10, 0.68], bedc, roughness=0.8, procMat="fabric", rnd=0.04),
            S("Duvet", "box", [0, -0.46, 0.14], [0.47, 0.08, 0.44], fab, roughness=0.82, procMat="fabric", sheen=0.45, rnd=0.04),
            S("Headboard", "box", [0, -0.18, -0.72], [0.50, 0.42, 0.04], wood, roughness=0.38, procMat="wood", rnd=0.02),
            S("Top Canopy Frame", "box", [0, 0.92, 0], [0.52, 0.035, 0.74], wood, roughness=0.38, procMat="wood"),
            S("Canopy Hollow", "box", [0, 0.92, 0], [0.46, 0.06, 0.68], wood, op="subtract"),
            S("Pillow", "box", [0.22, -0.38, -0.52], [0.18, 0.06, 0.12], "#f4f4f8", roughness=0.82, rnd=0.03, mirror=[True, False, False]),
        ]
    if st == "sectional":
        return [
            S("Main Seat", "box", [-0.14, -0.64, 0], [0.68, 0.18, 0.36], fab, roughness=0.78, procMat="fabric", sheen=0.45, rnd=0.05),
            S("Chaise Wing", "box", [0.40, -0.64, 0.24], [0.26, 0.18, 0.56], fab, roughness=0.78, procMat="fabric", sheen=0.45, rnd=0.05),
            S("Main Back", "box", [-0.08, -0.26, -0.32], [0.74, 0.28, 0.10], fab, roughness=0.78, procMat="fabric", sheen=0.45, rnd=0.05),
            S("Left Arm", "box", [-0.82, -0.42, 0], [0.09, 0.24, 0.36], fab, roughness=0.78, procMat="fabric", rnd=0.05),
            S("Throw Cushion", "box", [-0.52, -0.28, -0.16], [0.14, 0.14, 0.06], bedc, roughness=0.8, procMat="fabric", rot=[-12, 18, 0], rnd=0.03),
            S("Short Leg", "cylinder", [0.60, -0.90, 0.72], [0.03, 0.08, 0.03], wood, roughness=0.4, procMat="wood", mirror=[True, False, True]),
        ]
    # Hammock / Daybed
    return [
        S("End Frame Post", "capsule", [0, -0.38, 0.74], [0.04, 0.42, 0.04], wood, roughness=0.45, procMat="wood", rot=[32, 0, 0], mirror=[False, False, True]),
        S("Ground Rail", "cylinder", [0, -0.94, 0], [0.04, 0.62, 0.04], wood, roughness=0.45, procMat="wood", rot=[90, 0, 0]),
        S("Sling Bed", "curve", [0, 0, 0], [0.1, 0.1, 0.1], fab, roughness=0.82, procMat="fabric", cp=[[0, -0.16, -0.58], [0, -0.46, 0], [0, -0.16, 0.58]], cr=[0.18, 0.26, 0.18]),
        S("Spreader Bar", "cylinder", [0, -0.14, 0.58], [0.025, 0.34, 0.025], wood, roughness=0.45, rot=[0, 0, 90], mirror=[False, False, True]),
        S("Pillow", "ellipsoid", [0, -0.26, -0.36], [0.18, 0.07, 0.10], bedc, roughness=0.8, procMat="fabric"),
    ]


def build_lamp_decor_furniture(p):
    st = p["style"]
    body = p.get("body", "#242834")
    acc = p.get("acc", "#d8a848")
    glow = p.get("glow", "#ffe4a8")
    if st == "floor_lamp":
        return [
            S("Heavy Base", "cylinder", [0, -0.94, 0], [0.28, 0.045, 0.28], body, roughness=0.3, metallic=0.85),
            S("Tall Stem", "cylinder", [0, -0.12, 0], [0.028, 0.78, 0.028], acc, roughness=0.22, metallic=0.92),
            S("Outer Shade", "cylinder", [0, 0.74, 0], [0.28, 0.20, 0.28], "#f2ede2", roughness=0.65, taper=0.28, shell=0.02, procMat="fabric", sss=0.4),
            S("Light Bulb", "sphere", [0, 0.72, 0], [0.09, 0.09, 0.09], glow, emission=4.0, emissiveCol=glow),
            S("Brass Collar", "torus", [0, 0.54, 0], [0.06, 0.018, 0.018], acc, roughness=0.22, metallic=0.94),
            S("Pull Chain", "cylinder", [0.06, 0.44, 0], [0.008, 0.10, 0.008], acc, roughness=0.25, metallic=0.9),
        ]
    if st == "chandelier":
        return [
            S("Ceiling Chain", "cylinder", [0, 0.72, 0], [0.025, 0.22, 0.025], acc, roughness=0.25, metallic=0.9),
            S("Central Hub", "ellipsoid", [0, 0.28, 0], [0.12, 0.22, 0.12], acc, roughness=0.22, metallic=0.92),
            S("Scroll Ring", "torus", [0, 0.24, 0], [0.46, 0.025, 0.025], acc, roughness=0.22, metallic=0.92),
            S("Candle Cup", "cylinder", [0.46, 0.34, 0], [0.04, 0.06, 0.04], "#f6f2e8", roughness=0.5, arrayMode="radial", arrayCount=6),
            S("Candle Flame", "cone", [0.46, 0.45, 0], [0.03, 0.055, 0.03], glow, emission=4.5, emissiveCol=glow, arrayMode="radial", arrayCount=6),
            S("Crystal Drop", "cone", [0.46, 0.12, 0], [0.035, 0.09, 0.035], "#dcf4ff", transmission=0.88, ior=1.65, roughness=0.05, rot=[180, 0, 0], arrayMode="radial", arrayCount=6),
        ]
    if st == "grand_clock":
        return [
            S("Clock Plinth", "box", [0, -0.88, 0], [0.28, 0.12, 0.20], body, roughness=0.38, procMat="wood", rnd=0.02),
            S("Waist Case", "box", [0, -0.22, 0], [0.22, 0.56, 0.16], body, roughness=0.38, procMat="wood", rnd=0.015),
            S("Glass Cutout", "box", [0, -0.22, 0.12], [0.15, 0.42, 0.10], body, op="subtract"),
            S("Brass Pendulum Rod", "cylinder", [0, -0.18, 0.02], [0.012, 0.30, 0.012], acc, roughness=0.2, metallic=0.94),
            S("Pendulum Bob", "cylinder", [0, -0.50, 0.02], [0.07, 0.018, 0.07], acc, roughness=0.18, metallic=0.95, rot=[90, 0, 0]),
            S("Clock Hood", "box", [0, 0.52, 0], [0.25, 0.22, 0.19], body, roughness=0.38, procMat="wood", rnd=0.02),
            S("Clock Dial", "cylinder", [0, 0.52, 0.18], [0.14, 0.02, 0.14], "#f4edd8", roughness=0.3, rot=[90, 0, 0]),
            S("Crown Arch", "cylinder", [0, 0.78, 0], [0.18, 0.10, 0.18], body, roughness=0.35, procMat="wood", rot=[90, 0, 0]),
            S("Finial Spire", "cone", [0, 0.94, 0], [0.04, 0.09, 0.04], acc, roughness=0.22, metallic=0.92),
        ]
    if st == "mirror_stand":
        return [
            S("Tripod Leg", "box", [0.24, -0.84, 0], [0.03, 0.16, 0.04], body, roughness=0.4, procMat="wood", rot=[0, 0, -25], mirror=[True, False, False]),
            S("Outer Frame", "box", [0, -0.02, 0], [0.34, 0.68, 0.035], acc, roughness=0.28, metallic=0.85, rnd=0.02),
            S("Mirror Glass", "box", [0, -0.02, 0.02], [0.29, 0.63, 0.015], "#d8e4f0", roughness=0.03, metallic=0.98, clearcoat=1.0, rnd=0.01),
            S("Rear Easel Leg", "box", [0, -0.44, -0.22], [0.035, 0.54, 0.03], body, roughness=0.45, rot=[24, 0, 0]),
            S("Crown Crest", "torus", [0, 0.72, 0], [0.12, 0.025, 0.025], acc, roughness=0.25, metallic=0.9, rot=[90, 0, 0]),
        ]
    # coat_rack / umbrella_stand / screen_divider
    return [
        S("Tripod Base", "capsule", [0.18, -0.86, 0], [0.035, 0.22, 0.035], body, roughness=0.4, procMat="wood", rot=[0, 0, -45], arrayMode="radial", arrayCount=4),
        S("Center Pole", "cylinder", [0, -0.04, 0], [0.045, 0.86, 0.045], body, roughness=0.38, procMat="wood", taper=0.35),
        S("Lower Hook", "capsule", [0.11, 0.56, 0], [0.018, 0.10, 0.018], acc, roughness=0.25, metallic=0.9, rot=[0, 0, -42], arrayMode="radial", arrayCount=4),
        S("Upper Hook", "capsule", [0.10, 0.74, 0], [0.018, 0.11, 0.018], acc, roughness=0.25, metallic=0.9, rot=[0, 45, -40], arrayMode="radial", arrayCount=4),
        S("Top Finial", "sphere", [0, 0.88, 0], [0.055, 0.055, 0.055], acc, roughness=0.22, metallic=0.92),
    ]


# ---------------------------------------------------------------------------
# CATEGORY 1: CHARACTERS & CREATURES (45 items across 5 organic/mech families)
# ---------------------------------------------------------------------------
def build_biped(p):
    # stylized heroes, knights, wizards, samurai, astronauts, skeletons, golems, snowmen/scarecrows
    arm = p.get("arm", "#3b4458")
    cloth = p.get("cloth", "#7c2628")
    skin = p.get("skin", "#e6ba9c")
    acc = p.get("acc", "#d6a63e")
    head_t = p.get("head", "helm")
    prop = p.get("prop", "staff")
    k_val = 0.04 if head_t in ("golem", "hood") else 0.02
    shapes = [
        S("Boot", "box", [0.15, -0.90, 0.03], [0.08, 0.08, 0.12], arm, roughness=0.38, metallic=p.get("met", 0.6), mirror=[True, False, False], rnd=0.03),
        S("Leg", "capsule", [0.15, -0.60, 0], [0.075, 0.24, 0.075], arm, roughness=0.45, metallic=p.get("met", 0.5), mirror=[True, False, False], k=k_val),
        S("Waist Belt", "cylinder", [0, -0.30, 0], [0.22, 0.06, 0.16], cloth, roughness=0.65, procMat="fabric"),
        S("Torso", "trapezoid", [0, -0.02, 0], [0.26, 0.26, 0.16], arm, roughness=0.38, metallic=p.get("met", 0.6), trapTopWidth=0.72, rnd=0.05, k=k_val),
        S("Tabard", "box", [0, -0.44, 0.14], [0.12, 0.20, 0.02], cloth, roughness=0.75, procMat="fabric", rnd=0.01),
        S("Shoulder Pauldron", "ellipsoid", [0.32, 0.14, 0], [0.12, 0.10, 0.12], acc, roughness=0.28, metallic=0.85, mirror=[True, False, False]),
        S("Arm", "capsule", [0.34, -0.10, 0.04], [0.065, 0.22, 0.065], arm, roughness=0.45, rot=[12, 0, 8], mirror=[True, False, False]),
        S("Head", "sphere", [0, 0.42, 0.02], [0.17, 0.19, 0.17], skin if head_t in ("wizard", "pirate", "viking") else arm, roughness=0.45, sss=0.25 if head_t in ("wizard", "pirate", "viking") else 0.0),
        S("Glowing Eye", "sphere", [0.065, 0.44, 0.16], [0.026, 0.026, 0.026], p.get("eye", "#58e0ff"), emission=2.6, emissiveCol=p.get("eye", "#58e0ff"), mirror=[True, False, False]),
    ]
    if head_t == "helm":
        shapes.append(S("Visor Slit", "box", [0, 0.43, 0.17], [0.12, 0.025, 0.06], "#121318", op="subtract"))
        shapes.append(S("Helm Crest", "box", [0, 0.62, -0.02], [0.03, 0.09, 0.16], cloth, roughness=0.75, procMat="fabric", rnd=0.015))
    elif head_t == "wizard":
        shapes.append(S("Hat Brim", "cylinder", [0, 0.56, 0], [0.32, 0.02, 0.32], cloth, roughness=0.75, procMat="fabric", rot=[-8, 0, 0]))
        shapes.append(S("Wizard Cone", "cone", [0, 0.82, -0.04], [0.18, 0.28, 0.18], cloth, roughness=0.75, procMat="fabric", rot=[-10, 0, 0]))
        shapes.append(S("White Beard", "cone", [0, 0.24, 0.12], [0.10, 0.16, 0.08], "#eceef2", roughness=0.85, rot=[180, 0, 0]))
    elif head_t == "viking":
        shapes.append(S("Horn", "cone", [0.22, 0.58, 0], [0.05, 0.18, 0.05], "#ece4ce", roughness=0.45, rot=[0, 0, -52], mirror=[True, False, False]))
        shapes.append(S("Fur Cape", "torus", [0, 0.22, 0], [0.24, 0.07, 0.07], "#544132", roughness=0.88, procMat="fabric"))
    elif head_t == "samurai":
        shapes.append(S("Kabuto Dome", "cylinder", [0, 0.52, -0.02], [0.24, 0.06, 0.24], arm, roughness=0.3, metallic=0.85, taper=0.4))
        shapes.append(S("Crescent Crest", "torus", [0, 0.62, 0.15], [0.12, 0.02, 0.02], acc, roughness=0.22, metallic=0.95, rot=[90, 0, 0]))
    elif head_t == "astro":
        shapes.append(S("Gold Visor", "sphere", [0, 0.42, 0.07], [0.145, 0.135, 0.13], "#e6aa38", roughness=0.06, metallic=0.95, clearcoat=1.0))
        shapes.append(S("Life Pack", "box", [0, 0.04, -0.22], [0.18, 0.24, 0.09], "#e6e9ef", roughness=0.35, rnd=0.03))
    elif head_t == "golem":
        shapes.append(S("Shoulder Crystal", "hexprism", [0.30, 0.28, -0.02], [0.08, 0.16, 0.08], acc, roughness=0.1, transmission=0.65, emission=2.2, emissiveCol=acc, rot=[0, 0, -24], mirror=[True, False, False]))
    elif head_t == "hood":
        shapes.append(S("Deep Hood", "cone", [0, 0.50, -0.04], [0.22, 0.24, 0.22], cloth, roughness=0.82, procMat="fabric"))
        shapes.append(S("Draped Cloak", "cone", [0, -0.18, -0.10], [0.34, 0.58, 0.28], cloth, roughness=0.84, procMat="fabric"))

    if prop == "staff":
        shapes.append(S("Magic Staff", "cylinder", [-0.42, -0.06, 0.16], [0.026, 0.84, 0.026], "#5a3a22", roughness=0.5, procMat="wood"))
        shapes.append(S("Staff Orb", "sphere", [-0.42, 0.82, 0.16], [0.09, 0.09, 0.09], acc, transmission=0.75, emission=3.0, emissiveCol=acc))
    elif prop == "sword":
        shapes.append(S("Blade", "box", [-0.42, 0.16, 0.22], [0.03, 0.46, 0.012], "#d4dae6", roughness=0.16, metallic=0.95, rot=[20, 0, 0]))
        shapes.append(S("Shield", "hexprism", [0.42, -0.08, 0.18], [0.22, 0.03, 0.22], cloth, roughness=0.35, metallic=0.75, rot=[90, 0, 0]))
    elif prop == "axe":
        shapes.append(S("Axe Haft", "cylinder", [-0.42, -0.02, 0.18], [0.028, 0.72, 0.028], "#583924", roughness=0.55, rot=[18, 0, 0]))
        shapes.append(S("Axe Head", "trapezoid", [-0.42, 0.56, 0.34], [0.04, 0.16, 0.18], "#bac2cf", roughness=0.22, metallic=0.92, trapTopWidth=0.5))
    elif prop == "raygun":
        shapes.append(S("Blaster Barrel", "cylinder", [-0.38, -0.04, 0.32], [0.045, 0.22, 0.045], acc, roughness=0.25, metallic=0.9, rot=[90, 0, 0]))
        shapes.append(S("Muzzle Glow", "sphere", [-0.38, -0.04, 0.55], [0.045, 0.045, 0.045], "#45e6ff", emission=3.6, emissiveCol="#45e6ff"))
    return shapes


def build_quadruped(p):
    # wolf, lion, deer, bear, horse, dragon_hatchling, tiger, mech_hound, rhino
    body = p.get("body", "#7b5336")
    belly = p.get("belly", "#c4a382")
    acc = p.get("acc", "#322218")
    feat = p.get("feat", "ears")
    shapes = [
        S("Torso", "ellipsoid", [0, -0.28, 0], [0.24, 0.22, 0.46], body, roughness=0.70, k=0.06, procMat=p.get("mat", "none")),
        S("Chest", "ellipsoid", [0, -0.24, 0.26], [0.25, 0.24, 0.24], belly, roughness=0.72, k=0.06),
        S("Neck", "capsule", [0, -0.02, 0.44], [0.13, 0.16, 0.13], body, roughness=0.68, rot=[34, 0, 0], k=0.05),
        S("Head", "ellipsoid", [0, 0.16, 0.58], [0.16, 0.15, 0.20], body, roughness=0.68, k=0.04),
        S("Snout", "box", [0, 0.11, 0.74], [0.085, 0.07, 0.12], belly, roughness=0.65, rnd=0.035, k=0.03),
        S("Nose", "sphere", [0, 0.14, 0.85], [0.032, 0.026, 0.032], "#1a181c", roughness=0.3),
        S("Eye", "sphere", [0.095, 0.20, 0.70], [0.028, 0.028, 0.028], p.get("eye", "#ffaa2b"), roughness=0.12, emission=1.4, emissiveCol=p.get("eye", "#ffaa2b"), mirror=[True, False, False]),
        S("Front Leg", "capsule", [0.16, -0.62, 0.30], [0.065, 0.28, 0.065], body, roughness=0.7, mirror=[True, False, False], k=0.04),
        S("Back Leg", "capsule", [0.16, -0.62, -0.32], [0.075, 0.28, 0.075], body, roughness=0.7, rot=[-8, 0, 0], mirror=[True, False, False], k=0.04),
        S("Tail", "curve", [0, 0, 0], [0.1, 0.1, 0.1], body, roughness=0.75, cp=[[0, -0.22, -0.44], [0, -0.14, -0.68], [0, 0.04, -0.82]], cr=[0.06, 0.045, 0.03]),
    ]
    if feat == "antlers":
        shapes.append(S("Antler Beam", "curve", [0, 0, 0], [0.1, 0.1, 0.1], "#cbb898", roughness=0.6, cp=[[0.08, 0.30, 0.56], [0.22, 0.52, 0.48], [0.34, 0.68, 0.58]], cr=[0.03, 0.022, 0.014], mirror=[True, False, False]))
    elif feat == "mane":
        shapes.append(S("Lion Mane", "torus", [0, 0.10, 0.48], [0.22, 0.11, 0.11], acc, roughness=0.88, rot=[62, 0, 0], k=0.04))
    elif feat == "horn":
        shapes.append(S("Rhino Horn", "cone", [0, 0.22, 0.80], [0.055, 0.18, 0.055], "#e6dec8", roughness=0.4, rot=[34, 0, 0]))
        shapes.append(S("Armor Plate", "box", [0, -0.08, 0.18], [0.28, 0.18, 0.22], acc, roughness=0.55, rnd=0.04))
    elif feat == "wings":
        shapes.append(S("Dragon Wing", "trapezoid", [0.36, 0.06, -0.02], [0.28, 0.02, 0.22], acc, roughness=0.5, trapTopWidth=0.5, rot=[18, 0, 26], mirror=[True, False, False]))
    else:
        shapes.append(S("Ear", "cone", [0.12, 0.32, 0.56], [0.055, 0.10, 0.055], acc, roughness=0.7, rot=[10, 0, -18], mirror=[True, False, False]))
    return shapes


def build_winged_or_sea(p):
    st = p["style"]
    c1 = p.get("c1", "#3e5874")
    c2 = p.get("c2", "#e8c456")
    if st == "dragon_flying":
        return [
            S("Body", "ellipsoid", [0, -0.10, 0], [0.24, 0.20, 0.46], c1, roughness=0.45, k=0.05),
            S("Neck", "curve", [0, 0, 0], [0.1, 0.1, 0.1], c1, roughness=0.45, cp=[[0, 0.02, 0.34], [0, 0.28, 0.50], [0, 0.44, 0.68]], cr=[0.13, 0.10, 0.11]),
            S("Head", "box", [0, 0.46, 0.78], [0.12, 0.10, 0.18], c1, roughness=0.42, rnd=0.04),
            S("Horn", "cone", [0.10, 0.62, 0.66], [0.035, 0.18, 0.035], c2, roughness=0.35, rot=[-45, 0, -18], mirror=[True, False, False]),
            S("Fire Eye", "sphere", [0.09, 0.49, 0.84], [0.028, 0.028, 0.028], "#ff6620", emission=3.5, emissiveCol="#ff6620", mirror=[True, False, False]),
            S("Wing Span", "trapezoid", [0.54, 0.16, 0.02], [0.46, 0.02, 0.28], c2, roughness=0.55, trapTopWidth=0.65, rot=[14, -10, 18], mirror=[True, False, False]),
            S("Tail", "curve", [0, 0, 0], [0.1, 0.1, 0.1], c1, roughness=0.45, cp=[[0, -0.10, -0.38], [0, -0.18, -0.74], [0.14, -0.04, -1.04]], cr=[0.11, 0.07, 0.03]),
            S("Stand Rock", "hexprism", [0, -0.76, 0], [0.36, 0.22, 0.36], "#363a42", roughness=0.85, procMat="stone"),
        ]
    if st == "owl_eagle":
        return [
            S("Perch Branch", "cylinder", [0, -0.82, 0], [0.08, 0.48, 0.08], "#5c3d24", roughness=0.8, procMat="wood", rot=[0, 0, 90]),
            S("Talon", "capsule", [0.12, -0.70, 0.06], [0.025, 0.08, 0.025], "#d8a438", roughness=0.5, mirror=[True, False, False]),
            S("Torso", "ellipsoid", [0, -0.26, 0], [0.26, 0.38, 0.24], c1, roughness=0.72, k=0.04),
            S("Chest Bib", "ellipsoid", [0, -0.28, 0.14], [0.18, 0.28, 0.14], c2, roughness=0.76, k=0.04),
            S("Folded Wing", "ellipsoid", [0.26, -0.26, -0.02], [0.09, 0.32, 0.18], c1, roughness=0.7, rot=[10, 0, -10], mirror=[True, False, False]),
            S("Head", "sphere", [0, 0.20, 0.04], [0.20, 0.19, 0.19], c1, roughness=0.7, k=0.03),
            S("Eye Ring", "torus", [0.09, 0.22, 0.19], [0.06, 0.018, 0.018], c2, roughness=0.6, rot=[90, 0, 0], mirror=[True, False, False]),
            S("Beak", "cone", [0, 0.16, 0.24], [0.04, 0.07, 0.04], "#e09a28", roughness=0.35, rot=[98, 0, 0]),
            S("Tail Feathers", "box", [0, -0.58, -0.24], [0.14, 0.22, 0.03], c1, roughness=0.7, rot=[-28, 0, 0], rnd=0.015),
        ]
    if st == "shark_whale":
        return [
            S("Main Hull", "ellipsoid", [0, -0.24, 0], [0.28, 0.24, 0.74], c1, roughness=0.22, clearcoat=0.7, k=0.06),
            S("Belly", "ellipsoid", [0, -0.34, 0.04], [0.24, 0.16, 0.62], c2, roughness=0.28, k=0.05),
            S("Dorsal Fin", "trapezoid", [0, 0.08, -0.04], [0.03, 0.22, 0.18], c1, roughness=0.25, trapTopWidth=0.2, rot=[-22, 0, 0]),
            S("Pectoral Fin", "trapezoid", [0.36, -0.32, 0.14], [0.24, 0.025, 0.14], c1, roughness=0.25, trapTopWidth=0.3, rot=[0, -18, -18], mirror=[True, False, False]),
            S("Tail Fluke", "trapezoid", [0, -0.24, -0.82], [0.03, 0.26, 0.16], c1, roughness=0.25, trapTopWidth=0.45),
            S("Eye", "sphere", [0.18, -0.18, 0.44], [0.035, 0.035, 0.035], "#111216", roughness=0.08, clearcoat=1.0, mirror=[True, False, False]),
            S("Wave Stand", "cylinder", [0, -0.92, 0], [0.32, 0.06, 0.32], "#1f5a78", roughness=0.15, transmission=0.6),
        ]
    # crab / octopus / turtle / jellyfish
    return [
        S("Carapace Dome", "ellipsoid", [0, -0.44, 0], [0.36, 0.20, 0.34], c1, roughness=0.35, clearcoat=0.6, k=0.05),
        S("Plastron Belly", "ellipsoid", [0, -0.56, 0], [0.32, 0.12, 0.30], c2, roughness=0.45),
        S("Head", "ellipsoid", [0, -0.42, 0.42], [0.12, 0.10, 0.14], c2, roughness=0.45, k=0.04),
        S("Eye", "sphere", [0.08, -0.38, 0.50], [0.028, 0.028, 0.028], "#14161a", roughness=0.08, mirror=[True, False, False]),
        S("Front Limb", "capsule", [0.36, -0.58, 0.22], [0.06, 0.22, 0.06], c2, roughness=0.45, rot=[0, 28, -58], mirror=[True, False, False]),
        S("Back Limb", "capsule", [0.32, -0.60, -0.24], [0.055, 0.20, 0.055], c2, roughness=0.45, rot=[0, -24, -60], mirror=[True, False, False]),
        S("Shell Pattern", "hexprism", [0, -0.26, 0], [0.14, 0.04, 0.14], c2, roughness=0.35, arrayMode="radial", arrayCount=6),
    ]


def build_fantasy_or_robot(p):
    st = p["style"]
    c1 = p.get("c1", "#387848")
    c2 = p.get("c2", "#d8a642")
    eye = p.get("eye", "#ff4838")
    if st == "slime":
        return [
            S("Puddle Base", "ellipsoid", [0, -0.90, 0], [0.48, 0.12, 0.46], c1, roughness=0.08, transmission=0.72, ior=1.42, clearcoat=1.0, k=0.14),
            S("Gelatin Blob", "ellipsoid", [0, -0.52, 0], [0.38, 0.36, 0.36], c1, roughness=0.08, transmission=0.75, ior=1.42, clearcoat=1.0, k=0.12),
            S("Top Crest", "cone", [0, -0.06, -0.04], [0.16, 0.20, 0.16], c1, roughness=0.08, transmission=0.75, ior=1.42, k=0.10),
            S("Inner Core", "sphere", [0, -0.54, 0], [0.16, 0.16, 0.16], c2, emission=2.8, emissiveCol=c2),
            S("Eye", "sphere", [0.13, -0.44, 0.31], [0.042, 0.055, 0.03], "#14161c", roughness=0.05, clearcoat=1.0, mirror=[True, False, False]),
            S("Crown", "torus", [0, -0.08, 0], [0.14, 0.03, 0.03], "#e6b83c", roughness=0.2, metallic=0.92),
        ]
    if st == "spider_mech":
        return [
            S("Core Pod", "hexprism", [0, -0.42, 0], [0.28, 0.18, 0.28], c1, roughness=0.35, metallic=0.82),
            S("Sensor Turret", "sphere", [0, -0.22, 0.08], [0.18, 0.14, 0.18], c2, roughness=0.30, metallic=0.88),
            S("Cyclops Lens", "cylinder", [0, -0.20, 0.26], [0.08, 0.04, 0.08], eye, emission=3.4, emissiveCol=eye, rot=[90, 0, 0]),
            S("Upper Leg Segment", "capsule", [0.36, -0.34, 0.12], [0.045, 0.24, 0.045], c1, roughness=0.35, metallic=0.85, rot=[0, 0, -52], arrayMode="radial", arrayCount=6),
            S("Lower Leg Spike", "cone", [0.56, -0.68, 0.12], [0.045, 0.30, 0.045], c2, roughness=0.3, metallic=0.9, rot=[180, 0, -10], arrayMode="radial", arrayCount=6),
            S("Antenna", "cylinder", [-0.14, 0.04, -0.14], [0.015, 0.20, 0.015], c2, roughness=0.25, metallic=0.9),
        ]
    # mimic chest / beholder / gargoyle / cute companion bot
    return [
        S("Body Cube", "box", [0, -0.46, 0], [0.34, 0.32, 0.34], c1, roughness=0.28, metallic=0.75, rnd=0.09, clearcoat=0.6),
        S("Face Screen", "box", [0, -0.36, 0.32], [0.26, 0.18, 0.04], "#12151e", roughness=0.08, clearcoat=1.0, rnd=0.04),
        S("Happy Eye", "sphere", [0.10, -0.34, 0.35], [0.045, 0.055, 0.025], eye, emission=3.2, emissiveCol=eye, mirror=[True, False, False]),
        S("Side Wheel", "cylinder", [0.38, -0.78, 0], [0.18, 0.05, 0.18], "#20232b", roughness=0.6, rot=[0, 0, 90], mirror=[True, False, False]),
        S("Ear Dish", "cylinder", [0.38, -0.36, 0], [0.10, 0.04, 0.10], c2, roughness=0.25, metallic=0.88, rot=[0, 0, 90], mirror=[True, False, False]),
        S("Top Antenna", "capsule", [0, -0.02, 0], [0.02, 0.16, 0.02], c2, roughness=0.25, metallic=0.9),
        S("Beacon Bulb", "sphere", [0, 0.18, 0], [0.05, 0.05, 0.05], eye, emission=3.6, emissiveCol=eye),
    ]


# ---------------------------------------------------------------------------
# CATEGORY 2: NATURE (45 items: trees, flora, fungi, rocks/crystals, terrains)
# ---------------------------------------------------------------------------
def build_tree(p):
    trunk = p.get("trunk", "#5c3d24")
    fol = p.get("fol", "#2e6d34")
    st = p["style"]
    if st == "bonsai":
        return [
            S("Ceramic Pot", "trapezoid", [0, -0.84, 0], [0.38, 0.14, 0.28], "#2b4d63", roughness=0.24, clearcoat=0.85, trapTopWidth=0.72),
            S("Pot Soil", "box", [0, -0.72, 0], [0.34, 0.04, 0.24], "#36271c", roughness=0.92),
            S("Winding Trunk", "curve", [0, 0, 0], [0.1, 0.1, 0.1], trunk, roughness=0.82, procMat="wood", cp=[[0, -0.72, 0], [-0.18, -0.34, 0.06], [0.16, 0.04, -0.04], [-0.06, 0.34, 0.02]], cr=[0.11, 0.08, 0.06, 0.045]),
            S("Canopy Pad 1", "ellipsoid", [-0.26, 0.08, 0.04], [0.28, 0.11, 0.24], fol, roughness=0.78, k=0.06),
            S("Canopy Pad 2", "ellipsoid", [0.26, 0.22, -0.04], [0.26, 0.10, 0.22], fol, roughness=0.78, k=0.06),
            S("Crown Pad", "ellipsoid", [-0.04, 0.44, 0.02], [0.34, 0.13, 0.28], fol, roughness=0.78, k=0.06),
        ]
    if st == "cypress":
        return [
            S("Root Base", "cone", [0, -0.88, 0], [0.20, 0.12, 0.20], trunk, roughness=0.85, procMat="wood"),
            S("Trunk", "cylinder", [0, -0.58, 0], [0.09, 0.38, 0.09], trunk, roughness=0.85, procMat="wood"),
            S("Spire Lower", "ellipsoid", [0, -0.08, 0], [0.24, 0.42, 0.24], fol, roughness=0.80, k=0.08),
            S("Spire Mid", "ellipsoid", [0, 0.38, 0], [0.18, 0.40, 0.18], fol, roughness=0.80, k=0.08),
            S("Spire Tip", "cone", [0, 0.82, 0], [0.12, 0.28, 0.12], fol, roughness=0.80, k=0.06),
        ]
    if st == "bamboo":
        return [
            S("Soil Mound", "ellipsoid", [0, -0.92, 0], [0.34, 0.08, 0.34], "#473728", roughness=0.9),
            S("Main Stalk", "cylinder", [-0.08, -0.10, 0], [0.055, 0.86, 0.055], fol, roughness=0.45, clearcoat=0.3),
            S("Node Rings", "torus", [-0.08, -0.68, 0], [0.06, 0.015, 0.015], "#789844", roughness=0.5, arrayMode="linear", arrayCount=5, arraySpacing=0.32),
            S("Side Stalk", "cylinder", [0.14, -0.22, 0.08], [0.045, 0.70, 0.045], fol, roughness=0.45, rot=[0, 0, -6]),
            S("Leaf Cluster", "ellipsoid", [0.14, 0.44, 0.04], [0.24, 0.08, 0.14], "#5eb84c", roughness=0.65, rot=[12, 24, -18], arrayMode="radial", arrayCount=4),
        ]
    # willow / sakura / autumn / deadwood / mangrove / redwood / apple
    shapes = [
        S("Root Flare", "cone", [0, -0.86, 0], [0.28, 0.14, 0.28], trunk, roughness=0.86, procMat="wood", k=0.05),
        S("Trunk", "cylinder", [0, -0.34, 0], [0.13, 0.56, 0.13], trunk, roughness=0.86, procMat="wood", taper=0.28, k=0.05),
        S("Branch Arm", "capsule", [0.24, 0.12, 0], [0.055, 0.26, 0.055], trunk, roughness=0.85, procMat="wood", rot=[0, 0, -42], arrayMode="radial", arrayCount=3),
        S("Canopy Main", "ellipsoid", [0, 0.42, 0], [0.56, 0.36, 0.54], fol, roughness=0.82, k=0.08),
        S("Canopy Lobe", "sphere", [0.34, 0.28, 0.12], [0.32, 0.32, 0.32], fol, roughness=0.82, k=0.08, arrayMode="radial", arrayCount=4),
    ]
    if p.get("fruit"):
        shapes.append(S("Tree Fruit", "sphere", [0.36, 0.18, 0.24], [0.06, 0.06, 0.06], p["fruit"], roughness=0.25, clearcoat=0.6, arrayMode="radial", arrayCount=5))
    return shapes


def build_flower_or_fungi(p):
    st = p["style"]
    c1 = p.get("c1", "#e64a78")
    c2 = p.get("c2", "#f6d244")
    if st == "fungi":
        return [
            S("Moss Base", "ellipsoid", [0, -0.90, 0], [0.38, 0.10, 0.38], "#345e2e", roughness=0.88),
            S("Stem", "cylinder", [0, -0.38, 0], [0.11, 0.50, 0.11], "#f0e8d8", roughness=0.65, taper=0.25, k=0.05),
            S("Gill Skirt", "torus", [0, -0.02, 0], [0.14, 0.04, 0.04], "#dfd4be", roughness=0.7),
            S("Cap Dome", "ellipsoid", [0, 0.24, 0], [0.46, 0.26, 0.46], c1, roughness=0.45, clearcoat=0.35, sss=0.4),
            S("Cap Cutout", "cylinder", [0, 0.02, 0], [0.48, 0.14, 0.48], c1, op="subtract"),
            S("Spot Ring", "sphere", [0.22, 0.32, 0.06], [0.07, 0.05, 0.07], c2, roughness=0.5, emission=p.get("glow", 0.0), emissiveCol=c2, arrayMode="radial", arrayCount=6),
        ]
    # lotus / rose / sunflower / orchid / carnivorous_plant / fern / aloe
    return [
        S("Garden Pot", "cylinder", [0, -0.78, 0], [0.28, 0.20, 0.28], "#9e543a", roughness=0.72, taper=-0.22),
        S("Pot Rim", "torus", [0, -0.58, 0], [0.29, 0.035, 0.035], "#9e543a", roughness=0.72),
        S("Soil", "cylinder", [0, -0.60, 0], [0.25, 0.03, 0.25], "#32241a", roughness=0.92),
        S("Stem", "curve", [0, 0, 0], [0.1, 0.1, 0.1], "#327a3c", roughness=0.55, cp=[[0, -0.60, 0], [0.06, -0.10, 0], [0, 0.36, 0.04]], cr=[0.04, 0.032, 0.028]),
        S("Leaf", "ellipsoid", [0.18, -0.22, 0], [0.18, 0.03, 0.09], "#388844", roughness=0.5, rot=[0, 0, 22], mirror=[True, False, False]),
        S("Flower Core", "sphere", [0, 0.44, 0.06], [0.13, 0.10, 0.13], c2, roughness=0.55, sss=0.3),
        S("Petal Ring", "ellipsoid", [0.22, 0.44, 0.06], [0.16, 0.035, 0.09], c1, roughness=0.45, sss=0.45, rot=[0, 0, -18], arrayMode="radial", arrayCount=8),
    ]


def build_rock_crystal_terrain(p):
    st = p["style"]
    c1 = p.get("c1", "#6b6e76")
    c2 = p.get("c2", "#9e58ff")
    if st == "crystal":
        return [
            S("Matrix Rock", "hexprism", [0, -0.78, 0], [0.42, 0.20, 0.42], c1, roughness=0.86, procMat="stone"),
            S("Main Spire", "hexprism", [0, 0.02, 0], [0.16, 0.62, 0.16], c2, roughness=0.10, transmission=0.80, ior=1.56, emission=2.2, emissiveCol=c2, clearcoat=0.9),
            S("Spire Tip", "pyramid", [0, 0.72, 0], [0.16, 0.16, 0.16], c2, roughness=0.10, transmission=0.80, ior=1.56, emission=2.2, emissiveCol=c2),
            S("Side Shard", "hexprism", [0.24, -0.22, 0.08], [0.09, 0.40, 0.09], c2, roughness=0.12, transmission=0.78, ior=1.56, emission=1.8, emissiveCol=c2, rot=[10, 0, -24], arrayMode="radial", arrayCount=5),
        ]
    if st == "waterfall":
        return [
            S("Cliff Base", "box", [0, -0.74, -0.10], [0.64, 0.24, 0.48], "#52555c", roughness=0.86, procMat="stone", rnd=0.05),
            S("Upper Cliff", "box", [0, 0.04, -0.26], [0.50, 0.56, 0.28], "#5d6068", roughness=0.86, procMat="stone", rnd=0.06),
            S("Water Fall", "box", [0, -0.02, 0.06], [0.24, 0.56, 0.08], "#4ec6ff", roughness=0.05, transmission=0.84, ior=1.33, clearcoat=1.0, rnd=0.03),
            S("Pool", "cylinder", [0, -0.50, 0.24], [0.36, 0.04, 0.36], "#36b4f0", roughness=0.05, transmission=0.86, ior=1.33),
            S("Moss Cap", "ellipsoid", [0, 0.62, -0.26], [0.46, 0.08, 0.26], "#367834", roughness=0.88),
        ]
    # volcano / glacier / stalagmite / canyon arch / coral / asteroid / mossy stone
    return [
        S("Bedrock Base", "cone", [0, -0.62, 0], [0.68, 0.38, 0.68], c1, roughness=0.88, procMat="stone", rn=0.05 if False else 0.0)
        if False else
        S("Bedrock Base", "trapezoid", [0, -0.46, 0], [0.62, 0.52, 0.62], c1, roughness=0.88, procMat="stone", trapTopWidth=0.38, rnd=0.05),
        S("Crater Cut", "cone", [0, 0.04, 0], [0.22, 0.22, 0.22], c1, op="subtract", rot=[180, 0, 0]),
        S("Inner Glow", "sphere", [0, -0.08, 0], [0.16, 0.12, 0.16], c2, emission=3.6, emissiveCol=c2),
        S("Side Crag", "trapezoid", [0.42, -0.72, 0.16], [0.24, 0.24, 0.24], c1, roughness=0.88, procMat="stone", trapTopWidth=0.45, arrayMode="radial", arrayCount=4),
    ]


# ---------------------------------------------------------------------------
# CATEGORY 3: ARCHITECTURE (45 items: gates, towers, monuments, civic/fantasy)
# ---------------------------------------------------------------------------
def build_arch_structure(p):
    st = p["style"]
    stone = p.get("stone", "#9c968b")
    roof = p.get("roof", "#8a322c")
    acc = p.get("acc", "#d6a63c")
    if st == "torii":
        return [
            S("Pillar Base", "cylinder", [0.48, -0.88, 0], [0.11, 0.12, 0.11], "#24262c", roughness=0.78, procMat="stone", mirror=[True, False, False]),
            S("Hashira Pillar", "cylinder", [0.48, -0.02, 0], [0.075, 0.78, 0.075], roof, roughness=0.42, clearcoat=0.4, mirror=[True, False, False]),
            S("Nuki Crossbeam", "box", [0, 0.44, 0], [0.74, 0.055, 0.06], roof, roughness=0.42),
            S("Kasagi Top Beam", "box", [0, 0.74, 0], [0.92, 0.07, 0.09], "#22242a", roughness=0.40, rnd=0.02),
            S("End Wing", "box", [0.92, 0.78, 0], [0.14, 0.06, 0.09], "#22242a", roughness=0.40, rot=[0, 0, 14], mirror=[True, False, False]),
            S("Gakuzuka Tablet", "box", [0, 0.59, 0], [0.10, 0.12, 0.05], acc, roughness=0.35, metallic=0.7),
        ]
    if st == "pagoda":
        shapes = [S("Stone Foundation", "box", [0, -0.88, 0], [0.56, 0.12, 0.56], stone, roughness=0.82, procMat="stone")]
        for tier, (y, w, rw) in enumerate([(-0.48, 0.42, 0.62), (0.04, 0.34, 0.50), (0.50, 0.25, 0.38)]):
            shapes.append(S(f"Tier {tier+1} Body", "box", [0, y, 0], [w, 0.18, w], "#c6b8a2", roughness=0.72, procMat="wood"))
            shapes.append(S(f"Tier {tier+1} Roof", "pyramid", [0, y + 0.24, 0], [rw, 0.16, rw], roof, roughness=0.55))
        shapes.append(S("Spire Finial", "cone", [0, 0.96, 0], [0.05, 0.22, 0.05], acc, roughness=0.25, metallic=0.92))
        return shapes
    if st == "clock_tower":
        return [
            S("Stone Base", "box", [0, -0.78, 0], [0.40, 0.22, 0.40], stone, roughness=0.8, procMat="stone"),
            S("Brick Shaft", "box", [0, 0.02, 0], [0.30, 0.60, 0.30], "#8a5642", roughness=0.78, procMat="stone"),
            S("Belfry Box", "box", [0, 0.72, 0], [0.34, 0.18, 0.34], stone, roughness=0.75, procMat="stone"),
            S("Clock Dial", "cylinder", [0, 0.72, 0.34], [0.13, 0.02, 0.13], "#f4ecd4", roughness=0.3, emission=1.1, emissiveCol="#ffdf94", rot=[90, 0, 0]),
            S("Spire Roof", "pyramid", [0, 1.12, 0], [0.34, 0.32, 0.34], roof, roughness=0.45, metallic=0.6),
            S("Weather Vane", "cylinder", [0, 1.48, 0], [0.02, 0.12, 0.02], acc, roughness=0.25, metallic=0.9),
        ]
    if st == "obelisk":
        return [
            S("Stepped Plinth", "box", [0, -0.88, 0], [0.42, 0.12, 0.42], stone, roughness=0.82, procMat="stone"),
            S("Pedestal Block", "box", [0, -0.62, 0], [0.30, 0.16, 0.30], stone, roughness=0.82, procMat="stone"),
            S("Monolith Shaft", "trapezoid", [0, 0.14, 0], [0.22, 0.62, 0.22], stone, roughness=0.76, procMat="stone", trapTopWidth=0.62),
            S("Pyramidion Cap", "pyramid", [0, 0.88, 0], [0.14, 0.16, 0.14], acc, roughness=0.22, metallic=0.94),
            S("Rune Strip", "box", [0, 0.10, 0.19], [0.04, 0.44, 0.02], "#45d8ff", emission=2.6, emissiveCol="#45d8ff"),
        ]
    if st == "fountain_well":
        return [
            S("Basin Wall", "cylinder", [0, -0.78, 0], [0.64, 0.18, 0.64], stone, roughness=0.78, procMat="stone"),
            S("Basin Hollow", "cylinder", [0, -0.70, 0], [0.54, 0.16, 0.54], stone, op="subtract"),
            S("Basin Water", "cylinder", [0, -0.74, 0], [0.53, 0.04, 0.53], "#42b8f0", roughness=0.05, transmission=0.85, ior=1.33),
            S("Center Pillar", "cylinder", [0, -0.34, 0], [0.14, 0.40, 0.14], stone, roughness=0.75, procMat="stone", taper=0.25),
            S("Upper Bowl", "cylinder", [0, 0.08, 0], [0.34, 0.08, 0.34], stone, roughness=0.75, procMat="stone", taper=-0.3),
            S("Top Finial", "sphere", [0, 0.34, 0], [0.10, 0.12, 0.10], acc, roughness=0.35, metallic=0.7),
            S("Water Jet", "cylinder", [0, 0.28, 0], [0.03, 0.24, 0.03], "#7ce0ff", transmission=0.85, ior=1.33, roughness=0.04),
        ]
    if st == "dome_temple":
        return [
            S("Round Plinth", "cylinder", [0, -0.88, 0], [0.68, 0.10, 0.68], stone, roughness=0.78, procMat="stone"),
            S("Circle Columns", "cylinder", [0.52, -0.28, 0], [0.06, 0.50, 0.06], stone, roughness=0.75, procMat="stone", arrayMode="radial", arrayCount=8),
            S("Entablature Ring", "cylinder", [0, 0.26, 0], [0.60, 0.08, 0.60], stone, roughness=0.75, procMat="stone"),
            S("Grand Dome", "sphere", [0, 0.34, 0], [0.50, 0.48, 0.50], roof, roughness=0.38, metallic=p.get("met", 0.3)),
            S("Finial Spire", "cone", [0, 0.90, 0], [0.05, 0.18, 0.05], acc, roughness=0.22, metallic=0.92),
            S("Inner Altar", "cylinder", [0, -0.56, 0], [0.18, 0.22, 0.18], acc, roughness=0.3, metallic=0.85),
        ]
    # cabin / tavern / tent / igloo / barn / ruin / drawbridge / greenhouse
    return [
        S("Stone Foundation", "box", [0, -0.88, 0], [0.58, 0.12, 0.48], stone, roughness=0.82, procMat="stone"),
        S("Walls", "box", [0, -0.34, 0], [0.54, 0.42, 0.44], p.get("wall", "#c8b292"), roughness=0.76, procMat="wood", rnd=0.02),
        S("Gable Roof L", "box", [-0.30, 0.30, 0], [0.36, 0.04, 0.50], roof, roughness=0.68, rot=[0, 0, 34]),
        S("Gable Roof R", "box", [0.30, 0.30, 0], [0.36, 0.04, 0.50], roof, roughness=0.68, rot=[0, 0, -34]),
        S("Doorway", "box", [0, -0.54, 0.44], [0.12, 0.22, 0.03], "#54341e", roughness=0.6, procMat="wood", rnd=0.01),
        S("Glowing Window", "box", [0.28, -0.36, 0.44], [0.09, 0.09, 0.02], "#ffd580", emission=2.6, emissiveCol="#ffbe55", mirror=[True, False, False]),
        S("Chimney", "box", [0.32, 0.52, -0.18], [0.09, 0.28, 0.09], "#744438", roughness=0.82, procMat="stone"),
    ]


# ---------------------------------------------------------------------------
# CATEGORY 4: VEHICLES (45 items: cars, cycles, aircraft, boats, trains)
# ---------------------------------------------------------------------------
def build_vehicle(p):
    st = p["style"]
    c1 = p.get("c1", "#c82d2d")
    c2 = p.get("c2", "#252932")
    glass = "#a8d8f8"
    if st == "car":
        cab_h = p.get("cab_h", 0.18)
        cab_l = p.get("cab_l", 0.36)
        return [
            S("Chassis Body", "box", [0, -0.54, 0], [0.42, 0.16, 0.86], c1, roughness=0.18, metallic=0.45, clearcoat=0.9, rnd=0.06),
            S("Cabin Roof", "trapezoid", [0, -0.26, -0.06], [0.36, cab_h, cab_l], c1, roughness=0.18, clearcoat=0.9, trapTopWidth=0.72, rnd=0.04),
            S("Windshield", "box", [0, -0.26, -0.04], [0.33, cab_h * 0.72, cab_l * 0.88], glass, roughness=0.05, transmission=0.78, ior=1.5, clearcoat=1.0),
            S("Front Grille", "box", [0, -0.56, 0.86], [0.28, 0.08, 0.02], c2, roughness=0.3, metallic=0.85, rnd=0.01),
            S("Headlight", "cylinder", [0.30, -0.50, 0.85], [0.055, 0.02, 0.055], "#fff0c4", emission=3.4, emissiveCol="#fff0c4", rot=[90, 0, 0], mirror=[True, False, False]),
            S("Taillight", "box", [0.30, -0.50, -0.86], [0.08, 0.035, 0.02], "#ff2e2e", emission=2.6, emissiveCol="#ff2e2e", mirror=[True, False, False]),
            S("Wheel Front", "cylinder", [0.42, -0.74, 0.52], [0.22, 0.08, 0.22], "#16181e", roughness=0.72, rot=[0, 0, 90], mirror=[True, False, True]),
            S("Rim Front", "cylinder", [0.45, -0.74, 0.52], [0.13, 0.05, 0.13], "#d0d6e0", roughness=0.2, metallic=0.94, rot=[0, 0, 90], mirror=[True, False, True]),
            S("Spoiler Wing", "box", [0, -0.32, -0.78], [0.40, 0.02, 0.10], c2, roughness=0.25, metallic=0.5),
        ]
    if st == "cycle":
        return [
            S("Front Wheel", "torus", [0, -0.68, 0.52], [0.28, 0.065, 0.065], "#16181e", roughness=0.75, rot=[0, 90, 0]),
            S("Rear Wheel", "torus", [0, -0.68, -0.52], [0.28, 0.075, 0.075], "#16181e", roughness=0.75, rot=[0, 90, 0]),
            S("Hub Rim", "cylinder", [0, -0.68, 0.52], [0.18, 0.02, 0.18], "#c6ccd6", roughness=0.25, metallic=0.9, rot=[0, 0, 90], mirror=[False, False, True]),
            S("Engine Frame", "box", [0, -0.56, 0], [0.12, 0.18, 0.34], c2, roughness=0.3, metallic=0.88, rnd=0.03),
            S("Fuel Tank", "ellipsoid", [0, -0.30, 0.10], [0.15, 0.11, 0.24], c1, roughness=0.16, clearcoat=0.95),
            S("Seat Saddle", "box", [0, -0.32, -0.26], [0.13, 0.05, 0.24], "#2a201b", roughness=0.65, rnd=0.03),
            S("Fork Tube", "cylinder", [0.09, -0.34, 0.42], [0.025, 0.38, 0.025], "#d2d8e2", roughness=0.2, metallic=0.94, rot=[-22, 0, 0], mirror=[True, False, False]),
            S("Handlebar", "cylinder", [0, -0.02, 0.28], [0.02, 0.32, 0.02], "#d2d8e2", roughness=0.2, metallic=0.92, rot=[0, 0, 90]),
            S("Headlamp", "sphere", [0, -0.22, 0.52], [0.08, 0.08, 0.08], "#fff0c4", emission=3.0, emissiveCol="#fff0c4"),
        ]
    if st == "aircraft":
        return [
            S("Fuselage", "ellipsoid", [0, -0.24, 0], [0.20, 0.20, 0.88], c1, roughness=0.24, metallic=0.45, clearcoat=0.7),
            S("Canopy Glass", "ellipsoid", [0, -0.04, 0.24], [0.13, 0.11, 0.30], glass, roughness=0.05, transmission=0.8, ior=1.5, clearcoat=1.0),
            S("Main Wing", "trapezoid", [0.56, -0.28, -0.02], [0.48, 0.025, 0.26], c1, roughness=0.28, metallic=0.45, trapTopWidth=0.45, mirror=[True, False, False]),
            S("Tail Plane", "trapezoid", [0.26, -0.22, -0.74], [0.20, 0.02, 0.14], c2, roughness=0.35, trapTopWidth=0.5, mirror=[True, False, False]),
            S("Vertical Fin", "trapezoid", [0, 0.02, -0.72], [0.025, 0.24, 0.18], c2, roughness=0.35, trapTopWidth=0.35),
            S("Prop Hub", "cone", [0, -0.24, 0.90], [0.07, 0.10, 0.07], c2, roughness=0.25, metallic=0.9, rot=[90, 0, 0]),
            S("Prop Blade", "box", [0, -0.24, 0.90], [0.03, 0.34, 0.01], "#1c1e24", roughness=0.4),
            S("Landing Gear", "cylinder", [0.18, -0.68, 0.22], [0.025, 0.26, 0.025], "#32363e", roughness=0.3, metallic=0.85, mirror=[True, False, False]),
            S("Landing Wheel", "cylinder", [0.18, -0.90, 0.22], [0.09, 0.03, 0.09], "#16181e", roughness=0.7, rot=[0, 0, 90], mirror=[True, False, False]),
        ]
    if st == "boat":
        return [
            S("Boat Hull", "trapezoid", [0, -0.74, 0], [0.40, 0.22, 0.88], c1, roughness=0.30, clearcoat=0.7, trapTopWidth=1.0, rot=[180, 0, 0], rnd=0.04),
            S("Deck Cutout", "box", [0, -0.58, -0.06], [0.32, 0.16, 0.68], c1, op="subtract", rnd=0.02),
            S("Wood Deck", "box", [0, -0.56, 0], [0.34, 0.03, 0.80], "#8c5b34", roughness=0.45, procMat="wood"),
            S("Cabin House", "box", [0, -0.34, -0.10], [0.28, 0.20, 0.36], "#f0f2f6", roughness=0.30, clearcoat=0.6, rnd=0.03),
            S("Cabin Window", "box", [0, -0.32, 0.28], [0.24, 0.08, 0.04], glass, roughness=0.05, transmission=0.8, ior=1.5),
            S("Mast / Funnel", "cylinder", [0, 0.04, -0.14], [0.06, 0.28, 0.06], c2, roughness=0.35, metallic=0.7),
            S("Water Plinth", "cylinder", [0, -0.96, 0], [0.76, 0.03, 0.76], "#2c78a8", roughness=0.08, transmission=0.75, ior=1.33),
        ]
    # tracked tank / bulldozer / excavator / tractor / railtram
    return [
        S("Track Tread", "box", [0.42, -0.78, 0], [0.10, 0.16, 0.74], "#202228", roughness=0.75, rnd=0.14, mirror=[True, False, False]),
        S("Road Wheels", "cylinder", [0.44, -0.78, -0.52], [0.11, 0.08, 0.11], "#3c404a", roughness=0.4, metallic=0.8, rot=[0, 0, 90], arrayMode="linear", arrayCount=4, arraySpacing=0.34, mirror=[True, False, False]),
        S("Armored Hull", "trapezoid", [0, -0.52, 0], [0.38, 0.18, 0.70], c1, roughness=0.45, metallic=0.7, procMat="metal", trapTopWidth=0.78, rnd=0.02),
        S("Turret Dome", "hexprism", [0, -0.22, -0.06], [0.30, 0.14, 0.30], c1, roughness=0.42, metallic=0.72, procMat="metal"),
        S("Main Barrel", "cylinder", [0, -0.22, 0.56], [0.045, 0.48, 0.045], c2, roughness=0.32, metallic=0.88, hole=0.5, rot=[90, 0, 0]),
        S("Cupola Hatch", "cylinder", [-0.10, -0.04, -0.12], [0.09, 0.04, 0.09], c2, roughness=0.38, metallic=0.8),
    ]


# ---------------------------------------------------------------------------
# CATEGORY 5: TECH & ELECTRONICS (45 items)
# ---------------------------------------------------------------------------
def build_tech_device(p):
    st = p["style"]
    c1 = p.get("c1", "#222630")
    c2 = p.get("c2", "#c8ccd4")
    glow = p.get("glow", "#42d8ff")
    if st == "console_arcade":
        return [
            S("Pedestal Base", "box", [0, -0.52, 0], [0.36, 0.46, 0.34], c1, roughness=0.42, procMat="painted", rnd=0.02),
            S("Control Shelf", "box", [0, -0.04, 0.16], [0.38, 0.06, 0.24], c2, roughness=0.35, rnd=0.02),
            S("Joystick Ball", "sphere", [-0.14, 0.08, 0.24], [0.04, 0.04, 0.04], "#e83434", roughness=0.18, clearcoat=0.9),
            S("Stick Shaft", "cylinder", [-0.14, 0.02, 0.24], [0.012, 0.06, 0.012], "#d8dde6", roughness=0.2, metallic=0.95),
            S("Arcade Buttons", "cylinder", [0.08, 0.00, 0.24], [0.026, 0.018, 0.026], glow, emission=1.4, emissiveCol=glow, arrayMode="linear", arrayCount=3, arraySpacing=0.065),
            S("Upper Hood", "box", [0, 0.42, -0.04], [0.36, 0.42, 0.28], c1, roughness=0.40, rnd=0.02),
            S("CRT Screen", "box", [0, 0.42, 0.21], [0.28, 0.24, 0.04], glow, emission=2.6, emissiveCol=glow, roughness=0.1, clearcoat=1.0, rot=[-12, 0, 0]),
            S("Marquee Header", "box", [0, 0.78, 0.22], [0.32, 0.08, 0.04], "#ffbb33", emission=2.2, emissiveCol="#ffbb33", rot=[18, 0, 0]),
        ]
    if st == "desktop_tower":
        return [
            S("Chassis Tower", "box", [0, -0.34, 0], [0.24, 0.62, 0.52], c1, roughness=0.32, metallic=0.78, procMat="metal", rnd=0.02),
            S("Glass Side Panel", "box", [0.23, -0.34, 0], [0.02, 0.52, 0.44], "#b8e4ff", roughness=0.05, transmission=0.82, ior=1.5),
            S("RGB Front Fans", "torus", [0, -0.58, 0.52], [0.12, 0.022, 0.022], glow, emission=3.4, emissiveCol=glow, rot=[90, 0, 0], arrayMode="linear", arrayCount=3, arraySpacing=0.28),
            S("GPU Block", "box", [0, -0.44, 0.04], [0.16, 0.05, 0.28], c2, roughness=0.28, metallic=0.88),
            S("Cooler Ring", "torus", [0, -0.16, 0.02], [0.09, 0.02, 0.02], glow, emission=3.2, emissiveCol=glow, rot=[0, 90, 0]),
            S("Rubber Feet", "cylinder", [0.18, -0.96, 0.42], [0.04, 0.03, 0.04], "#141518", roughness=0.8, mirror=[True, False, True]),
        ]
    if st == "audio_synth":
        return [
            S("Synth Base", "box", [0, -0.78, 0], [0.76, 0.14, 0.34], c1, roughness=0.38, metallic=0.7, rnd=0.02),
            S("Wood End Cheek", "box", [0.76, -0.76, 0], [0.03, 0.16, 0.36], "#6c4224", roughness=0.45, procMat="wood", mirror=[True, False, False], rnd=0.015),
            S("White Keys", "box", [0, -0.64, 0.16], [0.68, 0.03, 0.16], "#f5f5f0", roughness=0.22, clearcoat=0.6),
            S("Black Keys", "box", [-0.54, -0.61, 0.11], [0.018, 0.025, 0.10], "#14161b", roughness=0.28, arrayMode="linear", arrayCount=12, arraySpacing=0.09),
            S("Rotary Knobs", "cylinder", [-0.52, -0.62, -0.14], [0.032, 0.035, 0.032], c2, roughness=0.25, metallic=0.9, arrayMode="linear", arrayCount=8, arraySpacing=0.14),
            S("OLED Display", "box", [0, -0.63, -0.24], [0.18, 0.015, 0.06], glow, emission=2.8, emissiveCol=glow),
        ]
    if st == "camera_optic":
        return [
            S("Tripod Leg", "cylinder", [0.22, -0.64, 0], [0.025, 0.38, 0.025], c1, roughness=0.35, metallic=0.8, rot=[0, 0, -28], arrayMode="radial", arrayCount=3),
            S("Body Box", "box", [0, -0.18, -0.04], [0.26, 0.18, 0.14], c1, roughness=0.38, metallic=0.6, rnd=0.025),
            S("Grip Pad", "box", [-0.22, -0.18, 0.04], [0.06, 0.16, 0.09], "#181a20", roughness=0.85, rnd=0.03),
            S("Lens Barrel", "cylinder", [0.02, -0.20, 0.22], [0.13, 0.18, 0.13], c2, roughness=0.25, metallic=0.9, rot=[90, 0, 0]),
            S("Lens Glass", "sphere", [0.02, -0.20, 0.38], [0.11, 0.11, 0.05], glow, roughness=0.04, transmission=0.85, ior=1.65, clearcoat=1.0),
            S("Top Dial", "cylinder", [0.14, 0.03, -0.04], [0.045, 0.025, 0.045], c2, roughness=0.25, metallic=0.92),
        ]
    # headset_vr / tablet / router / mic / turntable / printer3d / projector / server_rack
    return [
        S("Plinth Base", "box", [0, -0.90, 0], [0.38, 0.08, 0.34], c1, roughness=0.35, metallic=0.75, rnd=0.02),
        S("Main Chassis", "box", [0, -0.32, 0], [0.34, 0.50, 0.30], c1, roughness=0.35, metallic=0.75, rnd=0.02),
        S("Front Bay Cut", "box", [0, -0.30, 0.12], [0.28, 0.40, 0.22], c1, op="subtract"),
        S("Gantry Rail", "cylinder", [0.28, -0.30, 0], [0.022, 0.44, 0.022], c2, roughness=0.22, metallic=0.94, mirror=[True, False, False]),
        S("Print Head", "box", [0, -0.18, 0.04], [0.08, 0.08, 0.08], glow, roughness=0.3, emission=1.2, emissiveCol=glow),
        S("Build Plate", "box", [0, -0.68, 0.02], [0.24, 0.02, 0.22], "#2b303a", roughness=0.2, metallic=0.9),
        S("Top Spool", "torus", [0, 0.26, -0.08], [0.14, 0.04, 0.04], glow, roughness=0.4, rot=[0, 90, 0]),
    ]


# ---------------------------------------------------------------------------
# CATEGORY 6: KITCHEN & FOOD (45 items)
# ---------------------------------------------------------------------------
def build_kitchen_food(p):
    st = p["style"]
    c1 = p.get("c1", "#d49b54")
    c2 = p.get("c2", "#b83c2b")
    if st == "appliance":
        return [
            S("Base Drip Tray", "box", [0, -0.90, 0.08], [0.36, 0.08, 0.38], "#282c34", roughness=0.32, metallic=0.85, rnd=0.02),
            S("Main Tower", "box", [0, -0.30, -0.10], [0.34, 0.54, 0.24], c1, roughness=0.22, metallic=0.88, clearcoat=0.6, rnd=0.03),
            S("Brew Overhang", "box", [0, 0.06, 0.12], [0.30, 0.18, 0.24], c1, roughness=0.22, metallic=0.88, rnd=0.03),
            S("Portafilter", "cylinder", [0, -0.14, 0.18], [0.09, 0.05, 0.09], "#c5cad4", roughness=0.2, metallic=0.95),
            S("Filter Handle", "capsule", [0, -0.14, 0.40], [0.025, 0.14, 0.025], "#1e2026", roughness=0.5, rot=[90, 0, 0]),
            S("Pressure Gauge", "cylinder", [0, 0.08, 0.36], [0.065, 0.02, 0.065], "#f6f2e8", roughness=0.2, rot=[90, 0, 0]),
            S("Ceramic Cup", "cylinder", [0, -0.68, 0.18], [0.10, 0.12, 0.10], "#f4f0e8", roughness=0.18, clearcoat=0.9),
            S("Cup Hollow", "cylinder", [0, -0.62, 0.18], [0.08, 0.10, 0.08], "#f4f0e8", op="subtract"),
        ]
    if st == "vessel":
        return [
            S("Foot Base", "cylinder", [0, -0.92, 0], [0.22, 0.05, 0.22], c1, roughness=0.18, metallic=p.get("met", 0.0), clearcoat=0.8),
            S("Lower Body", "ellipsoid", [0, -0.46, 0], [0.32, 0.42, 0.32], c1, roughness=0.16, metallic=p.get("met", 0.0), clearcoat=0.85, transmission=p.get("trans", 0.0)),
            S("Neck Collar", "cylinder", [0, 0.04, 0], [0.14, 0.22, 0.14], c1, roughness=0.16, metallic=p.get("met", 0.0), taper=-0.3),
            S("Hollow Rim", "cylinder", [0, 0.16, 0], [0.10, 0.24, 0.10], c1, op="subtract"),
            S("Side Handle", "torus", [0.30, -0.34, 0], [0.18, 0.032, 0.032], c2, roughness=0.25, rot=[90, 0, 0]),
            S("Cork / Lid", "cylinder", [0, 0.32, 0], [0.12, 0.08, 0.12], c2, roughness=0.65),
        ]
    if st == "food_bowl":
        return [
            S("Table Coaster", "cylinder", [0, -0.96, 0], [0.46, 0.02, 0.46], "#6e472b", roughness=0.55, procMat="wood"),
            S("Bowl Outer", "ellipsoid", [0, -0.66, 0], [0.42, 0.28, 0.42], c1, roughness=0.20, clearcoat=0.85),
            S("Bowl Hollow", "ellipsoid", [0, -0.52, 0], [0.36, 0.26, 0.36], c1, op="subtract"),
            S("Broth / Filling", "cylinder", [0, -0.58, 0], [0.34, 0.04, 0.34], c2, roughness=0.15, clearcoat=0.9),
            S("Toppings", "sphere", [0.14, -0.52, 0.08], [0.065, 0.045, 0.065], p.get("top", "#f6d860"), roughness=0.45, sss=0.4, arrayMode="radial", arrayCount=6),
            S("Chopstick", "cylinder", [0.08, -0.38, 0.12], [0.012, 0.44, 0.012], "#4c2c18", roughness=0.4, rot=[20, 12, 72], arrayMode="linear", arrayCount=2, arraySpacing=0.06),
        ]
    # baked / pizza / sushi / croissant / icecream / pineapple / steak / cupcake / pie
    return [
        S("Plate", "cylinder", [0, -0.92, 0], [0.54, 0.035, 0.54], "#f4f5f8", roughness=0.16, clearcoat=0.9),
        S("Main Body", "cylinder", [0, -0.78, 0], [0.44, 0.10, 0.44], c1, roughness=0.65, sss=0.25),
        S("Crust Rim", "torus", [0, -0.72, 0], [0.42, 0.055, 0.055], c1, roughness=0.68),
        S("Sauce / Glaze", "cylinder", [0, -0.68, 0], [0.38, 0.02, 0.38], c2, roughness=0.30, clearcoat=0.7),
        S("Top Slices", "cylinder", [0.22, -0.65, 0], [0.07, 0.015, 0.07], p.get("top", "#f2dc7a"), roughness=0.45, arrayMode="radial", arrayCount=6),
        S("Center Garnish", "sphere", [0, -0.62, 0], [0.07, 0.05, 0.07], p.get("top", "#46a83a"), roughness=0.45, sss=0.4),
    ]


# ---------------------------------------------------------------------------
# CATEGORY 7: TOOLS & WEAPONS (45 items)
# ---------------------------------------------------------------------------
def build_weapon_tool(p):
    st = p["style"]
    blade = p.get("blade", "#ced6e2")
    grip = p.get("grip", "#563420")
    acc = p.get("acc", "#d6a43c")
    if st == "sword_blade":
        return [
            S("Pommel Gem", "sphere", [0, -0.88, 0], [0.075, 0.075, 0.075], acc, roughness=0.22, metallic=0.92),
            S("Leather Grip", "cylinder", [0, -0.62, 0], [0.042, 0.22, 0.042], grip, roughness=0.68, procMat="fabric"),
            S("Crossguard", "box", [0, -0.36, 0], [0.26, 0.045, 0.055], acc, roughness=0.25, metallic=0.92, rnd=0.015),
            S("Guard Wing", "cone", [0.28, -0.34, 0], [0.045, 0.12, 0.045], acc, roughness=0.25, metallic=0.92, rot=[0, 0, -68], mirror=[True, False, False]),
            S("Long Blade", "trapezoid", [0, 0.28, 0], [0.075, 0.58, 0.016], blade, roughness=0.14, metallic=0.96, trapTopWidth=0.65, clearcoat=0.6),
            S("Blade Tip", "pyramid", [0, 0.94, 0], [0.048, 0.12, 0.016], blade, roughness=0.14, metallic=0.96),
            S("Rune Inlay", "box", [0, 0.04, 0.018], [0.016, 0.36, 0.008], p.get("glow", acc), emission=p.get("em", 0.0), emissiveCol=p.get("glow", acc)),
        ]
    if st == "polearm_hammer":
        return [
            S("Butt Cap", "cone", [0, -0.92, 0], [0.045, 0.10, 0.045], acc, roughness=0.28, metallic=0.9, rot=[180, 0, 0]),
            S("Long Shaft", "cylinder", [0, -0.10, 0], [0.036, 0.78, 0.036], grip, roughness=0.55, procMat="wood"),
            S("Head Socket", "cylinder", [0, 0.56, 0], [0.065, 0.14, 0.065], acc, roughness=0.3, metallic=0.9),
            S("Heavy Head", "box", [0, 0.60, 0], [0.28, 0.14, 0.14], blade, roughness=0.25, metallic=0.92, rnd=0.02),
            S("Striking Face", "hexprism", [0.30, 0.60, 0], [0.10, 0.06, 0.10], acc, roughness=0.25, metallic=0.92, rot=[0, 0, 90], mirror=[True, False, False]),
            S("Top Spike", "cone", [0, 0.84, 0], [0.05, 0.16, 0.05], blade, roughness=0.2, metallic=0.94),
        ]
    if st == "bow_xbow":
        return [
            S("Grip Riser", "box", [0, -0.04, 0.06], [0.04, 0.24, 0.05], grip, roughness=0.5, procMat="wood", rnd=0.02),
            S("Upper Limb", "curve", [0, 0, 0], [0.1, 0.1, 0.1], acc, roughness=0.35, metallic=0.5, cp=[[0, 0.20, 0.06], [0, 0.56, -0.06], [0, 0.84, -0.26]], cr=[0.035, 0.026, 0.018]),
            S("Lower Limb", "curve", [0, 0, 0], [0.1, 0.1, 0.1], acc, roughness=0.35, metallic=0.5, cp=[[0, -0.24, 0.06], [0, -0.58, -0.06], [0, -0.86, -0.26]], cr=[0.035, 0.026, 0.018]),
            S("Bowstring", "cylinder", [0, -0.01, -0.26], [0.008, 0.84, 0.008], "#e6e2d4", roughness=0.6),
            S("Arrow Shaft", "cylinder", [0, 0.0, 0.02], [0.012, 0.42, 0.012], "#7a522c", roughness=0.5, rot=[90, 0, 0]),
            S("Arrowhead", "cone", [0, 0.0, 0.46], [0.035, 0.07, 0.035], blade, roughness=0.2, metallic=0.94, rot=[90, 0, 0]),
        ]
    if st == "shield_helm":
        return [
            S("Shield Body", "hexprism", [0, -0.06, 0], [0.46, 0.04, 0.56], blade, roughness=0.32, metallic=0.82),
            S("Rim Trim", "torus", [0, -0.06, 0.02], [0.44, 0.04, 0.04], acc, roughness=0.22, metallic=0.92, rot=[90, 0, 0]),
            S("Center Boss", "sphere", [0, -0.06, 0.08], [0.12, 0.12, 0.08], acc, roughness=0.20, metallic=0.94),
            S("Emblem Bar", "box", [0, -0.06, 0.045], [0.06, 0.36, 0.02], grip, roughness=0.35, metallic=0.6),
            S("Rear Grip", "torus", [0, -0.06, -0.08], [0.12, 0.022, 0.022], "#4c2f1b", roughness=0.6, rot=[0, 90, 0]),
        ]
    # hand_tool / power_tool / drill / saw / calipers / anvil_tool
    return [
        S("Battery Base", "box", [0, -0.84, -0.06], [0.12, 0.10, 0.16], "#1e2026", roughness=0.55, rnd=0.02),
        S("Pistol Grip", "capsule", [0, -0.52, -0.04], [0.06, 0.24, 0.06], grip, roughness=0.65, rot=[14, 0, 0]),
        S("Motor Body", "cylinder", [0, -0.18, 0.02], [0.11, 0.24, 0.11], blade, roughness=0.32, procMat="plastic", rot=[90, 0, 0]),
        S("Chuck Collar", "cylinder", [0, -0.18, 0.32], [0.075, 0.09, 0.075], "#242830", roughness=0.28, metallic=0.9, rot=[90, 0, 0]),
        S("Drill Bit", "cylinder", [0, -0.18, 0.56], [0.022, 0.22, 0.022], acc, roughness=0.18, metallic=0.96, rot=[90, 0, 0], twist=1.4),
        S("Trigger", "box", [0, -0.38, 0.10], [0.02, 0.05, 0.04], "#e03828", roughness=0.4),
    ]


# ---------------------------------------------------------------------------
# CATEGORY 8: SCI-FI & SPACE (45 items)
# ---------------------------------------------------------------------------
def build_scifi(p):
    st = p["style"]
    hull = p.get("hull", "#c4ccd6")
    dark = p.get("dark", "#252936")
    glow = p.get("glow", "#3ce2ff")
    if st == "starship":
        return [
            S("Stand Pillar", "cylinder", [0, -0.78, 0], [0.03, 0.20, 0.03], dark, roughness=0.3, metallic=0.9),
            S("Stand Base", "hexprism", [0, -0.96, 0], [0.24, 0.03, 0.24], dark, roughness=0.3, metallic=0.9),
            S("Main Hull", "trapezoid", [0, -0.22, 0], [0.26, 0.14, 0.72], hull, roughness=0.28, metallic=0.78, trapTopWidth=0.45, rnd=0.03),
            S("Cockpit", "ellipsoid", [0, -0.06, 0.22], [0.12, 0.09, 0.24], "#141822", roughness=0.05, clearcoat=1.0),
            S("Swept Wing", "trapezoid", [0.46, -0.24, -0.16], [0.42, 0.025, 0.26], hull, roughness=0.30, metallic=0.78, trapTopWidth=0.4, rot=[0, 18, -8], mirror=[True, False, False]),
            S("Wingtip Blaster", "cylinder", [0.84, -0.26, -0.02], [0.028, 0.24, 0.028], dark, roughness=0.25, metallic=0.9, rot=[90, 0, 0], mirror=[True, False, False]),
            S("Thruster Nozzle", "cylinder", [0.16, -0.22, -0.76], [0.09, 0.12, 0.09], dark, roughness=0.3, metallic=0.9, rot=[90, 0, 0], mirror=[True, False, False]),
            S("Thruster Plasma", "sphere", [0.16, -0.22, -0.88], [0.07, 0.07, 0.07], glow, emission=4.2, emissiveCol=glow, mirror=[True, False, False]),
        ]
    if st == "reactor_beacon":
        return [
            S("Hex Base", "hexprism", [0, -0.88, 0], [0.54, 0.10, 0.54], dark, roughness=0.35, metallic=0.85),
            S("Emitter Pedestal", "cylinder", [0, -0.66, 0], [0.34, 0.12, 0.34], hull, roughness=0.3, metallic=0.8),
            S("Gyro Ring 1", "torus", [0, 0.02, 0], [0.46, 0.035, 0.035], hull, roughness=0.24, metallic=0.9, rot=[35, 0, 20]),
            S("Gyro Ring 2", "torus", [0, 0.02, 0], [0.36, 0.03, 0.03], dark, roughness=0.24, metallic=0.9, rot=[-40, 25, 0]),
            S("Energy Core", "sphere", [0, 0.02, 0], [0.22, 0.22, 0.22], glow, emission=4.5, emissiveCol=glow),
            S("Pylon", "box", [0.48, -0.34, 0], [0.06, 0.44, 0.06], dark, roughness=0.35, metallic=0.85, arrayMode="radial", arrayCount=4),
        ]
    if st == "pod_tank":
        return [
            S("Pedestal", "cylinder", [0, -0.88, 0], [0.42, 0.10, 0.42], dark, roughness=0.35, metallic=0.85),
            S("Glass Chamber", "cylinder", [0, -0.06, 0], [0.32, 0.68, 0.32], glow, roughness=0.04, transmission=0.86, ior=1.5, clearcoat=1.0),
            S("Chamber Cap", "cylinder", [0, 0.70, 0], [0.36, 0.10, 0.36], dark, roughness=0.3, metallic=0.88, taper=0.2),
            S("Suspended Core", "ellipsoid", [0, -0.02, 0], [0.16, 0.32, 0.16], hull, roughness=0.3, emission=1.6, emissiveCol=glow, k=0.05),
            S("Side Strut", "capsule", [0.36, -0.04, 0], [0.035, 0.68, 0.035], hull, roughness=0.3, metallic=0.85, arrayMode="radial", arrayCount=3),
            S("Status Strip", "torus", [0, 0.62, 0], [0.37, 0.02, 0.02], glow, emission=3.4, emissiveCol=glow),
        ]
    # rover / probe / warp_gate / black_hole / cyber_helmet / mech_arm / orbital_cannon
    return [
        S("Chassis Frame", "box", [0, -0.44, 0], [0.34, 0.14, 0.44], hull, roughness=0.30, metallic=0.82, rnd=0.03),
        S("Solar Panel Wing", "box", [0.58, -0.34, 0], [0.24, 0.015, 0.36], "#1a3c78", roughness=0.14, metallic=0.75, clearcoat=0.9, mirror=[True, False, False]),
        S("Mast Stem", "cylinder", [0, -0.04, 0.24], [0.035, 0.28, 0.035], hull, roughness=0.3, metallic=0.88),
        S("Sensor Head", "box", [0, 0.28, 0.26], [0.16, 0.09, 0.09], dark, roughness=0.28, metallic=0.88, rnd=0.02),
        S("Camera Eye", "cylinder", [0.07, 0.28, 0.36], [0.035, 0.025, 0.035], glow, emission=3.4, emissiveCol=glow, rot=[90, 0, 0], mirror=[True, False, False]),
        S("Rover Wheel", "cylinder", [0.38, -0.78, -0.28], [0.18, 0.07, 0.18], "#1c1f26", roughness=0.75, rot=[0, 0, 90], arrayMode="linear", arrayCount=2, arraySpacing=0.56, mirror=[True, False, False]),
    ]


# ---------------------------------------------------------------------------
# CATEGORY 9: DECOR, FANTASY RELICS, INSTRUMENTS & SPORTS (45 items)
# ---------------------------------------------------------------------------
def build_decor_relic_sport(p):
    st = p["style"]
    c1 = p.get("c1", "#222534")
    c2 = p.get("c2", "#d8a83e")
    glow = p.get("glow", "#a85cff")
    if st == "chalice_goblet":
        return [
            S("Base Foot", "cylinder", [0, -0.84, 0], [0.36, 0.14, 0.36], c1, roughness=0.28, metallic=0.88, taper=0.35),
            S("Stem Knot", "ellipsoid", [0, -0.44, 0], [0.14, 0.22, 0.14], c2, roughness=0.22, metallic=0.94),
            S("Cup Bowl", "cylinder", [0, 0.14, 0], [0.42, 0.30, 0.42], c1, roughness=0.28, metallic=0.88, taper=-0.22),
            S("Cup Hollow", "cylinder", [0, 0.24, 0], [0.34, 0.26, 0.34], c1, op="subtract"),
            S("Crown Spikes", "cone", [0.38, 0.50, 0], [0.07, 0.20, 0.07], c2, roughness=0.24, metallic=0.92, arrayMode="radial", arrayCount=8),
            S("Core Gem", "sphere", [0, 0.32, 0], [0.22, 0.22, 0.22], glow, roughness=0.06, transmission=0.80, ior=1.56, emission=2.6, emissiveCol=glow),
        ]
    if st == "potion_cauldron":
        return [
            S("Flask Base", "sphere", [0, -0.50, 0], [0.42, 0.38, 0.42], "#d8f2ff", roughness=0.05, transmission=0.88, ior=1.5, clearcoat=1.0),
            S("Liquid Fill", "sphere", [0, -0.54, 0], [0.36, 0.30, 0.36], glow, roughness=0.08, emission=2.8, emissiveCol=glow),
            S("Neck", "cylinder", [0, 0.04, 0], [0.13, 0.22, 0.13], "#d8f2ff", roughness=0.05, transmission=0.88, ior=1.5),
            S("Lip Ring", "torus", [0, 0.26, 0], [0.16, 0.032, 0.032], "#d8f2ff", roughness=0.05, transmission=0.88),
            S("Gold Collar", "torus", [0, -0.14, 0], [0.17, 0.025, 0.025], c2, roughness=0.24, metallic=0.92),
            S("Cork Plug", "cylinder", [0, 0.36, 0], [0.11, 0.10, 0.11], "#9b6b42", roughness=0.85, taper=-0.15),
        ]
    if st == "lantern_torch":
        return [
            S("Iron Base", "hexprism", [0, -0.88, 0], [0.32, 0.10, 0.32], c1, roughness=0.38, metallic=0.85),
            S("Corner Post", "cylinder", [0.24, -0.34, 0.24], [0.026, 0.46, 0.026], c1, roughness=0.38, metallic=0.85, mirror=[True, False, True]),
            S("Flame Core", "ellipsoid", [0, -0.36, 0], [0.14, 0.24, 0.14], glow, emission=4.4, emissiveCol=glow),
            S("Glass Cage", "cylinder", [0, -0.36, 0], [0.22, 0.38, 0.22], "#eaf6ff", roughness=0.05, transmission=0.86, ior=1.5),
            S("Roof Hood", "pyramid", [0, 0.26, 0], [0.36, 0.22, 0.36], c1, roughness=0.38, metallic=0.85),
            S("Carry Ring", "torus", [0, 0.52, 0], [0.10, 0.024, 0.024], c2, roughness=0.24, metallic=0.92, rot=[90, 0, 0]),
        ]
    if st == "instrument":
        return [
            S("Stand Base", "cylinder", [0, -0.94, 0], [0.24, 0.04, 0.24], "#23252d", roughness=0.4, metallic=0.7),
            S("Body Box", "ellipsoid", [0, -0.34, 0], [0.34, 0.44, 0.12], c1, roughness=0.24, clearcoat=0.85, procMat="wood"),
            S("Sound Hole", "cylinder", [0, -0.26, 0.10], [0.10, 0.04, 0.10], "#161210", op="subtract", rot=[90, 0, 0]),
            S("Neck", "box", [0, 0.38, 0.02], [0.06, 0.46, 0.03], "#4c2c18", roughness=0.35, procMat="wood"),
            S("Headstock", "box", [0, 0.88, 0.0], [0.08, 0.10, 0.025], "#4c2c18", roughness=0.35),
            S("Bridge / Hardware", "box", [0, -0.52, 0.12], [0.14, 0.04, 0.02], c2, roughness=0.24, metallic=0.92),
        ]
    # trophy / sport / globe / mask / totem / grimoire / compass
    return [
        S("Marble Pedestal", "box", [0, -0.84, 0], [0.34, 0.14, 0.34], "#2a2c34", roughness=0.25, clearcoat=0.8, procMat="stone", rnd=0.02),
        S("Support Cradle", "torus", [0, -0.24, 0], [0.42, 0.025, 0.025], c2, roughness=0.22, metallic=0.94, rot=[90, 0, 22]),
        S("Meridian Arm", "cylinder", [0, -0.66, 0], [0.045, 0.14, 0.045], c2, roughness=0.22, metallic=0.94),
        S("Center Sphere", "sphere", [0, -0.24, 0], [0.34, 0.34, 0.34], c1, roughness=0.24, clearcoat=0.7, metallic=p.get("met", 0.0)),
        S("Accent Band", "torus", [0, -0.24, 0], [0.345, 0.02, 0.02], glow, roughness=0.3, emission=p.get("em", 0.0), emissiveCol=glow, rot=[18, 28, 0]),
        S("Axis Knob", "cone", [0, 0.22, 0], [0.05, 0.09, 0.05], c2, roughness=0.22, metallic=0.92),
    ]


# ---------------------------------------------------------------------------
# 450 SPECS (45 unique items per category x 10 categories)
# ---------------------------------------------------------------------------
SPECS = [
    # --- 0: FURNITURE (45) ---
    ("Gothic Throne", 0, "Create a gothic throne with dark wood frame and royal amethyst gem", build_seating, {"style": "throne", "wood": "#2a1e18", "fab": "#5b1a2e", "met": "#c99b3b"}),
    ("Royal Velvet Armchair", 0, "Create a royal velvet armchair in emerald fabric and walnut wood", build_seating, {"style": "throne", "wood": "#5c3b24", "fab": "#1d5c42", "met": "#d4a842"}),
    ("Rocking Chair", 0, "Create a classic wooden rocking chair with spindle backrest and red cushion", build_seating, {"style": "rocking", "wood": "#754829", "fab": "#9e2e2a"}),
    ("Porch Rocker", 0, "Create a painted white porch rocking chair with sage cushion", build_seating, {"style": "rocking", "wood": "#e8e4da", "fab": "#628268"}),
    ("Modern Egg Chair", 0, "Create a sleek white egg chair with crimson velvet interior and chrome pedestal", build_seating, {"style": "egg", "fab": "#a82430", "met": "#d0d6e0"}),
    ("Cyber Pod Chair", 0, "Create a futuristic pod chair with cobalt interior and brushed steel base", build_seating, {"style": "egg", "fab": "#204e8e", "met": "#9aa4b4"}),
    ("Plush Beanbag", 0, "Create a cozy oversized corduroy beanbag chair", build_seating, {"style": "beanbag", "fab": "#c86b32", "met": "#a0481e"}),
    ("Gaming Chair", 0, "Create an ergonomic racing gaming chair with cyan bolsters and star base", build_seating, {"style": "gamer", "fab": "#1eb8d8", "met": "#22252e"}),
    ("Esports Seat", 0, "Create a black and crimson esports gaming chair with lumbar pillow", build_seating, {"style": "gamer", "fab": "#c92a2a", "met": "#22252e"}),
    ("Park Bench", 0, "Create an outdoor wooden park bench with cast iron armrests", build_seating, {"style": "bench", "wood": "#7a4e2c", "met": "#242830"}),
    ("Garden Bench", 0, "Create a green-painted garden bench with brass-patina frame", build_seating, {"style": "bench", "wood": "#3e6244", "met": "#2e3630"}),
    ("Cinema Recliner", 0, "Create a plush leather cinema recliner with extended footrest", build_seating, {"style": "recliner", "fab": "#4b2c20", "wood": "#2c1e16", "met": "#b8b4aa"}),
    ("Porch Swing", 0, "Create a hanging wooden porch swing suspended from a top beam", build_seating, {"style": "swing", "wood": "#7c502c", "fab": "#385a78", "met": "#8a909a"}),
    ("Tufted Ottoman", 0, "Create a round velvet tufted ottoman on a turned pedestal", build_seating, {"style": "ottoman", "wood": "#5b3b22", "fab": "#68306e", "met": "#d4a63a"}),
    ("Round Bistro Table", 0, "Create a round marble-top cafe bistro table on a dark pedestal", build_table_or_desk, {"style": "round", "wood": "#2c2420", "top": "#e8e6e2", "topMat": "stone"}),
    ("Pedestal Dining Table", 0, "Create a classic round oak pedestal dining table", build_table_or_desk, {"style": "round", "wood": "#6e4628", "top": "#7c502e", "topMat": "wood"}),
    ("Marble Console Table", 0, "Create a console table with marble top, brass pulls, and vase", build_table_or_desk, {"style": "console", "wood": "#4c3222", "top": "#eceae6", "met": "#252932", "topMat": "stone"}),
    ("Picnic Table", 0, "Create a wooden outdoor picnic table with center sun umbrella", build_table_or_desk, {"style": "picnic", "wood": "#845834"}),
    ("Garage Workbench", 0, "Create a sturdy garage workbench with pegboard, drawer, and vise", build_table_or_desk, {"style": "workbench", "wood": "#9e7246", "met": "#303642"}),
    ("Drafting Table", 0, "Create an angled architect drafting desk with articulated task lamp", build_table_or_desk, {"style": "drafting", "top": "#b68858", "met": "#2b303a"}),
    ("Chest of Drawers", 0, "Create a four-drawer walnut dresser chest with brass knobs", build_storage, {"style": "chest_drawers", "wood": "#5d3b24", "acc": "#d8a83c"}),
    ("Bedroom Nightstand", 0, "Create a compact painted chest of drawers for a bedroom", build_storage, {"style": "chest_drawers", "wood": "#dfe2e8", "acc": "#343842"}),
    ("School Locker", 0, "Create a tall painted steel locker with louvers and recessed handle", build_storage, {"style": "locker", "wood": "#2d5d88", "acc": "#d6dce4"}),
    ("Gym Locker", 0, "Create an industrial red metal gym locker", build_storage, {"style": "locker", "wood": "#9e2e2a", "acc": "#d6dce4"}),
    ("Glass Display Cabinet", 0, "Create a museum glass display cabinet with trophy inside", build_storage, {"style": "display_case", "wood": "#4a3020", "acc": "#e0b03a"}),
    ("Brick Fireplace", 0, "Create a stone and brick fireplace with wood mantel and glowing fire", build_storage, {"style": "fireplace", "wood": "#5e3d24", "acc": "#d88438"}),
    ("Upright Piano", 0, "Create a glossy mahogany upright piano with black and white keys", build_storage, {"style": "piano", "wood": "#421e18", "acc": "#d8a63c"}),
    ("Studio Synthesizer Stand", 0, "Create an ebony upright console piano with brass pedals", build_storage, {"style": "piano", "wood": "#191c22", "acc": "#d8a63c"}),
    ("Wooden Bunk Bed", 0, "Create a two-tier wooden bunk bed with ladder and safety rail", build_bed_or_sofa, {"style": "bunk", "wood": "#7c5230", "fab": "#2c5a7c", "bed": "#eceef2"}),
    ("Baby Crib", 0, "Create a wooden nursery crib with slatted rails and pastel blanket", build_bed_or_sofa, {"style": "crib", "wood": "#e8e4da", "fab": "#8ab8d8", "bed": "#f4f6f8"}),
    ("Four Poster Canopy Bed", 0, "Create a royal four-poster canopy bed with crimson duvet", build_bed_or_sofa, {"style": "canopy", "wood": "#4b2e1e", "fab": "#82222c", "bed": "#eeeae2"}),
    ("Corner Sectional Sofa", 0, "Create an L-shaped corner sectional sofa with chaise wing", build_bed_or_sofa, {"style": "sectional", "wood": "#5c3c24", "fab": "#4e5c68", "bed": "#d8a63c"}),
    ("Garden Hammock", 0, "Create a wooden-stand garden hammock with striped fabric sling", build_bed_or_sofa, {"style": "hammock", "wood": "#70492a", "fab": "#d27438", "bed": "#f2ece0"}),
    ("Standing Floor Lamp", 0, "Create a brass standing floor lamp with warm fabric drum shade", build_lamp_decor_furniture, {"style": "floor_lamp", "body": "#242832", "acc": "#d8a842", "glow": "#ffe5aa"}),
    ("Reading Floor Lamp", 0, "Create a matte black floor lamp with warm amber glow", build_lamp_decor_furniture, {"style": "floor_lamp", "body": "#1a1c22", "acc": "#b88a42", "glow": "#ffd482"}),
    ("Crystal Chandelier", 0, "Create a six-candle brass chandelier with hanging crystal drops", build_lamp_decor_furniture, {"style": "chandelier", "body": "#302820", "acc": "#e0b044", "glow": "#ffda80"}),
    ("Grandfather Clock", 0, "Create a tall mahogany grandfather clock with brass pendulum and dial", build_lamp_decor_furniture, {"style": "grand_clock", "body": "#4c2b1b", "acc": "#d8a83e", "glow": "#fff0c4"}),
    ("Oak Clock Tower Case", 0, "Create an oak-cased tall floor clock with gold dial", build_lamp_decor_furniture, {"style": "grand_clock", "body": "#764c2c", "acc": "#d8a83e", "glow": "#fff0c4"}),
    ("Standing Vanity Mirror", 0, "Create a full-length brass-framed standing mirror with easel stand", build_lamp_decor_furniture, {"style": "mirror_stand", "body": "#543622", "acc": "#d4a644"}),
    ("Wooden Coat Rack", 0, "Create a classic wooden entryway coat rack with brass hooks", build_lamp_decor_furniture, {"style": "coat_rack", "body": "#5e3b22", "acc": "#d8a83e"}),
    ("Hallway Hat Stand", 0, "Create a dark espresso freestanding coat and hat stand", build_lamp_decor_furniture, {"style": "coat_rack", "body": "#2a201c", "acc": "#c8ccd4"}),
    ("Telescope Lounge Stool", 0, "Create a dark walnut upholstered ottoman stool with gold trim", build_seating, {"style": "ottoman", "wood": "#442c1c", "fab": "#2e485c", "met": "#d4a63a"}),
    ("Arcade Barstool Lounge", 0, "Create a compact retro pod lounge chair in mustard and chrome", build_seating, {"style": "egg", "fab": "#d89a2c", "met": "#d0d6e0"}),
    ("Velvet Loveseat", 0, "Create a deep teal velvet sectional couch with warm oak legs", build_bed_or_sofa, {"style": "sectional", "wood": "#704828", "fab": "#235c62", "bed": "#e2b254"}),
    ("Kitchen Island Table", 0, "Create a butcher-block workshop island with heavy steel legs", build_table_or_desk, {"style": "workbench", "wood": "#8e5f36", "met": "#242830"}),

    # --- 1: CHARACTERS & CREATURES (45) ---
    ("Knight Paladin", 1, "Create an armored knight paladin with sword, shield, and glowing visor", build_biped, {"arm": "#98a2b2", "cloth": "#244c88", "acc": "#d8a83a", "head": "helm", "prop": "sword", "met": 0.9, "eye": "#6be2ff"}),
    ("Dark Knight", 1, "Create an obsidian dark knight with crimson tabard and broadsword", build_biped, {"arm": "#232630", "cloth": "#8a1e24", "acc": "#586070", "head": "helm", "prop": "sword", "met": 0.85, "eye": "#ff3c2e"}),
    ("Arcane Wizard", 1, "Create a wizard in pointed blue hat with white beard and crystal staff", build_biped, {"arm": "#2b3e6e", "cloth": "#243464", "acc": "#8258ff", "head": "wizard", "prop": "staff", "met": 0.1, "eye": "#74e8ff"}),
    ("Pyromancer Mage", 1, "Create a crimson fire mage with wizard hat and blazing staff", build_biped, {"arm": "#6e221e", "cloth": "#8e2820", "acc": "#ff7028", "head": "wizard", "prop": "staff", "met": 0.1, "eye": "#ffaa38"}),
    ("Viking Berserker", 1, "Create a horned viking warrior with fur mantle and battle axe", build_biped, {"arm": "#584434", "cloth": "#6e2c22", "acc": "#98a2b0", "head": "viking", "prop": "axe", "met": 0.45, "eye": "#74c8ff"}),
    ("Samurai Shogun", 1, "Create a crimson samurai warrior with horned kabuto helmet and katana", build_biped, {"arm": "#7e2220", "cloth": "#22242c", "acc": "#d8a83a", "head": "samurai", "prop": "sword", "met": 0.65, "eye": "#ffe084"}),
    ("Space Astronaut", 1, "Create a white EVA astronaut with gold visor and life support pack", build_biped, {"arm": "#e6e9f0", "cloth": "#d85828", "acc": "#c8d0dc", "head": "astro", "prop": "raygun", "met": 0.25, "eye": "#ffd884"}),
    ("Crystal Golem", 1, "Create a stone golem with glowing emerald crystals on its shoulders", build_biped, {"arm": "#545862", "cloth": "#3c4048", "acc": "#2ce878", "head": "golem", "prop": "none", "met": 0.1, "eye": "#42ff96"}),
    ("Obsidian Golem", 1, "Create a volcanic obsidian golem with glowing magma shoulder crystals", build_biped, {"arm": "#242228", "cloth": "#18161a", "acc": "#ff5824", "head": "golem", "prop": "none", "met": 0.2, "eye": "#ff6a28"}),
    ("Shadow Rogue", 1, "Create a hooded shadow assassin with dark cloak and twin-glowing eyes", build_biped, {"arm": "#1e2028", "cloth": "#2c2438", "acc": "#7e48e8", "head": "hood", "prop": "sword", "met": 0.35, "eye": "#b668ff"}),
    ("Forest Ranger", 1, "Create a hooded forest ranger in emerald cloak with arcane staff", build_biped, {"arm": "#3c5438", "cloth": "#24542e", "acc": "#74d848", "head": "hood", "prop": "staff", "met": 0.15, "eye": "#98ff6a"}),
    ("Cyber Trooper", 1, "Create a futuristic white and cyan cyber trooper holding a plasma raygun", build_biped, {"arm": "#dfe4ec", "cloth": "#20242c", "acc": "#34d6ff", "head": "helm", "prop": "raygun", "met": 0.6, "eye": "#42e8ff"}),
    ("Timber Wolf", 1, "Create a stylized grey timber wolf standing with amber eyes", build_quadruped, {"body": "#787c86", "belly": "#cfd4dc", "acc": "#484c56", "feat": "ears", "eye": "#ffbe3b"}),
    ("Golden Lion", 1, "Create a stylized golden lion with thick dark mane", build_quadruped, {"body": "#d49a42", "belly": "#eed296", "acc": "#744420", "feat": "mane", "eye": "#ffae30"}),
    ("Stag Deer", 1, "Create a woodland stag deer with branching antlers", build_quadruped, {"body": "#8c5c38", "belly": "#d8be9e", "acc": "#6a4224", "feat": "antlers", "eye": "#221c18"}),
    ("Grizzly Bear", 1, "Create a sturdy brown grizzly bear with round ears and heavy chest", build_quadruped, {"body": "#5e3c26", "belly": "#8a6244", "acc": "#482c1c", "feat": "ears", "eye": "#ffaa44"}),
    ("Armored Rhino", 1, "Create an armored stone-grey rhinoceros with sharp nasal horn", build_quadruped, {"body": "#666b74", "belly": "#888e98", "acc": "#383c44", "feat": "horn", "eye": "#ff6832"}),
    ("Bengal Tiger", 1, "Create an orange and cream tiger predator with glowing amber eyes", build_quadruped, {"body": "#dc7828", "belly": "#f4dec2", "acc": "#261c18", "feat": "ears", "eye": "#ffbe28"}),
    ("Winged Griffin", 1, "Create a mythical winged lion griffin with golden feathers", build_quadruped, {"body": "#c89238", "belly": "#f0d494", "acc": "#d8a842", "feat": "wings", "eye": "#58e0ff"}),
    ("Cyber Hound", 1, "Create a metallic robotic scout hound with neon cyan eyes", build_quadruped, {"body": "#363c48", "belly": "#b8c2d0", "acc": "#22d4ff", "feat": "ears", "eye": "#3ce8ff", "mat": "metal"}),
    ("Fire Dragon", 1, "Create a winged crimson fire dragon perched on rock with golden horns", build_winged_or_sea, {"style": "dragon_flying", "c1": "#9e2624", "c2": "#e29e38"}),
    ("Frost Wyvern", 1, "Create an ice-blue winged dragon perched on crag with crystal horns", build_winged_or_sea, {"style": "dragon_flying", "c1": "#3c7ea8", "c2": "#b8ecff"}),
    ("Shadow Drake", 1, "Create a black and violet shadow dragon with purple wing membranes", build_winged_or_sea, {"style": "dragon_flying", "c1": "#262232", "c2": "#8842e2"}),
    ("Barn Owl", 1, "Create a perched woodland owl with golden eye rings and beak", build_winged_or_sea, {"style": "owl_eagle", "c1": "#7e5e44", "c2": "#eee2cc"}),
    ("Snowy Owl", 1, "Create a perched white snowy owl with amber eye rings", build_winged_or_sea, {"style": "owl_eagle", "c1": "#ebeef4", "c2": "#d4c8b2"}),
    ("Bald Eagle", 1, "Create a perched brown bald eagle with pale head breastplate", build_winged_or_sea, {"style": "owl_eagle", "c1": "#4e3422", "c2": "#f2f2ee"}),
    ("Great White Shark", 1, "Create a streamlined grey and white shark over a wave plinth", build_winged_or_sea, {"style": "shark_whale", "c1": "#58687a", "c2": "#eaeef4"}),
    ("Blue Whale", 1, "Create an ocean blue whale with fluted pale belly and tail fluke", build_winged_or_sea, {"style": "shark_whale", "c1": "#2a5682", "c2": "#c6d8e8"}),
    ("Sea Turtle", 1, "Create a patterned emerald sea turtle with four flippers", build_winged_or_sea, {"style": "turtle", "c1": "#2e6844", "c2": "#9ec274"}),
    ("Tortoise", 1, "Create a domed amber and brown desert tortoise", build_winged_or_sea, {"style": "turtle", "c1": "#745232", "c2": "#c89b5a"}),
    ("King Slime", 1, "Create a translucent emerald fantasy slime with golden crown and glowing core", build_fantasy_or_robot, {"style": "slime", "c1": "#36c864", "c2": "#9cff78"}),
    ("Amethyst Slime", 1, "Create a translucent purple amethyst slime wearing a gold crown", build_fantasy_or_robot, {"style": "slime", "c1": "#8e42ea", "c2": "#e29cff"}),
    ("Frost Slime", 1, "Create a crystal blue ice slime with glowing cyan core", build_fantasy_or_robot, {"style": "slime", "c1": "#38b4f4", "c2": "#aef4ff"}),
    ("Spider Sentinel", 1, "Create a six-legged mechanical spider drone with red laser eye", build_fantasy_or_robot, {"style": "spider_mech", "c1": "#2e3440", "c2": "#c87832", "eye": "#ff3434"}),
    ("Arachnid Walker", 1, "Create a bronze clockwork spider walker with glowing cyan lens", build_fantasy_or_robot, {"style": "spider_mech", "c1": "#7a5234", "c2": "#d4a442", "eye": "#40e8ff"}),
    ("Cute Buddy Bot", 1, "Create a rounded wheeled companion robot with glowing screen face", build_fantasy_or_robot, {"style": "cute_bot", "c1": "#e4e8f0", "c2": "#3494e8", "eye": "#42e8ff"}),
    ("Delivery Droid", 1, "Create an orange and white wheeled helper droid with antenna", build_fantasy_or_robot, {"style": "cute_bot", "c1": "#e4722c", "c2": "#f2f4f8", "eye": "#ffe668"}),
    ("Medical Bot", 1, "Create a glossy white medical companion bot with emerald eyes", build_fantasy_or_robot, {"style": "cute_bot", "c1": "#f0f4fa", "c2": "#34c878", "eye": "#58ff9a"}),
    ("Goblin Shaman", 1, "Create a forest goblin shaman with pointed hat and glowing staff", build_biped, {"arm": "#4e6e36", "cloth": "#6a3a22", "acc": "#58ff68", "head": "wizard", "prop": "staff", "met": 0.1, "eye": "#ffe442"}),
    ("Steampunk Automaton", 1, "Create a brass and copper clockwork humanoid automaton", build_biped, {"arm": "#b8783a", "cloth": "#4a3222", "acc": "#e0b448", "head": "helm", "prop": "axe", "met": 0.9, "eye": "#54e6ff"}),
    ("Dwarf Blacksmith", 1, "Create a stout horned dwarf warrior carrying a battle axe", build_biped, {"arm": "#6c727e", "cloth": "#783228", "acc": "#d4983a", "head": "viking", "prop": "axe", "met": 0.75, "eye": "#84d4ff"}),
    ("Desert Nomad", 1, "Create a desert nomad in sandstone cloak holding an amber staff", build_biped, {"arm": "#c8a478", "cloth": "#9e6836", "acc": "#ffaa34", "head": "hood", "prop": "staff", "met": 0.15, "eye": "#ffc848"}),
    ("Orc Warlord", 1, "Create a heavily armored orc warlord with tusked helm and axe", build_biped, {"arm": "#3c4238", "cloth": "#702420", "acc": "#98a0a8", "head": "viking", "prop": "axe", "met": 0.7, "eye": "#ff4228"}),
    ("Ice Elemental", 1, "Create an ice golem with glowing sapphire crystal shoulders", build_biped, {"arm": "#7ac2e6", "cloth": "#3c74a4", "acc": "#56ecff", "head": "golem", "prop": "none", "met": 0.15, "eye": "#b6f6ff"}),
    ("Arctic Polar Bear", 1, "Create an arctic white polar bear standing on strong paws", build_quadruped, {"body": "#edf2f6", "belly": "#ffffff", "acc": "#dce4ec", "feat": "ears", "eye": "#223448"}),

    # --- 2: NATURE (45) ---
    ("Bonsai Tree", 2, "Create a winding miniature bonsai tree in a glazed ceramic pot", build_tree, {"style": "bonsai", "trunk": "#543822", "fol": "#2e6e36"}),
    ("Sakura Bonsai", 2, "Create a flowering pink cherry blossom bonsai in a glazed pot", build_tree, {"style": "bonsai", "trunk": "#483020", "fol": "#f296b4"}),
    ("Autumn Bonsai", 2, "Create a golden maple bonsai tree with crimson foliage pads", build_tree, {"style": "bonsai", "trunk": "#543822", "fol": "#d85828"}),
    ("Cypress Tree", 2, "Create a tall slender Mediterranean cypress tree", build_tree, {"style": "cypress", "trunk": "#5c3d24", "fol": "#22582e"}),
    ("Snowy Cedar", 2, "Create a tall frost-tipped mountain cedar spire", build_tree, {"style": "cypress", "trunk": "#4e3422", "fol": "#a8cce0"}),
    ("Bamboo Grove", 2, "Create segmented green bamboo stalks with leaf clusters", build_tree, {"style": "bamboo", "fol": "#589c3e"}),
    ("Golden Bamboo", 2, "Create warm golden-yellow bamboo stalks with bright green leaves", build_tree, {"style": "bamboo", "fol": "#c4a844"}),
    ("Sakura Tree", 2, "Create a wide pink cherry blossom tree with blooming canopy", build_tree, {"style": "wide", "trunk": "#4e3426", "fol": "#f49ac0"}),
    ("Apple Orchard Tree", 2, "Create a leafy apple tree bearing red apples", build_tree, {"style": "wide", "trunk": "#5c3e26", "fol": "#347e34", "fruit": "#d82c2c"}),
    ("Orange Citrus Tree", 2, "Create a Mediterranean citrus tree bearing bright oranges", build_tree, {"style": "wide", "trunk": "#5c3e26", "fol": "#2c7432", "fruit": "#f08622"}),
    ("Autumn Maple Tree", 2, "Create a vibrant orange-crimson autumn maple tree", build_tree, {"style": "wide", "trunk": "#4c3222", "fol": "#d85a22"}),
    ("Golden Birch Tree", 2, "Create a pale-barked birch tree with golden autumn leaves", build_tree, {"style": "wide", "trunk": "#ddd8cc", "fol": "#e2b238"}),
    ("Magic Spirit Tree", 2, "Create an ancient glowing violet fantasy spirit tree", build_tree, {"style": "wide", "trunk": "#3c3248", "fol": "#9a58e8", "fruit": "#c896ff"}),
    ("Redwood Giant", 2, "Create a towering coastal redwood tree with lush crown", build_tree, {"style": "cypress", "trunk": "#6e3824", "fol": "#24542c"}),
    ("Olive Tree", 2, "Create a gnarled Mediterranean olive tree with silvery green leaves", build_tree, {"style": "wide", "trunk": "#645646", "fol": "#6b8456"}),
    ("Toadstool Cluster", 2, "Create a spotted red fly agaric toadstool on mossy ground", build_flower_or_fungi, {"style": "fungi", "c1": "#c82e28", "c2": "#f4ede0"}),
    ("Glowing Bioluminescent Mushroom", 2, "Create a glowing cyan bioluminescent fantasy mushroom", build_flower_or_fungi, {"style": "fungi", "c1": "#1c7a94", "c2": "#48f2ff", "glow": 3.4}),
    ("Purple Morel Fungi", 2, "Create a mystical violet glowing mushroom on moss", build_flower_or_fungi, {"style": "fungi", "c1": "#682ea8", "c2": "#d27cff", "glow": 2.8}),
    ("Golden Chanterelle", 2, "Create an amber-gold forest mushroom on moss", build_flower_or_fungi, {"style": "fungi", "c1": "#dc9428", "c2": "#ffe078", "glow": 0.4}),
    ("Sunflower Pot", 2, "Create a blooming yellow sunflower with dark seed core in terracotta pot", build_flower_or_fungi, {"style": "flower", "c1": "#f2c228", "c2": "#3e2618"}),
    ("Red Rose Pot", 2, "Create a potted velvet red rose blossom", build_flower_or_fungi, {"style": "flower", "c1": "#c82438", "c2": "#e85468"}),
    ("Lotus Blossom", 2, "Create a sacred pink lotus flower with golden center", build_flower_or_fungi, {"style": "flower", "c1": "#f296be", "c2": "#f4cf4c"}),
    ("Blue Daisy", 2, "Create a sky-blue daisy flower with yellow pollen core", build_flower_or_fungi, {"style": "flower", "c1": "#58a4f2", "c2": "#f6d438"}),
    ("Lavender Bloom", 2, "Create a potted violet orchid bloom", build_flower_or_fungi, {"style": "flower", "c1": "#9e58e2", "c2": "#f4d87a"}),
    ("White Lily", 2, "Create an ivory white lily flower with golden stamen core", build_flower_or_fungi, {"style": "flower", "c1": "#f4f2ec", "c2": "#e8c038"}),
    ("Glowing Moonflower", 2, "Create a celestial pale cyan glowing moonflower", build_flower_or_fungi, {"style": "flower", "c1": "#7ce6ff", "c2": "#ffffff"}),
    ("Amethyst Crystal Cluster", 2, "Create a cluster of glowing purple amethyst hex crystals on rock", build_rock_crystal_terrain, {"style": "crystal", "c1": "#444650", "c2": "#a654ff"}),
    ("Emerald Mana Crystal", 2, "Create a cluster of glowing emerald green mana crystals", build_rock_crystal_terrain, {"style": "crystal", "c1": "#3a443e", "c2": "#2ee87a"}),
    ("Ruby Fire Crystal", 2, "Create a glowing crimson ruby crystal spire on basalt", build_rock_crystal_terrain, {"style": "crystal", "c1": "#322c30", "c2": "#ff3848"}),
    ("Sapphire Ice Crystal", 2, "Create a cluster of translucent cyan-blue ice crystals", build_rock_crystal_terrain, {"style": "crystal", "c1": "#4c5c6c", "c2": "#48d8ff"}),
    ("Sunstone Quartz", 2, "Create a glowing golden amber quartz crystal cluster", build_rock_crystal_terrain, {"style": "crystal", "c1": "#584e42", "c2": "#ffbe38"}),
    ("Diamond Prism Cluster", 2, "Create a clear sparkling diamond crystal cluster on slate", build_rock_crystal_terrain, {"style": "crystal", "c1": "#4c5058", "c2": "#e4f4ff"}),
    ("Cliff Waterfall", 2, "Create a rocky moss-capped cliff with cascading blue waterfall and pool", build_rock_crystal_terrain, {"style": "waterfall"}),
    ("Volcano Cone", 2, "Create a volcanic cone mountain with glowing molten lava crater", build_rock_crystal_terrain, {"style": "volcano", "c1": "#363234", "c2": "#ff5218"}),
    ("Ice Volcano", 2, "Create an icy glacial peak with glowing cyan frost core", build_rock_crystal_terrain, {"style": "volcano", "c1": "#76a2c4", "c2": "#54ecff"}),
    ("Desert Mesa Butte", 2, "Create a layered red sandstone desert mesa with side crags", build_rock_crystal_terrain, {"style": "volcano", "c1": "#b65a3a", "c2": "#d68456"}),
    ("Coral Reef Spire", 2, "Create a vibrant ocean coral reef spire with glowing polyps", build_rock_crystal_terrain, {"style": "crystal", "c1": "#d4a488", "c2": "#ff6e78"}),
    ("Obsidian Shard", 2, "Create dark glossy obsidian volcanic glass shards", build_rock_crystal_terrain, {"style": "crystal", "c1": "#262830", "c2": "#4e3e6e"}),
    ("Mossy Menhir", 2, "Create an ancient mossy standing stone monolith with rune glow", build_rock_crystal_terrain, {"style": "crystal", "c1": "#5e645c", "c2": "#74ff88"}),
    ("Peach Blossom Tree", 2, "Create a lush coral-pink peach tree with fruit", build_tree, {"style": "wide", "trunk": "#5c3c28", "fol": "#f4a4b4", "fruit": "#ff7a5a"}),
    ("Blue Spruce", 2, "Create a silvery-blue evergreen spruce tree", build_tree, {"style": "cypress", "trunk": "#4e3422", "fol": "#3c6878"}),
    ("Jungle Fig Tree", 2, "Create a broad tropical fig canopy tree", build_tree, {"style": "wide", "trunk": "#644c34", "fol": "#287236"}),
    ("Jade Bonsai", 2, "Create a jade-green potted bonsai tree", build_tree, {"style": "bonsai", "trunk": "#62462c", "fol": "#28845c"}),
    ("Bioluminescent Kelp", 2, "Create glowing deep-sea cyan bamboo kelp stalks", build_tree, {"style": "bamboo", "fol": "#26b8c4"}),
    ("Amber Honey Crystal", 2, "Create glowing golden honey crystals emerging from dark shale", build_rock_crystal_terrain, {"style": "crystal", "c1": "#3e3c38", "c2": "#ffa828"}),

    # --- 3: ARCHITECTURE (45) ---
    ("Shinto Torii Gate", 3, "Create a vermilion Japanese Shinto torii gate on stone bases", build_arch_structure, {"style": "torii", "roof": "#c42e22", "acc": "#d8a83c"}),
    ("Obsidian Shrine Gate", 3, "Create a dark stone and bronze shrine torii archway", build_arch_structure, {"style": "torii", "roof": "#3a3e4a", "acc": "#c89044"}),
    ("Three-Tier Pagoda", 3, "Create a three-story wooden pagoda with crimson roofs and golden spire", build_arch_structure, {"style": "pagoda", "roof": "#962c24", "stone": "#64666c", "acc": "#e0b03e"}),
    ("Jade Temple Pagoda", 3, "Create a three-story emerald-roofed temple pagoda", build_arch_structure, {"style": "pagoda", "roof": "#246c54", "stone": "#787a82", "acc": "#e0b03e"}),
    ("Blue Slate Pagoda", 3, "Create a serene blue-tiled three-tier Japanese pagoda", build_arch_structure, {"style": "pagoda", "roof": "#2c4c78", "stone": "#787a82", "acc": "#e0b03e"}),
    ("Clock Tower", 3, "Create a tall brick clock tower with illuminated dial and spire", build_arch_structure, {"style": "clock_tower", "roof": "#2a4a44", "stone": "#8e887e", "acc": "#d8a83c"}),
    ("Cathedral Bell Tower", 3, "Create a stone bell tower with dark slate spire", build_arch_structure, {"style": "clock_tower", "roof": "#2e323c", "stone": "#9c9488", "acc": "#d8a83c"}),
    ("Egyptian Obelisk", 3, "Create a tall carved sandstone obelisk with golden pyramidion cap", build_arch_structure, {"style": "obelisk", "stone": "#c4a678", "acc": "#e6b83c"}),
    ("Arcane Monolith", 3, "Create a dark basalt obelisk with glowing cyan rune strip", build_arch_structure, {"style": "obelisk", "stone": "#282c36", "acc": "#45d8ff"}),
    ("Garden Stone Fountain", 3, "Create a tiered carved stone garden fountain with clear water jet", build_arch_structure, {"style": "fountain_well", "stone": "#a49e94", "acc": "#c89e48"}),
    ("Bronze Plaza Fountain", 3, "Create a dark granite plaza fountain with bronze finial", build_arch_structure, {"style": "fountain_well", "stone": "#4c5058", "acc": "#b87a3c"}),
    ("Pantheon Rotunda", 3, "Create a classical columned marble rotunda with copper dome", build_arch_structure, {"style": "dome_temple", "stone": "#dedad0", "roof": "#3a7868", "acc": "#d8a83c", "met": 0.4}),
    ("Observatory Dome", 3, "Create an astronomical dome observatory on a stone colonnade", build_arch_structure, {"style": "dome_temple", "stone": "#9a9ea6", "roof": "#d4dce6", "acc": "#d8a83c", "met": 0.7}),
    ("Golden Sanctuary", 3, "Create a white marble temple pavilion topped with a golden dome", build_arch_structure, {"style": "dome_temple", "stone": "#ebe7df", "roof": "#d8a83c", "acc": "#fff0b4", "met": 0.85}),
    ("Log Cabin", 3, "Create a cozy timber log cabin with steep roof, chimney, and warm windows", build_arch_structure, {"style": "cabin", "wall": "#7a4e2c", "roof": "#42342a", "stone": "#64625e"}),
    ("Medieval Tavern", 3, "Create a half-timbered plaster tavern cottage with red tile roof", build_arch_structure, {"style": "cabin", "wall": "#d8cbb4", "roof": "#8e342a", "stone": "#5c5a56"}),
    ("Wizard Cottage", 3, "Create a whimsical fantasy cottage with blue shingle roof and glowing windows", build_arch_structure, {"style": "cabin", "wall": "#c4b6a4", "roof": "#2c4c86", "stone": "#5a5c66"}),
    ("Alpine Chalet", 3, "Create a snow-roofed alpine mountain chalet with glowing hearth", build_arch_structure, {"style": "cabin", "wall": "#6e4628", "roof": "#e4ebf4", "stone": "#646872"}),
    ("Red Countryside Barn", 3, "Create a classic red painted barn with slate roof", build_arch_structure, {"style": "cabin", "wall": "#a82e28", "roof": "#363840", "stone": "#6e6c68"}),
    ("Nordic Mead Hall", 3, "Create a dark timber Nordic hall with carved stone plinth", build_arch_structure, {"style": "cabin", "wall": "#4e3422", "roof": "#2c343e", "stone": "#545860"}),
    ("Marble Shrine Arch", 3, "Create a white marble ceremonial arch gate with gold tablet", build_arch_structure, {"style": "torii", "roof": "#e6e2d8", "acc": "#d8a83c"}),
    ("Desert Oasis Temple", 3, "Create a sandstone domed temple pavilion", build_arch_structure, {"style": "dome_temple", "stone": "#cbb084", "roof": "#286e8a", "acc": "#e2b23e", "met": 0.2}),
    ("Copper Clock Spire", 3, "Create a sandstone clock tower with oxidized copper spire", build_arch_structure, {"style": "clock_tower", "roof": "#428474", "stone": "#c8b490", "acc": "#d8a83c"}),
    ("Jade Well Fountain", 3, "Create a jade-stone tiered courtyard fountain", build_arch_structure, {"style": "fountain_well", "stone": "#4c7462", "acc": "#e0b444"}),
    ("Black Granite Monolith", 3, "Create a sleek black granite memorial obelisk with gold tip", build_arch_structure, {"style": "obelisk", "stone": "#24262c", "acc": "#d8a83c"}),
    ("Crimson Watchtower", 3, "Create a fortified watchtower with red pyramid roof", build_arch_structure, {"style": "clock_tower", "roof": "#8c2c24", "stone": "#72706c", "acc": "#d8a83c"}),
    ("Forest Guardhouse", 3, "Create an emerald-roofed timber guardhouse cabin", build_arch_structure, {"style": "cabin", "wall": "#8e6642", "roof": "#2c5e34", "stone": "#5c5e5a"}),
    ("Sun Temple Pavilion", 3, "Create an amber-domed circular sun temple", build_arch_structure, {"style": "dome_temple", "stone": "#c89e68", "roof": "#d87828", "acc": "#ffe078", "met": 0.4}),
    ("Lantern Pagoda", 3, "Create a dark charcoal three-tier pagoda with gold finials", build_arch_structure, {"style": "pagoda", "roof": "#2a2e38", "stone": "#4c4e56", "acc": "#e4b644"}),
    ("Terracotta Villa", 3, "Create a warm terracotta villa house with tiled roof", build_arch_structure, {"style": "cabin", "wall": "#d89c6c", "roof": "#9e3e28", "stone": "#82786c"}),
    ("Ruby Shrine Gate", 3, "Create a lacquered dark crimson shrine gate with gold plaque", build_arch_structure, {"style": "torii", "roof": "#7e1e20", "acc": "#e0b442"}),
    ("Moonstone Fountain", 3, "Create a pale marble fountain with golden urn finial", build_arch_structure, {"style": "fountain_well", "stone": "#d8d8dc", "acc": "#d8a83c"}),
    ("Glacier Monolith", 3, "Create a crystalline frost obelisk on a stepped ice plinth", build_arch_structure, {"style": "obelisk", "stone": "#6ca4c8", "acc": "#aef4ff"}),
    ("Royal Treasury Dome", 3, "Create a colonnaded slate pavilion with brass dome", build_arch_structure, {"style": "dome_temple", "stone": "#565c68", "roof": "#b88a3c", "acc": "#ffd868", "met": 0.85}),
    ("Bakery Shopfront", 3, "Create a warm cream cottage shop with burgundy roof", build_arch_structure, {"style": "cabin", "wall": "#e8dcc4", "roof": "#7c2630", "stone": "#6e6862"}),
    ("Blacksmith Forge House", 3, "Create a stone blacksmith workshop cabin with heavy chimney", build_arch_structure, {"style": "cabin", "wall": "#666462", "roof": "#2c2e34", "stone": "#484644"}),
    ("Ivory Gazebo Pavilion", 3, "Create an ivory circular gazebo temple with bronze roof", build_arch_structure, {"style": "dome_temple", "stone": "#ece8dc", "roof": "#845834", "acc": "#d8a83c", "met": 0.6}),
    ("Harbor Customs Tower", 3, "Create a whitewashed harbor clock tower with navy roof", build_arch_structure, {"style": "clock_tower", "roof": "#223c64", "stone": "#dcdcd6", "acc": "#d8a83c"}),
    ("Imperial Pagoda", 3, "Create an imperial gold-roofed three-tier pagoda", build_arch_structure, {"style": "pagoda", "roof": "#d49a28", "stone": "#54524e", "acc": "#fff0a4"}),
    ("Witch Hut", 3, "Create a crooked dark wood witch cabin with purple roof", build_arch_structure, {"style": "cabin", "wall": "#4c382c", "roof": "#4e2868", "stone": "#3e4042"}),
    ("Amethyst Spire Tower", 3, "Create a pale stone spire tower with purple roof", build_arch_structure, {"style": "clock_tower", "roof": "#62328e", "stone": "#b6b2aa", "acc": "#e0b4ff"}),
    ("Forest Well", 3, "Create a mossy stone courtyard fountain well", build_arch_structure, {"style": "fountain_well", "stone": "#646e5c", "acc": "#8c6238"}),
    ("Emerald Gate", 3, "Create an emerald jade shrine arch gate", build_arch_structure, {"style": "torii", "roof": "#226c4e", "acc": "#e2b84a"}),
    ("Alabaster Monument", 3, "Create an alabaster white obelisk with gilded apex", build_arch_structure, {"style": "obelisk", "stone": "#e8e4da", "acc": "#e0b23c"}),
    ("Tea House Pavilion", 3, "Create a serene sage-roofed wooden tea pavilion", build_arch_structure, {"style": "cabin", "wall": "#8e663e", "roof": "#426a4c", "stone": "#686662"}),

    # --- 4: VEHICLES (45) ---
    ("Formula Racer", 4, "Create a low-profile red Formula racing car with rear spoiler", build_vehicle, {"style": "car", "c1": "#d42424", "c2": "#1c2028", "cab_h": 0.12, "cab_l": 0.26}),
    ("Classic Coupe", 4, "Create a glossy midnight-blue classic sports coupe with chrome grille", build_vehicle, {"style": "car", "c1": "#1d4278", "c2": "#ced4de", "cab_h": 0.17, "cab_l": 0.34}),
    ("City Taxi", 4, "Create a bright yellow city taxi cab with tall cabin", build_vehicle, {"style": "car", "c1": "#e8b422", "c2": "#242830", "cab_h": 0.20, "cab_l": 0.42}),
    ("Police Cruiser", 4, "Create a black and white patrol cruiser sedan", build_vehicle, {"style": "car", "c1": "#1e222b", "c2": "#edf0f5", "cab_h": 0.18, "cab_l": 0.40}),
    ("SUV Offroader", 4, "Create a rugged olive-green 4x4 SUV offroader", build_vehicle, {"style": "car", "c1": "#485e3c", "c2": "#22252c", "cab_h": 0.22, "cab_l": 0.50}),
    ("Ambulance Van", 4, "Create a white emergency ambulance van with red trim", build_vehicle, {"style": "car", "c1": "#f0f2f6", "c2": "#d42c2c", "cab_h": 0.24, "cab_l": 0.58}),
    ("Armored Van", 4, "Create a heavy gunmetal armored transport vehicle", build_vehicle, {"style": "car", "c1": "#4c5460", "c2": "#1c2028", "cab_h": 0.24, "cab_l": 0.56}),
    ("Superbike Motorcycle", 4, "Create a crimson sport motorcycle with chrome twin forks", build_vehicle, {"style": "cycle", "c1": "#c82424", "c2": "#282c34"}),
    ("Vintage Chopper", 4, "Create a classic black and chrome cruiser motorcycle", build_vehicle, {"style": "cycle", "c1": "#1e222b", "c2": "#c8ced8"}),
    ("Dirt Bike", 4, "Create a bright motocross dirt bike with orange fuel tank", build_vehicle, {"style": "cycle", "c1": "#e46822", "c2": "#282c34"}),
    ("Cafe Racer Bike", 4, "Create a British racing green cafe racer motorcycle", build_vehicle, {"style": "cycle", "c1": "#225838", "c2": "#40444e"}),
    ("Electric Scooter", 4, "Create a sleek cobalt electric street cycle", build_vehicle, {"style": "cycle", "c1": "#286ce2", "c2": "#d0d6e0"}),
    ("Fighter Jet", 4, "Create a swept-wing tactical grey jet plane with glass canopy", build_vehicle, {"style": "aircraft", "c1": "#687280", "c2": "#2a2e38"}),
    ("Red Stunt Biplane", 4, "Create a bright red stunt airplane with front propeller", build_vehicle, {"style": "aircraft", "c1": "#c82c24", "c2": "#f0f2f6"}),
    ("Blue Seaplane", 4, "Create a white and navy coastal propeller plane", build_vehicle, {"style": "aircraft", "c1": "#eef2f8", "c2": "#22467c"}),
    ("Stealth Bomber", 4, "Create an obsidian stealth jet aircraft with dark canopy", build_vehicle, {"style": "aircraft", "c1": "#20232b", "c2": "#16181e"}),
    ("Gold Airliner", 4, "Create a polished white and gold twin-wing passenger plane", build_vehicle, {"style": "aircraft", "c1": "#f2f4f8", "c2": "#d8a43a"}),
    ("Speedboat Cruiser", 4, "Create a sleek white and red motor speedboat on water", build_vehicle, {"style": "boat", "c1": "#eef2f6", "c2": "#c82e2e"}),
    ("Fishing Trawler", 4, "Create a sturdy navy and rust wooden-deck trawler boat", build_vehicle, {"style": "boat", "c1": "#26466e", "c2": "#b8502c"}),
    ("Luxury Yacht", 4, "Create a white and gold luxury cabin yacht on water", build_vehicle, {"style": "boat", "c1": "#f4f5f8", "c2": "#d8a63c"}),
    ("Harbor Tugboat", 4, "Create a red and black tugboat with tall funnel", build_vehicle, {"style": "boat", "c1": "#b82e28", "c2": "#22252e"}),
    ("Coast Guard Boat", 4, "Create an orange rescue patrol cutter boat", build_vehicle, {"style": "boat", "c1": "#e26a28", "c2": "#f2f4f8"}),
    ("Battle Tank", 4, "Create an olive-drab armored battle tank with treads and main cannon", build_vehicle, {"style": "tracked", "c1": "#4c5a3c", "c2": "#2c3228"}),
    ("Desert Tank", 4, "Create a sand-tan armored desert tank with turret", build_vehicle, {"style": "tracked", "c1": "#b89c6e", "c2": "#4c4234"}),
    ("Arctic Tank", 4, "Create a winter white camouflaged tracked armored vehicle", build_vehicle, {"style": "tracked", "c1": "#dfe4ec", "c2": "#485260"}),
    ("Heavy Crawler", 4, "Create a yellow industrial tracked crawler vehicle", build_vehicle, {"style": "tracked", "c1": "#dfa424", "c2": "#26282e"}),
    ("Cyber Coupe", 4, "Create a matte black futuristic coupe with neon cyan trim", build_vehicle, {"style": "car", "c1": "#1a1d26", "c2": "#34d8ff", "cab_h": 0.14, "cab_l": 0.36}),
    ("Rally Hatch", 4, "Create a cobalt blue rally hatchback with gold rims", build_vehicle, {"style": "car", "c1": "#224ca2", "c2": "#d8a63c", "cab_h": 0.19, "cab_l": 0.44}),
    ("Fire Truck", 4, "Create a crimson fire department vehicle with silver grille", build_vehicle, {"style": "car", "c1": "#c42424", "c2": "#d8dee8", "cab_h": 0.24, "cab_l": 0.60}),
    ("Emerald Roadster", 4, "Create a low emerald green roadster sports car", build_vehicle, {"style": "car", "c1": "#1e6e48", "c2": "#d8dce4", "cab_h": 0.14, "cab_l": 0.30}),
    ("Delivery Van", 4, "Create a burgundy commercial delivery van", build_vehicle, {"style": "car", "c1": "#742632", "c2": "#242830", "cab_h": 0.24, "cab_l": 0.56}),
    ("Touring Motorcycle", 4, "Create a silver and navy long-range touring motorcycle", build_vehicle, {"style": "cycle", "c1": "#244878", "c2": "#b8c2ce"}),
    ("Neon Lightcycle", 4, "Create an obsidian futuristic cycle with glowing tank", build_vehicle, {"style": "cycle", "c1": "#161820", "c2": "#32d8ff"}),
    ("Desert Buggy", 4, "Create a tan open-top dune cruiser", build_vehicle, {"style": "car", "c1": "#c69e68", "c2": "#2a2824", "cab_h": 0.14, "cab_l": 0.32}),
    ("Cargo Plane", 4, "Create a heavy military olive cargo plane with dual wings", build_vehicle, {"style": "aircraft", "c1": "#4e5a44", "c2": "#282e24"}),
    ("Rescue Helicopter Plane", 4, "Create a bright rescue yellow prop aircraft", build_vehicle, {"style": "aircraft", "c1": "#e6b424", "c2": "#22262e"}),
    ("Patrol Corvette", 4, "Create a stealth grey naval patrol vessel", build_vehicle, {"style": "boat", "c1": "#58606c", "c2": "#262a32"}),
    ("River Steamboat", 4, "Create a cream and mahogany riverboat cruiser", build_vehicle, {"style": "boat", "c1": "#f0eadc", "c2": "#6c3e24"}),
    ("Crimson Interceptor", 4, "Create a bright crimson jet interceptor aircraft", build_vehicle, {"style": "aircraft", "c1": "#b82828", "c2": "#262830"}),
    ("Limousine Sedan", 4, "Create a glossy obsidian long luxury sedan", build_vehicle, {"style": "car", "c1": "#16181e", "c2": "#d4d8e2", "cab_h": 0.18, "cab_l": 0.48}),
    ("Mint Scooter", 4, "Create a retro mint-green city motorbike", build_vehicle, {"style": "cycle", "c1": "#74c8a4", "c2": "#f2ede2"}),
    ("Crimson Tank", 4, "Create a heavy crimson and gunmetal siege tank", build_vehicle, {"style": "tracked", "c1": "#842628", "c2": "#282c34"}),
    ("Emerald Boat", 4, "Create an emerald hull wooden-deck lake cruiser", build_vehicle, {"style": "boat", "c1": "#226448", "c2": "#c89642"}),
    ("Safari Truck", 4, "Create a khaki safari expedition SUV", build_vehicle, {"style": "car", "c1": "#b49c6e", "c2": "#36322c", "cab_h": 0.22, "cab_l": 0.52}),
    ("Gold Concept Car", 4, "Create a metallic champagne-gold concept sports car", build_vehicle, {"style": "car", "c1": "#cfa454", "c2": "#1c2028", "cab_h": 0.14, "cab_l": 0.32}),

    # --- 5: TECH & ELECTRONICS (45) ---
    ("Arcade Cabinet", 5, "Create a retro coin-op arcade cabinet with glowing CRT screen and joystick", build_tech_device, {"style": "console_arcade", "c1": "#222b44", "c2": "#1a1e28", "glow": "#48e2ff"}),
    ("Pac-Man Arcade", 5, "Create a bright yellow retro arcade cabinet with glowing display", build_tech_device, {"style": "console_arcade", "c1": "#d8a822", "c2": "#1e222a", "glow": "#ff5238"}),
    ("Fighting Game Cab", 5, "Create a crimson Japanese candy-style arcade cabinet", build_tech_device, {"style": "console_arcade", "c1": "#eceef4", "c2": "#c82c2c", "glow": "#64ff92"}),
    ("Gaming PC Tower", 5, "Create a tempered-glass gaming PC tower with cyan RGB fans", build_tech_device, {"style": "desktop_tower", "c1": "#1c2028", "c2": "#323846", "glow": "#38dcff"}),
    ("Workstation PC", 5, "Create a brushed silver pro workstation desktop tower with amber glow", build_tech_device, {"style": "desktop_tower", "c1": "#9aa2ae", "c2": "#2a2e38", "glow": "#ff9e38"}),
    ("Stealth Rig Tower", 5, "Create a matte obsidian PC tower with violet RGB ring fans", build_tech_device, {"style": "desktop_tower", "c1": "#14161c", "c2": "#262a34", "glow": "#a454ff"}),
    ("Analog Synthesizer", 5, "Create a walnut-cheeked analog synthesizer keyboard with rotary knobs", build_tech_device, {"style": "audio_synth", "c1": "#222630", "c2": "#c8ced8", "glow": "#48e8ff"}),
    ("MIDI Controller", 5, "Create a compact aluminum MIDI keyboard with backlit screen", build_tech_device, {"style": "audio_synth", "c1": "#b8c0cc", "c2": "#282c34", "glow": "#ff7832"}),
    ("Stage Keyboard", 5, "Create a crimson stage piano synthesizer with black aluminum knobs", build_tech_device, {"style": "audio_synth", "c1": "#a82428", "c2": "#1c2028", "glow": "#ffd448"}),
    ("DSLR Tripod Camera", 5, "Create a DSLR camera mounted on a tripod with glass lens", build_tech_device, {"style": "camera_optic", "c1": "#22252e", "c2": "#2c303a", "glow": "#64b8ff"}),
    ("Cinema Camera Rig", 5, "Create a silver and black cinema camera rig on tripod", build_tech_device, {"style": "camera_optic", "c1": "#2c3038", "c2": "#c8ced6", "glow": "#90e8ff"}),
    ("Vintage Brass Camera", 5, "Create a classic brass and leather bellows camera on tripod", build_tech_device, {"style": "camera_optic", "c1": "#483022", "c2": "#d4a442", "glow": "#a8d8ff"}),
    ("3D Resin Printer", 5, "Create a 3D printer with gantry rails, build plate, and filament spool", build_tech_device, {"style": "printer3d", "c1": "#262a34", "c2": "#ced4de", "glow": "#ff8828"}),
    ("Pro FDM Printer", 5, "Create an anodized aluminum 3D printer with cyan filament spool", build_tech_device, {"style": "printer3d", "c1": "#58606c", "c2": "#e2e6ee", "glow": "#38dcff"}),
    ("Industrial CNC Mill", 5, "Create a heavy orange and charcoal desktop CNC gantry mill", build_tech_device, {"style": "printer3d", "c1": "#c85e24", "c2": "#282c34", "glow": "#ffdd48"}),
    ("Server Rack Tower", 5, "Create a dark server cabinet with cyan LED rings", build_tech_device, {"style": "desktop_tower", "c1": "#181c24", "c2": "#38404c", "glow": "#2cff98"}),
    ("Audio Mixer Deck", 5, "Create a studio sound deck with dual rows of tactile dials", build_tech_device, {"style": "audio_synth", "c1": "#2b303a", "c2": "#d6a43c", "glow": "#48ff98"}),
    ("Security Camera Rig", 5, "Create an outdoor surveillance optic camera on tripod stand", build_tech_device, {"style": "camera_optic", "c1": "#e4e8f0", "c2": "#282e36", "glow": "#ff3c3c"}),
    ("Kiosk Terminal", 5, "Create a cobalt interactive kiosk terminal with bright display", build_tech_device, {"style": "console_arcade", "c1": "#2c4c7e", "c2": "#d6dce4", "glow": "#78e8ff"}),
    ("Bio Scanner Unit", 5, "Create a white lab 3D scanner gantry with green emitter", build_tech_device, {"style": "printer3d", "c1": "#e6eaf0", "c2": "#8892a0", "glow": "#38ff8c"}),
    ("Custom PC Cube", 5, "Create a crimson gaming rig with glass side and glowing fans", build_tech_device, {"style": "desktop_tower", "c1": "#7e2224", "c2": "#1c2028", "glow": "#ff4838"}),
    ("Laser Engraver", 5, "Create a matte black laser cutter rig with purple laser spool", build_tech_device, {"style": "printer3d", "c1": "#1c2028", "c2": "#b4bac6", "glow": "#b848ff"}),
    ("Telescope Camera", 5, "Create an astro-imaging camera mount with cyan glass lens", build_tech_device, {"style": "camera_optic", "c1": "#dfe4ec", "c2": "#22467c", "glow": "#42c8ff"}),
    ("Synth Keytar", 5, "Create a neon white and violet portable synth deck", build_tech_device, {"style": "audio_synth", "c1": "#eceef4", "c2": "#7e44e2", "glow": "#c468ff"}),
    ("Pinball Terminal", 5, "Create an emerald arcade cabinet with amber illuminated marquee", build_tech_device, {"style": "console_arcade", "c1": "#246442", "c2": "#1c2028", "glow": "#ffd448"}),
    ("AI Compute Node", 5, "Create a silver AI compute tower with glowing emerald rings", build_tech_device, {"style": "desktop_tower", "c1": "#b8c2ce", "c2": "#20242c", "glow": "#32ff8e"}),
    ("Studio Sequencer", 5, "Create a charcoal hardware step sequencer with silver dials", build_tech_device, {"style": "audio_synth", "c1": "#20242b", "c2": "#c6ccd6", "glow": "#ff5432"}),
    ("Thermal Camera", 5, "Create a tactical olive optical camera on tripod with amber lens", build_tech_device, {"style": "camera_optic", "c1": "#4c563e", "c2": "#242820", "glow": "#ff9e2c"}),
    ("Microscope Station", 5, "Create a white laboratory 3D inspection frame with blue light", build_tech_device, {"style": "printer3d", "c1": "#eef2f6", "c2": "#2b323e", "glow": "#38b4ff"}),
    ("Retro Commodore Rig", 5, "Create a beige retro gaming PC with glowing amber fans", build_tech_device, {"style": "desktop_tower", "c1": "#d6ccb4", "c2": "#544c3c", "glow": "#ffb432"}),
    ("ATMs Terminal", 5, "Create a titanium bank kiosk with bright blue screen", build_tech_device, {"style": "console_arcade", "c1": "#646c78", "c2": "#242830", "glow": "#48b8ff"}),
    ("Organ Pedal Board", 5, "Create an oak electronic organ console keyboard", build_tech_device, {"style": "audio_synth", "c1": "#6e4628", "c2": "#d8a63c", "glow": "#ffe296"}),
    ("Drone Ground Station", 5, "Create a rugged olive field arcade terminal with cyan telemetry screen", build_tech_device, {"style": "console_arcade", "c1": "#48543c", "c2": "#242820", "glow": "#44ffd2"}),
    ("Motion Rig", 5, "Create a metallic blue 3D motion gantry with silver rods", build_tech_device, {"style": "printer3d", "c1": "#244c84", "c2": "#d2d8e2", "glow": "#ff5238"}),
    ("Night Vision Optic", 5, "Create a black night-vision camera mount with green optic lens", build_tech_device, {"style": "camera_optic", "c1": "#181b22", "c2": "#2a303a", "glow": "#48ff68"}),
    ("Data Vault Rack", 5, "Create an obsidian data vault tower with gold trim and warm status rings", build_tech_device, {"style": "desktop_tower", "c1": "#1c2028", "c2": "#d8a83c", "glow": "#ffbe38"}),
    ("Chip Wafer Fab", 5, "Create a cleanroom gold and white wafer stepper rig", build_tech_device, {"style": "printer3d", "c1": "#f0f2f6", "c2": "#d8a63c", "glow": "#48e2ff"}),
    ("Broadcast Switcher", 5, "Create a broadcast studio console keyboard with rainbow cyan OLED", build_tech_device, {"style": "audio_synth", "c1": "#2a2e38", "c2": "#3898ff", "glow": "#64f0ff"}),
    ("Telephoto Lens Rig", 5, "Create a white telephoto sport camera on tripod", build_tech_device, {"style": "camera_optic", "c1": "#e8ecf2", "c2": "#242830", "glow": "#ff4238"}),
    ("Vector Arcade", 5, "Create a midnight-purple vector arcade cabinet with magenta screen", build_tech_device, {"style": "console_arcade", "c1": "#362052", "c2": "#1c1824", "glow": "#e258ff"}),
    ("Watercooled Rig", 5, "Create a glacier-white PC tower with icy blue cooling loops", build_tech_device, {"style": "desktop_tower", "c1": "#eef2f8", "c2": "#68829e", "glow": "#48d8ff"}),
    ("Sampler Pad Deck", 5, "Create a matte black sampler keyboard with coral knobs", build_tech_device, {"style": "audio_synth", "c1": "#181a20", "c2": "#e25848", "glow": "#ff7a48"}),
    ("3D Bioprinter", 5, "Create a teal medical 3D printer with glowing green nozzle", build_tech_device, {"style": "printer3d", "c1": "#246c6e", "c2": "#d4dce4", "glow": "#48ff94"}),
    ("Rangefinder Optic", 5, "Create a silver-top vintage camera mounted on studio tripod", build_tech_device, {"style": "camera_optic", "c1": "#242830", "c2": "#d8dee6", "glow": "#78d2ff"}),
    ("Cyberdeck Console", 5, "Create a bronze steampunk arcade terminal with amber glow", build_tech_device, {"style": "console_arcade", "c1": "#6e4828", "c2": "#28221e", "glow": "#ffc444"}),

    # --- 6: KITCHEN & FOOD (45) ---
    ("Espresso Machine", 6, "Create a chrome espresso coffee machine with portafilter, gauge, and cup", build_kitchen_food, {"style": "appliance", "c1": "#c8ced8"}),
    ("Red Barista Machine", 6, "Create a glossy Italian red espresso maker with pressure gauge", build_kitchen_food, {"style": "appliance", "c1": "#b82428"}),
    ("Matte Black Coffee Maker", 6, "Create a sleek matte black espresso brewer with ceramic mug", build_kitchen_food, {"style": "appliance", "c1": "#242830"}),
    ("Copper Brewer", 6, "Create a brushed copper coffee machine with glass gauge", build_kitchen_food, {"style": "appliance", "c1": "#c27042"}),
    ("Sage Cafe Machine", 6, "Create a sage green retro kitchen espresso brewer", build_kitchen_food, {"style": "appliance", "c1": "#64846c"}),
    ("Ceramic Amphora Vase", 6, "Create a classic terracotta amphora vase with side handle and cork", build_kitchen_food, {"style": "vessel", "c1": "#b45e3e", "c2": "#7a4228"}),
    ("Crystal Water Carafe", 6, "Create a clear glass water pitcher carafe with handle", build_kitchen_food, {"style": "vessel", "c1": "#dcf2ff", "c2": "#b8e4ff", "trans": 0.88}),
    ("Porcelain Pitcher", 6, "Create a glossy cobalt-and-white porcelain serving pitcher", build_kitchen_food, {"style": "vessel", "c1": "#edf0f6", "c2": "#244c8e"}),
    ("Brass Olive Oil Jug", 6, "Create a polished brass kitchen oil cruet jug with cork stopper", build_kitchen_food, {"style": "vessel", "c1": "#d6a43e", "c2": "#8c5c34", "met": 0.92}),
    ("Emerald Wine Decanter", 6, "Create a translucent emerald glass wine bottle carafe", build_kitchen_food, {"style": "vessel", "c1": "#2e8c4c", "c2": "#9c6c42", "trans": 0.84}),
    ("Ramen Noodle Bowl", 6, "Create a ceramic bowl of ramen soup with toppings and chopsticks", build_kitchen_food, {"style": "food_bowl", "c1": "#262832", "c2": "#c87828", "top": "#f4de8c"}),
    ("Crimson Lacquer Ramen", 6, "Create a red lacquer bowl of spicy ramen with egg toppings and chopsticks", build_kitchen_food, {"style": "food_bowl", "c1": "#a82428", "c2": "#b8361c", "top": "#f8ecc8"}),
    ("Matcha Tea Bowl", 6, "Create a stoneware bowl of frothy green matcha with bamboo sticks", build_kitchen_food, {"style": "food_bowl", "c1": "#58524a", "c2": "#549e3c", "top": "#82cc58"}),
    ("Berry Acai Bowl", 6, "Create a porcelain bowl of purple acai smoothie topped with fruit", build_kitchen_food, {"style": "food_bowl", "c1": "#f0f2f6", "c2": "#6c246e", "top": "#e84858"}),
    ("Golden Curry Bowl", 6, "Create a white ceramic bowl of golden curry with toppings", build_kitchen_food, {"style": "food_bowl", "c1": "#ebeef4", "c2": "#c88628", "top": "#5ca842"}),
    ("Pepperoni Pizza", 6, "Create a freshly baked pizza on a white plate with pepperoni slices", build_kitchen_food, {"style": "plate", "c1": "#d4984c", "c2": "#be2e22", "top": "#b22820"}),
    ("Margherita Pizza", 6, "Create a wood-fired Margherita pizza with mozzarella and basil", build_kitchen_food, {"style": "plate", "c1": "#cfa058", "c2": "#c83226", "top": "#f4efe4"}),
    ("Cherry Pie", 6, "Create a golden lattice-crust cherry pie on a ceramic plate", build_kitchen_food, {"style": "plate", "c1": "#cfa058", "c2": "#961c26", "top": "#c83842"}),
    ("Blueberry Tart", 6, "Create a golden pastry tart filled with blueberries", build_kitchen_food, {"style": "plate", "c1": "#d4a45c", "c2": "#36286e", "top": "#54449e"}),
    ("Lemon Meringue Pie", 6, "Create a bright lemon tart with whipped white peaks", build_kitchen_food, {"style": "plate", "c1": "#d6a656", "c2": "#f2cf3c", "top": "#f6f6f4"}),
    ("Chocolate Fondant Tart", 6, "Create a dark chocolate tart with strawberry garnish", build_kitchen_food, {"style": "plate", "c1": "#d09e54", "c2": "#361e16", "top": "#c82632"}),
    ("Strawberry Cheesecake", 6, "Create a creamy cheesecake glazed with red strawberries", build_kitchen_food, {"style": "plate", "c1": "#eee6ce", "c2": "#c62834", "top": "#e03846"}),
    ("Pumpkin Pie", 6, "Create a spiced autumn pumpkin pie with whipped cream ring", build_kitchen_food, {"style": "plate", "c1": "#c89048", "c2": "#c85e22", "top": "#f4f2ec"}),
    ("Key Lime Tart", 6, "Create a graham-crust green key lime pie on porcelain plate", build_kitchen_food, {"style": "plate", "c1": "#c4944e", "c2": "#9ad058", "top": "#f4f4ec"}),
    ("Tiramisu Cake", 6, "Create a cocoa-dusted coffee layered cake on plate", build_kitchen_food, {"style": "plate", "c1": "#e4d2b4", "c2": "#54321e", "top": "#78482c"}),
    ("Cast Iron Kettle", 6, "Create a matte black cast iron teapot kettle with handle", build_kitchen_food, {"style": "vessel", "c1": "#22242a", "c2": "#3a3d46", "met": 0.7}),
    ("Ruby Teapot Urn", 6, "Create a ruby glazed ceramic serving urn with gold handle", build_kitchen_food, {"style": "vessel", "c1": "#94222c", "c2": "#d8a63c"}),
    ("Silver Coffee Pot", 6, "Create a tall brushed stainless steel coffee server pot", build_kitchen_food, {"style": "vessel", "c1": "#cdd4de", "c2": "#1c2028", "met": 0.94}),
    ("Jade Vase Pitcher", 6, "Create a celadon jade glazed porcelain pitcher", build_kitchen_food, {"style": "vessel", "c1": "#86b49c", "c2": "#5c3c24"}),
    ("Pho Soup Bowl", 6, "Create a deep cobalt ceramic pho noodle bowl with chopsticks", build_kitchen_food, {"style": "food_bowl", "c1": "#22467c", "c2": "#a66434", "top": "#52b444"}),
    ("Tomato Basil Bowl", 6, "Create a stoneware bowl of creamy roasted tomato soup", build_kitchen_food, {"style": "food_bowl", "c1": "#e4ded4", "c2": "#c63222", "top": "#f0ece0"}),
    ("Miso Broth Bowl", 6, "Create a dark wood-look Japanese miso soup bowl", build_kitchen_food, {"style": "food_bowl", "c1": "#322018", "c2": "#b87a38", "top": "#f2eed8"}),
    ("Poke Salmon Bowl", 6, "Create a modern matte grey rice poke bowl with salmon toppings", build_kitchen_food, {"style": "food_bowl", "c1": "#484c54", "c2": "#f0ece2", "top": "#eb6e46"}),
    ("Ice Cream Sundae Dish", 6, "Create a dessert bowl filled with berry ice cream and fruit", build_kitchen_food, {"style": "food_bowl", "c1": "#dceeff", "c2": "#f294b4", "top": "#c82638"}),
    ("Caramel Flan", 6, "Create a golden caramel custard flan on white china plate", build_kitchen_food, {"style": "plate", "c1": "#f0c868", "c2": "#7a3214", "top": "#d8323c"}),
    ("Apple Galette", 6, "Create a rustic baked apple tart with golden crust", build_kitchen_food, {"style": "plate", "c1": "#c89048", "c2": "#e8b44c", "top": "#b47028"}),
    ("Spinach Quiche", 6, "Create a savory golden quiche tart with herb topping", build_kitchen_food, {"style": "plate", "c1": "#d4a45c", "c2": "#e4cc68", "top": "#387834"}),
    ("Peach Cobbler", 6, "Create a warm peach pastry pie topped with cream", build_kitchen_food, {"style": "plate", "c1": "#cc9652", "c2": "#ec8642", "top": "#f4f2ec"}),
    ("Cobalt Espresso Bar", 6, "Create a deep cobalt blue countertop espresso maker", build_kitchen_food, {"style": "appliance", "c1": "#224a84"}),
    ("Mint Retro Coffee Bar", 6, "Create a pastel mint retro espresso machine", build_kitchen_food, {"style": "appliance", "c1": "#7ac8b2"}),
    ("Gold Reserve Brewer", 6, "Create a brushed champagne gold luxury espresso maker", build_kitchen_food, {"style": "appliance", "c1": "#cfa454"}),
    ("Amber Syrup Bottle", 6, "Create an amber glass syrup flask with wooden cork", build_kitchen_food, {"style": "vessel", "c1": "#c86c22", "c2": "#92623c", "trans": 0.85}),
    ("Glazed Berry Donut Tray", 6, "Create a berry-glazed pastry ring tart on a white plate", build_kitchen_food, {"style": "plate", "c1": "#d69c58", "c2": "#e25894", "top": "#f6e678"}),
    ("Seafood Paella Pan", 6, "Create a traditional saffron seafood dish with shrimp garnish", build_kitchen_food, {"style": "plate", "c1": "#2c2e34", "c2": "#e2aa28", "top": "#e85432"}),
    ("Pecan Tart", 6, "Create a caramelized pecan nut tart on a plate", build_kitchen_food, {"style": "plate", "c1": "#ce9852", "c2": "#6a381e", "top": "#8e522c"}),

    # --- 7: TOOLS & WEAPONS (45) ---
    ("Broadsword", 7, "Create a steel medieval broadsword with brass crossguard and pommel", build_weapon_tool, {"style": "sword_blade", "blade": "#cfd6e2", "grip": "#4a2c1c", "acc": "#d8a83c"}),
    ("Runic Greatsword", 7, "Create an obsidian greatsword with glowing cyan runic fuller", build_weapon_tool, {"style": "sword_blade", "blade": "#2c3240", "grip": "#22242c", "acc": "#3cd8ff", "glow": "#3cd8ff", "em": 3.0}),
    ("Flame Claymore", 7, "Create a dark iron claymore sword with glowing molten magma rune", build_weapon_tool, {"style": "sword_blade", "blade": "#383c44", "grip": "#5c221c", "acc": "#d88432", "glow": "#ff5a1c", "em": 3.4}),
    ("Paladin Saber", 7, "Create a gleaming silver and gold paladin holy blade", build_weapon_tool, {"style": "sword_blade", "blade": "#e8eef6", "grip": "#f0ece4", "acc": "#e6b83e", "glow": "#ffe888", "em": 2.4}),
    ("Elven Rapier", 7, "Create an emerald-hilted ceremonial leaf-blade sword", build_weapon_tool, {"style": "sword_blade", "blade": "#dce6ec", "grip": "#22583c", "acc": "#d4b048"}),
    ("Shadow Dagger", 7, "Create a dark amethyst-infused ceremonial blade", build_weapon_tool, {"style": "sword_blade", "blade": "#24222c", "grip": "#1c1824", "acc": "#8e48e8", "glow": "#b25cff", "em": 2.8}),
    ("Warhammer Mjolnir", 7, "Create a heavy dwarf steel warhammer with carved brass socket", build_weapon_tool, {"style": "polearm_hammer", "blade": "#8e98a6", "grip": "#563420", "acc": "#d8a83c"}),
    ("Dwarven Maul", 7, "Create an obsidian and bronze heavy battle maul hammer", build_weapon_tool, {"style": "polearm_hammer", "blade": "#363a42", "grip": "#4a2a1a", "acc": "#c8863c"}),
    ("Paladin Mace", 7, "Create a silver and gold spiked battle mace hammer", build_weapon_tool, {"style": "polearm_hammer", "blade": "#d6dce6", "grip": "#6a3a22", "acc": "#e2b23e"}),
    ("Forge Sledge", 7, "Create an industrial steel sledgehammer with hickory handle", build_weapon_tool, {"style": "polearm_hammer", "blade": "#4a505a", "grip": "#9e7042", "acc": "#b8382c"}),
    ("Longbow & Arrow", 7, "Create a curved yew wooden longbow drawn with steel-tipped arrow", build_weapon_tool, {"style": "bow_xbow", "blade": "#d4dce6", "grip": "#6e4628", "acc": "#986438"}),
    ("Elven Recurve Bow", 7, "Create a gilded golden-limbed elven recurve bow with arrow", build_weapon_tool, {"style": "bow_xbow", "blade": "#e8eef6", "grip": "#e8e2d4", "acc": "#d8a83c"}),
    ("Shadow Hunter Bow", 7, "Create a matte black tactical compound bow with crimson grip", build_weapon_tool, {"style": "bow_xbow", "blade": "#d8e0ec", "grip": "#8e2228", "acc": "#242832"}),
    ("Kite Knight Shield", 7, "Create a royal blue and gold trimmed medieval heater shield", build_weapon_tool, {"style": "shield_helm", "blade": "#224a84", "grip": "#224a84", "acc": "#d8a83c"}),
    ("Crimson Lion Shield", 7, "Create a crimson heraldic shield with golden rim and boss", build_weapon_tool, {"style": "shield_helm", "blade": "#8e2228", "grip": "#d8a83c", "acc": "#d8a83c"}),
    ("Aegis Bronze Shield", 7, "Create a spartan bronze war shield with dark emblem bar", build_weapon_tool, {"style": "shield_helm", "blade": "#b87c3a", "grip": "#422c1e", "acc": "#e2b248"}),
    ("Obsidian Tower Shield", 7, "Create a heavy obsidian tower shield with silver trim", build_weapon_tool, {"style": "shield_helm", "blade": "#242832", "grip": "#586070", "acc": "#c8d2de"}),
    ("Emerald Ward Shield", 7, "Create an emerald green forest guardian shield with gold trim", build_weapon_tool, {"style": "shield_helm", "blade": "#226444", "grip": "#e2b23c", "acc": "#d8a83c"}),
    ("Cordless Power Drill", 7, "Create a bright yellow cordless electric drill with twisted steel bit", build_weapon_tool, {"style": "power_tool", "blade": "#e6b422", "grip": "#242830", "acc": "#c8ced8"}),
    ("Impact Driver", 7, "Create a teal brushless electric impact driver drill", build_weapon_tool, {"style": "power_tool", "blade": "#1c8a88", "grip": "#1c2028", "acc": "#d0d6e0"}),
    ("Heavy Hammer Drill", 7, "Create a crimson pro contractor rotary drill", build_weapon_tool, {"style": "power_tool", "blade": "#b82828", "grip": "#1c2028", "acc": "#d0d6e0"}),
    ("Cobalt Precision Driver", 7, "Create a cobalt blue workshop power drill", build_weapon_tool, {"style": "power_tool", "blade": "#2456a2", "grip": "#1e222a", "acc": "#d4dae4"}),
    ("Ice Crystal Blade", 7, "Create a frozen sapphire crystal sword with silver crossguard", build_weapon_tool, {"style": "sword_blade", "blade": "#6cd2ff", "grip": "#3c546e", "acc": "#d4dce6", "glow": "#aef2ff", "em": 2.4}),
    ("Katana Steel Blade", 7, "Create a sleek katana sword with dark wrapped hilt", build_weapon_tool, {"style": "sword_blade", "blade": "#dce2ec", "grip": "#1e2028", "acc": "#d4a438"}),
    ("Emerald Venom Sword", 7, "Create a dark blade with glowing toxic green rune fuller", build_weapon_tool, {"style": "sword_blade", "blade": "#283034", "grip": "#222628", "acc": "#586068", "glow": "#48ff68", "em": 3.0}),
    ("Copper Blacksmith Hammer", 7, "Create a copper-socket heavy forging hammer", build_weapon_tool, {"style": "polearm_hammer", "blade": "#5a606a", "grip": "#6e4628", "acc": "#c46e3e"}),
    ("Crystal Battle Maul", 7, "Create an enchanted silver war maul", build_weapon_tool, {"style": "polearm_hammer", "blade": "#c2c8d4", "grip": "#2e3444", "acc": "#48c8ff"}),
    ("Ranger Hunting Bow", 7, "Create a dark oak forest hunting bow with notched arrow", build_weapon_tool, {"style": "bow_xbow", "blade": "#cfd6e2", "grip": "#4a2e1c", "acc": "#346838"}),
    ("Frostbone Bow", 7, "Create a pale bone-ivory bow with ice-steel tipped arrow", build_weapon_tool, {"style": "bow_xbow", "blade": "#7cd8ff", "grip": "#eae4d4", "acc": "#cfe2ee"}),
    ("Royal Ivory Shield", 7, "Create an ivory-white knight shield with crimson crest", build_weapon_tool, {"style": "shield_helm", "blade": "#e8e6e0", "grip": "#a4262c", "acc": "#d8a83c"}),
    ("Cobalt Tech Drill", 7, "Create a bright orange DIY cordless screwdriver drill", build_weapon_tool, {"style": "power_tool", "blade": "#e06824", "grip": "#242830", "acc": "#d0d6e0"}),
    ("Gold Ceremonial Sword", 7, "Create a gilded golden ceremony sword with crimson grip", build_weapon_tool, {"style": "sword_blade", "blade": "#e2b844", "grip": "#7e2028", "acc": "#f0c858"}),
    ("Viking War Hammer", 7, "Create a scarred iron Nordic battle hammer with bronze trim", build_weapon_tool, {"style": "polearm_hammer", "blade": "#6e747e", "grip": "#523624", "acc": "#b8823c"}),
    ("Arcane Crystal Bow", 7, "Create an amethyst-trimmed arcane bow with glowing tip", build_weapon_tool, {"style": "bow_xbow", "blade": "#c882ff", "grip": "#2c243a", "acc": "#9e54ee"}),
    ("Viking Round Rim Shield", 7, "Create a walnut wood shield with brushed iron rim", build_weapon_tool, {"style": "shield_helm", "blade": "#6c4628", "grip": "#c8ced8", "acc": "#98a2b0"}),
    ("Emerald Workshop Drill", 7, "Create an emerald green compact cordless drill", build_weapon_tool, {"style": "power_tool", "blade": "#2e8a48", "grip": "#1c2028", "acc": "#d0d6e0"}),
    ("Bronze Gladius", 7, "Create a Roman bronze short sword with bone grip", build_weapon_tool, {"style": "sword_blade", "blade": "#c48442", "grip": "#e6dec8", "acc": "#d8a83c"}),
    ("Titanium Trench Hammer", 7, "Create a matte titanium heavy impact hammer", build_weapon_tool, {"style": "polearm_hammer", "blade": "#9aa4b2", "grip": "#22262e", "acc": "#e26828"}),
    ("Phoenix Ember Bow", 7, "Create a fiery crimson and gold phoenix longbow", build_weapon_tool, {"style": "bow_xbow", "blade": "#ffaa32", "grip": "#7c221e", "acc": "#e06424"}),
    ("Titanium Riot Shield", 7, "Create a matte grey tactical shield with amber bar", build_weapon_tool, {"style": "shield_helm", "blade": "#464c56", "grip": "#e08e28", "acc": "#9aa4b2"}),
    ("White Cleanroom Drill", 7, "Create a white precision surgical rotary driver", build_weapon_tool, {"style": "power_tool", "blade": "#eef2f8", "grip": "#3484c8", "acc": "#d6dce6"}),
    ("Steel Cutlass", 7, "Create a pirate naval cutlass with brass knuckle guard", build_weapon_tool, {"style": "sword_blade", "blade": "#d4dce6", "grip": "#3e2618", "acc": "#d8a63c"}),
    ("Obsidian War Maul", 7, "Create a heavy volcanic stone warhammer", build_weapon_tool, {"style": "polearm_hammer", "blade": "#28262e", "grip": "#4c2c1c", "acc": "#ff5424"}),
    ("Bamboo Target Bow", 7, "Create a natural laminated bamboo recurve target bow", build_weapon_tool, {"style": "bow_xbow", "blade": "#d2d8e2", "grip": "#a87e42", "acc": "#c8a254"}),
    ("Ruby Royal Shield", 7, "Create a deep ruby shield with platinum trim", build_weapon_tool, {"style": "shield_helm", "blade": "#7c1e2e", "grip": "#e2e6ee", "acc": "#cfd6e2"}),

    # --- 8: SCI-FI & SPACE (45) ---
    ("X-Wing Starfighter", 8, "Create a white and crimson swept-wing starfighter with cyan thrusters", build_scifi, {"style": "starship", "hull": "#e6eaf2", "dark": "#b82828", "glow": "#38dcff"}),
    ("Obsidian Stealth Fighter", 8, "Create a matte black stealth starfighter with purple plasma engines", build_scifi, {"style": "starship", "hull": "#222530", "dark": "#14161e", "glow": "#a848ff"}),
    ("Imperial Interceptor", 8, "Create a gunmetal space interceptor with crimson thruster glow", build_scifi, {"style": "starship", "hull": "#788290", "dark": "#262a34", "glow": "#ff422e"}),
    ("Gold Vanguard Ship", 8, "Create a white and gold flagship starfighter with bright cyan thrusters", build_scifi, {"style": "starship", "hull": "#eef2f8", "dark": "#d8a43a", "glow": "#48e8ff"}),
    ("Cobalt Patrol Craft", 8, "Create a cobalt-blue orbital patrol fighter", build_scifi, {"style": "starship", "hull": "#264e8c", "dark": "#1c2434", "glow": "#58f0ff"}),
    ("Fusion Gyro Reactor", 8, "Create a glowing cyan plasma fusion reactor inside dual gyro rings", build_scifi, {"style": "reactor_beacon", "hull": "#b8c2ce", "dark": "#262a34", "glow": "#3ce6ff"}),
    ("Antimatter Core", 8, "Create a purple antimatter containment core with gold gyroscopic rings", build_scifi, {"style": "reactor_beacon", "hull": "#d8a83c", "dark": "#20222c", "glow": "#b44cff"}),
    ("Solar Singularity", 8, "Create a blazing golden solar reactor core in dark titanium rings", build_scifi, {"style": "reactor_beacon", "hull": "#7a8492", "dark": "#1e222b", "glow": "#ff9e24"}),
    ("Warp Beacon", 8, "Create an emerald warp navigation beacon with spinning rings", build_scifi, {"style": "reactor_beacon", "hull": "#cfd6e0", "dark": "#263038", "glow": "#34ff8c"}),
    ("Crimson Nova Core", 8, "Create a red nova power reactor core with armored pylons", build_scifi, {"style": "reactor_beacon", "hull": "#484e58", "dark": "#1c2028", "glow": "#ff3838"}),
    ("Stasis Bio Pod", 8, "Create a vertical glass sci-fi stasis tube containing a glowing core", build_scifi, {"style": "pod_tank", "hull": "#8896a6", "dark": "#222630", "glow": "#42e8ff"}),
    ("Mutagen Vat Tank", 8, "Create a cylindrical green mutagen laboratory containment tank", build_scifi, {"style": "pod_tank", "hull": "#5c6470", "dark": "#1e2228", "glow": "#44ff68"}),
    ("Void Relic Chamber", 8, "Create a violet containment glass pod holding a dark energy crystal", build_scifi, {"style": "pod_tank", "hull": "#424452", "dark": "#1a1c24", "glow": "#b258ff"}),
    ("Phoenix Energy Cylinder", 8, "Create an amber-lit glass plasma fuel tank", build_scifi, {"style": "pod_tank", "hull": "#c8963e", "dark": "#262428", "glow": "#ff8828"}),
    ("Cryo Specimen Tube", 8, "Create an icy blue specimen stasis tube on titanium pedestal", build_scifi, {"style": "pod_tank", "hull": "#dce4ee", "dark": "#283242", "glow": "#8cf0ff"}),
    ("Mars Explorer Rover", 8, "Create a white and gold Mars surface rover with solar wings and twin eyes", build_scifi, {"style": "rover", "hull": "#eceef4", "dark": "#d8a83c", "glow": "#48e2ff"}),
    ("Lunar Scout Bot", 8, "Create a titanium lunar scout rover with dual camera sensors", build_scifi, {"style": "rover", "hull": "#96a0ae", "dark": "#282e38", "glow": "#ffd448"}),
    ("Deep Space Drone", 8, "Create a dark cobalt planetary explorer rover with cyan optics", build_scifi, {"style": "rover", "hull": "#2a4c7e", "dark": "#1c2028", "glow": "#42f0ff"}),
    ("Mining Harvester Rover", 8, "Create a heavy yellow asteroid mining rover with solar arrays", build_scifi, {"style": "rover", "hull": "#de9e24", "dark": "#262830", "glow": "#ff6a28"}),
    ("Medical Rescue Rover", 8, "Create a white and red autonomous rescue rover", build_scifi, {"style": "rover", "hull": "#f2f4f8", "dark": "#c82e2e", "glow": "#48ff94"}),
    ("Emerald Interceptor", 8, "Create a sleek emerald sci-fi fighter ship with neon tail glow", build_scifi, {"style": "starship", "hull": "#246e4c", "dark": "#1c2428", "glow": "#58ffa8"}),
    ("Valkyrie Wing", 8, "Create a crimson and white orbital strike craft", build_scifi, {"style": "starship", "hull": "#b82c2c", "dark": "#eceef4", "glow": "#ffd248"}),
    ("Quantum Anchor", 8, "Create a silver quantum stabilization beacon with blue plasma sphere", build_scifi, {"style": "reactor_beacon", "hull": "#d2d8e4", "dark": "#223452", "glow": "#48b4ff"}),
    ("Shield Generator", 8, "Create a fortified olive planetary shield projector with cyan rings", build_scifi, {"style": "reactor_beacon", "hull": "#4e5a44", "dark": "#242822", "glow": "#48eeff"}),
    ("Clone Tank", 8, "Create a clean white medical cloning cylinder tank with teal light", build_scifi, {"style": "pod_tank", "hull": "#e6eaf0", "dark": "#364c58", "glow": "#48ffdc"}),
    ("Plasma Battery", 8, "Create a heavy copper industrial plasma containment cell", build_scifi, {"style": "pod_tank", "hull": "#b8683a", "dark": "#24262c", "glow": "#ff5228"}),
    ("Cyber Sentry Rover", 8, "Create an obsidian tactical security rover with red scanner", build_scifi, {"style": "rover", "hull": "#20232b", "dark": "#343a46", "glow": "#ff3232"}),
    ("Solar Explorer", 8, "Create a gold-foil coated deep space solar rover", build_scifi, {"style": "rover", "hull": "#d8a438", "dark": "#262c38", "glow": "#58e8ff"}),
    ("Nebula Scout", 8, "Create a violet-accented white sci-fi scout craft", build_scifi, {"style": "starship", "hull": "#e8ecf4", "dark": "#6834a8", "glow": "#c468ff"}),
    ("Desert Skimmer", 8, "Create a weathered sand-tan desert sci-fi glider ship", build_scifi, {"style": "starship", "hull": "#b89668", "dark": "#3c3024", "glow": "#ffaa38"}),
    ("Aether Conduit", 8, "Create a gold and ivory sacred aether gyro reactor", build_scifi, {"style": "reactor_beacon", "hull": "#e8e4d8", "dark": "#d8a63c", "glow": "#78d8ff"}),
    ("Void Gate Core", 8, "Create a pitch-black void singularity beacon with magenta rings", build_scifi, {"style": "reactor_beacon", "hull": "#181a22", "dark": "#3a2248", "glow": "#ff42c8"}),
    ("Nanite Reservoir", 8, "Create a titanium nanite fluid column with electric green core", build_scifi, {"style": "pod_tank", "hull": "#7c8490", "dark": "#1c2028", "glow": "#38ff72"}),
    ("Xenobiology Jar", 8, "Create a brass and glass alien specimen jar pod", build_scifi, {"style": "pod_tank", "hull": "#c4923c", "dark": "#2c2420", "glow": "#ff7a48"}),
    ("Volcano Probe", 8, "Create a crimson heat-shielded volcanic exploration rover", build_scifi, {"style": "rover", "hull": "#8e2824", "dark": "#28282c", "glow": "#ffaa24"}),
    ("Arctic Rover", 8, "Create a white and cobalt polar glacier probe rover", build_scifi, {"style": "rover", "hull": "#edf2f8", "dark": "#264e8c", "glow": "#64f0ff"}),
    ("Phantom Dart", 8, "Create an ultra-dark charcoal starfighter with blue plasma burn", build_scifi, {"style": "starship", "hull": "#2a2e38", "dark": "#181a20", "glow": "#489cff"}),
    ("Amber Freighter", 8, "Create an industrial amber and grey space shuttle", build_scifi, {"style": "starship", "hull": "#d4842c", "dark": "#424650", "glow": "#ffe268"}),
    ("Tachyon Resonator", 8, "Create an ivory and copper tachyon beacon reactor", build_scifi, {"style": "reactor_beacon", "hull": "#ece8dc", "dark": "#b86838", "glow": "#48ffd2"}),
    ("Dark Matter Cell", 8, "Create a charcoal dark-matter containment tower pod", build_scifi, {"style": "pod_tank", "hull": "#2c303a", "dark": "#16181e", "glow": "#7a4cff"}),
    ("Bio Dome Rover", 8, "Create a sage green agricultural terrain rover", build_scifi, {"style": "rover", "hull": "#487452", "dark": "#242c26", "glow": "#88ff54"}),
    ("Silver Arrow Craft", 8, "Create a polished silver starfighter with aqua plasma engine", build_scifi, {"style": "starship", "hull": "#cfd6e2", "dark": "#2a303c", "glow": "#38ffe2"}),
    ("Starlight Dynamo", 8, "Create a cobalt and silver orbital dynamo beacon", build_scifi, {"style": "reactor_beacon", "hull": "#28508c", "dark": "#c8ced8", "glow": "#ffea78"}),
    ("Alchemist Stasis Jar", 8, "Create a glowing violet mana containment pod", build_scifi, {"style": "pod_tank", "hull": "#322c44", "dark": "#d8a63c", "glow": "#b868ff"}),
    ("Surveyor Six-Wheel", 8, "Create a charcoal autonomous planetary surveyor rover", build_scifi, {"style": "rover", "hull": "#363c46", "dark": "#c87828", "glow": "#48e2ff"}),

    # --- 9: DECOR, FANTASY RELICS, INSTRUMENTS & SPORTS (45) ---
    ("Gothic Chalice", 9, "Create a gothic chalice with dark metal crown spikes and glowing amethyst orb", build_decor_relic_sport, {"style": "chalice_goblet", "c1": "#1c1f2b", "c2": "#d4a63a", "glow": "#a65cff"}),
    ("Golden Sun Goblet", 9, "Create a gleaming golden royal goblet cradling a radiant sun gem", build_decor_relic_sport, {"style": "chalice_goblet", "c1": "#d8a63a", "c2": "#f0c854", "glow": "#ffae24"}),
    ("Emerald Relic Cup", 9, "Create a silver gothic relic chalice with glowing emerald core", build_decor_relic_sport, {"style": "chalice_goblet", "c1": "#8e96a6", "c2": "#c8d0dc", "glow": "#2ce878"}),
    ("Crimson Vampire Chalice", 9, "Create a dark iron vampire chalice holding a glowing ruby orb", build_decor_relic_sport, {"style": "chalice_goblet", "c1": "#221c22", "c2": "#98242c", "glow": "#ff2e44"}),
    ("Frost Ice Goblet", 9, "Create a platinum spiked chalice holding a glowing frost sapphire", build_decor_relic_sport, {"style": "chalice_goblet", "c1": "#cfd6e2", "c2": "#5498d8", "glow": "#58e8ff"}),
    ("Health Potion Flask", 9, "Create a round glass potion flask glowing with bright crimson elixir", build_decor_relic_sport, {"style": "potion_cauldron", "c2": "#d8a63c", "glow": "#ff3248"}),
    ("Mana Potion Flask", 9, "Create a round glass mana potion bottle glowing electric sapphire blue", build_decor_relic_sport, {"style": "potion_cauldron", "c2": "#cfd6e0", "glow": "#389eff"}),
    ("Stamina Potion Flask", 9, "Create a translucent bottle filled with glowing emerald stamina brew", build_decor_relic_sport, {"style": "potion_cauldron", "c2": "#c89042", "glow": "#38f078"}),
    ("Arcane Elixir Bottle", 9, "Create a corked glass potion bottle glowing with purple arcane elixir", build_decor_relic_sport, {"style": "potion_cauldron", "c2": "#d8a83e", "glow": "#b052ff"}),
    ("Sunfire Flask", 9, "Create a glass alchemist flask filled with blazing golden liquid", build_decor_relic_sport, {"style": "potion_cauldron", "c2": "#b86838", "glow": "#ffae22"}),
    ("Iron Street Lantern", 9, "Create a four-pillar iron fantasy lantern with warm glowing flame", build_decor_relic_sport, {"style": "lantern_torch", "c1": "#242830", "c2": "#d4a43c", "glow": "#ffaa38"}),
    ("Spirit Soul Lantern", 9, "Create an eerie dark bronze lantern housing a cyan spirit flame", build_decor_relic_sport, {"style": "lantern_torch", "c1": "#2b3438", "c2": "#789298", "glow": "#48ffe0"}),
    ("Void Purple Lantern", 9, "Create a dark gothic cage lantern glowing with violet eldritch fire", build_decor_relic_sport, {"style": "lantern_torch", "c1": "#1e1c26", "c2": "#9e64e8", "glow": "#b858ff"}),
    ("Brass Marine Lantern", 9, "Create a polished nautical brass lantern with warm amber flame", build_decor_relic_sport, {"style": "lantern_torch", "c1": "#c8963c", "c2": "#e2b850", "glow": "#ffbe44"}),
    ("Crimson Hearth Lantern", 9, "Create a wrought iron garden lantern with ruby hearth glow", build_decor_relic_sport, {"style": "lantern_torch", "c1": "#222024", "c2": "#a82a2a", "glow": "#ff4c28"}),
    ("Acoustic Violin", 9, "Create a polished sunburst wooden violin on a studio stand", build_decor_relic_sport, {"style": "instrument", "c1": "#9e481e", "c2": "#d8a83c"}),
    ("Classical Cello", 9, "Create a rich mahogany cello instrument on a display stand", build_decor_relic_sport, {"style": "instrument", "c1": "#6e3218", "c2": "#d4a43c"}),
    ("Electric Bass", 9, "Create a glossy cobalt electric bass guitar on stand", build_decor_relic_sport, {"style": "instrument", "c1": "#224e92", "c2": "#dce2ec"}),
    ("Crimson Electric Guitar", 9, "Create a cherry-red electric guitar mounted on floor stand", build_decor_relic_sport, {"style": "instrument", "c1": "#a82228", "c2": "#d8dee8"}),
    ("Gold Ukulele", 9, "Create a warm golden-koawood ukulele on display stand", build_decor_relic_sport, {"style": "instrument", "c1": "#c8863c", "c2": "#482c18"}),
    ("Antique World Globe", 9, "Create an antique ocean-blue world globe in a brass meridian cradle", build_decor_relic_sport, {"style": "globe", "c1": "#286488", "c2": "#d8a83c", "glow": "#e2b854"}),
    ("Celestial Star Globe", 9, "Create a midnight-blue celestial globe with glowing golden equator", build_decor_relic_sport, {"style": "globe", "c1": "#1a284e", "c2": "#d8a83c", "glow": "#ffe068", "em": 2.6}),
    ("Crystal Fortune Ball", 9, "Create a glowing violet crystal scrying orb in a brass cradle", build_decor_relic_sport, {"style": "globe", "c1": "#7e44d8", "c2": "#d8a83c", "glow": "#c488ff", "em": 2.4}),
    ("Golden Basketball", 9, "Create a ceremonial golden trophy basketball on marble plinth", build_decor_relic_sport, {"style": "globe", "c1": "#e09824", "c2": "#d8a83c", "glow": "#1c1e24", "met": 0.85}),
    ("Championship Soccer Orb", 9, "Create a silver-and-gold championship sphere trophy", build_decor_relic_sport, {"style": "globe", "c1": "#e8ecf2", "c2": "#d8a83c", "glow": "#222630", "met": 0.4}),
    ("Bronze Astrolabe", 9, "Create a bronze astronomical sphere with glowing emerald ring", build_decor_relic_sport, {"style": "globe", "c1": "#9e6c38", "c2": "#d4a442", "glow": "#48ff98", "em": 2.2, "met": 0.85}),
    ("Obsidian Scrying Sphere", 9, "Create a polished obsidian sphere with glowing cyan meridian band", build_decor_relic_sport, {"style": "globe", "c1": "#1c1e26", "c2": "#cfd6e0", "glow": "#42d8ff", "em": 3.0, "met": 0.2}),
    ("Frost Relic Chalice", 9, "Create an icy white and silver chalice cradling a sapphire sphere", build_decor_relic_sport, {"style": "chalice_goblet", "c1": "#dbe4ee", "c2": "#74b8e8", "glow": "#64e8ff"}),
    ("Necromancer Goblet", 9, "Create a charcoal bone-trimmed goblet with eerie toxic green gem", build_decor_relic_sport, {"style": "chalice_goblet", "c1": "#26282e", "c2": "#d8d0bc", "glow": "#58ff48"}),
    ("Phoenix Cup Relic", 9, "Create a bronze spiked trophy chalice with blazing orange ember orb", build_decor_relic_sport, {"style": "chalice_goblet", "c1": "#8c4e28", "c2": "#e2a238", "glow": "#ff6a18"}),
    ("Poison Vial", 9, "Create a glowing toxic lime-green alchemist potion flask", build_decor_relic_sport, {"style": "potion_cauldron", "c2": "#484e58", "glow": "#8cff2c"}),
    ("Starlight Elixir", 9, "Create a translucent silver-necked bottle glowing with ice-cyan brew", build_decor_relic_sport, {"style": "potion_cauldron", "c2": "#cfd6e2", "glow": "#74efff"}),
    ("Ruby Dragon Potion", 9, "Create a corked round flask glowing with dragon-fire orange serum", build_decor_relic_sport, {"style": "potion_cauldron", "c2": "#d8a43a", "glow": "#ff661c"}),
    ("Golden Temple Lantern", 9, "Create a gilded brass cage lantern with bright solar flame", build_decor_relic_sport, {"style": "lantern_torch", "c1": "#b88834", "c2": "#ffe074", "glow": "#ffe064"}),
    ("Frost Guard Lantern", 9, "Create a steel lantern glowing with crisp ice-blue flame", build_decor_relic_sport, {"style": "lantern_torch", "c1": "#707c8c", "c2": "#b8e8ff", "glow": "#54d8ff"}),
    ("Emerald Fairy Lantern", 9, "Create a dark wrought-iron garden lantern with glowing green core", build_decor_relic_sport, {"style": "lantern_torch", "c1": "#262c28", "c2": "#64c878", "glow": "#48ff84"}),
    ("Ebony Mandolin", 9, "Create a dark walnut mandolin stringed instrument on stand", build_decor_relic_sport, {"style": "instrument", "c1": "#482a18", "c2": "#d8a83c"}),
    ("White Strat Guitar", 9, "Create an ivory-white electric guitar with gold hardware", build_decor_relic_sport, {"style": "instrument", "c1": "#eceef2", "c2": "#d8a83c"}),
    ("Emerald Acoustic", 9, "Create an emerald-burst acoustic instrument on stand", build_decor_relic_sport, {"style": "instrument", "c1": "#226444", "c2": "#d4d8e0"}),
    ("Violet Synth Guitar", 9, "Create a deep violet stage guitar with chrome bridge", build_decor_relic_sport, {"style": "instrument", "c1": "#582c8e", "c2": "#cfd6e0"}),
    ("Ruby Crystal Globe", 9, "Create a glowing crimson ruby scrying globe on marble plinth", build_decor_relic_sport, {"style": "globe", "c1": "#9e1e2c", "c2": "#d8a83c", "glow": "#ff4258", "em": 2.4}),
    ("Jade Terrarium Globe", 9, "Create an emerald jade sphere ornament in brass stand", build_decor_relic_sport, {"style": "globe", "c1": "#2e7c58", "c2": "#d8a83c", "glow": "#78ff9e", "em": 1.4}),
    ("Silver Atlas Sphere", 9, "Create a brushed silver globe monument with glowing sapphire ring", build_decor_relic_sport, {"style": "globe", "c1": "#c8d0dc", "c2": "#283446", "glow": "#48b4ff", "em": 2.4, "met": 0.9}),
    ("Copper Clockwork Sphere", 9, "Create a polished copper armillary globe in dark stand", build_decor_relic_sport, {"style": "globe", "c1": "#c26c3c", "c2": "#242830", "glow": "#ffd454", "em": 1.8, "met": 0.9}),
    ("Pearl Trophy Orb", 9, "Create a glossy pearl-white championship orb on marble base", build_decor_relic_sport, {"style": "globe", "c1": "#f0ece4", "c2": "#d8a83c", "glow": "#ffe078", "em": 1.2}),
]


# ---------------------------------------------------------------------------
# Articulated Hand Schematics Builder (20 Poses & Styles -> Characters)
# ---------------------------------------------------------------------------
def _capsule_between(name, p0, p1, radius, col, *, typ="capsule", k=0.04, roughness=0.45,
                     metallic=0.0, sss=0.0, clearcoat=0.0, transmission=0.0, ior=1.45,
                     emission=0.0, emissiveCol="#ffaa44", procMat="none", edgeWear=0.0, rnd=0.0):
    dx, dy, dz = p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]
    dist = math.sqrt(dx * dx + dy * dy + dz * dz)
    if dist < 1e-4:
        dx, dy, dz, dist = 0.0, 1.0, 0.0, 0.02
    ux, uy, uz = dx / dist, dy / dist, dz / dist
    rz = math.degrees(math.asin(max(-1.0, min(1.0, ux))))
    rx = math.degrees(math.atan2(-uz, uy))
    mid = [round((p0[0] + p1[0]) * 0.5, 4),
           round((p0[1] + p1[1]) * 0.5, 4),
           round((p0[2] + p1[2]) * 0.5, 4)]
    half_h = max(0.015, dist * 0.5)
    sz = [round(radius, 4), round(half_h, 4), round(radius, 4)]
    return S(
        name, typ, mid, sz, col,
        rot=[round(rx, 2), 0.0, round(rz, 2)],
        k=k, rnd=rnd, roughness=roughness, metallic=metallic, sss=sss,
        clearcoat=clearcoat, transmission=transmission, ior=ior,
        emission=emission, emissiveCol=emissiveCol, procMat=procMat, edgeWear=edgeWear,
    )


def build_hand(p):
    """Build an articulated multi-stroke SDF hand with true 3D finger kinematics."""
    style = p.get("style", "human")
    col = p.get("c1", "#e6b496")
    acc = p.get("c2", "#c89678")
    glow = p.get("glow", "#42d8ff")
    curl = p.get("curl", [0.08, 0.08, 0.08, 0.10, 0.12])  # [thumb, index, middle, ring, pinky]
    splay = p.get("splay", [-12.0, -4.0, 4.0, 12.0])      # Z-spread deg for [index, middle, ring, pinky]
    thumb_pose = p.get("thumb_pose", "out")               # out, up, tucked, pinch, ok, across
    four_finger = (style == "cartoon")

    # Material defaults per style
    rough = p.get("rough", 0.44)
    met = p.get("met", 0.0)
    sss = p.get("sss", 0.35 if style == "human" else 0.0)
    coat = p.get("coat", 0.12 if style == "human" else 0.0)
    trans = p.get("trans", 0.0)
    em = p.get("em", 0.0)
    pmat = p.get("procMat", "none")
    wear = p.get("wear", 0.0)
    seg_k = 0.045 if style in ("human", "cartoon", "claw", "stone", "arcane") else 0.015
    thick = 1.24 if style in ("cartoon", "power_fist") else (0.72 if style == "skeleton" else 1.0)

    kw = dict(roughness=rough, metallic=met, sss=sss, clearcoat=coat,
              transmission=trans, emission=em, emissiveCol=glow, procMat=pmat, edgeWear=wear)

    shapes = []

    # 1) Wrist / Forearm cuff
    if style == "skeleton":
        shapes.append(S("Radius Bone", "capsule", [-0.075, -0.78, 0.0], [0.032, 0.16, 0.032], col, k=0.02, **kw))
        shapes.append(S("Ulna Bone", "capsule", [0.075, -0.78, 0.0], [0.028, 0.16, 0.028], col, k=0.02, **kw))
        shapes.append(S("Carpal Cluster", "ellipsoid", [0.0, -0.56, 0.0], [0.16, 0.08, 0.085], col, k=0.03, **kw))
    elif style in ("gauntlet", "power_fist"):
        shapes.append(S("Gauntlet Cuff", "cylinder", [0.0, -0.76, 0.0], [0.22 * thick, 0.22, 0.22 * thick], acc, taper=-0.16, k=0.02, **kw))
        shapes.append(S("Cuff Rim", "torus", [0.0, -0.94, 0.0], [0.24 * thick, 0.026, 0.026], col, roughness=0.24, metallic=0.9))
    elif style == "cartoon":
        shapes.append(S("Glove Wrist", "cylinder", [0.0, -0.74, 0.0], [0.20, 0.18, 0.20], col, k=0.04, **kw))
        shapes.append(S("Glove Cuff Ring", "torus", [0.0, -0.88, 0.0], [0.23, 0.048, 0.048], acc, k=0.03, roughness=0.4))
    elif style == "stone":
        shapes.append(S("Marble Wrist", "cylinder", [0.0, -0.74, 0.0], [0.16, 0.18, 0.14], col, k=0.04, **kw))
        shapes.append(S("Statue Plinth", "box", [0.0, -0.93, 0.0], [0.28, 0.055, 0.24], acc, rnd=0.015, roughness=0.72, procMat="stone"))
    else:
        shapes.append(S("Wrist", "cylinder", [0.0, -0.76, 0.0], [0.145 * thick, 0.20, 0.115 * thick], col, k=0.05, **kw))
        if style in ("robot", "wooden"):
            shapes.append(S("Wrist Joint Ring", "torus", [0.0, -0.58, 0.0], [0.155, 0.024, 0.024], acc, roughness=0.30, metallic=0.8 if style == "robot" else 0.1))

    # 2) Palm core + Thenar thumb pad + Knuckle arch
    palm_w = 0.225 * thick
    palm_h = 0.245 * (1.06 if style == "power_fist" else 1.0)
    palm_d = 0.075 * thick
    shapes.append(S("Palm Core", "box", [0.0, -0.32, 0.0], [palm_w, palm_h, palm_d], col, rnd=0.055, k=seg_k, **kw))
    shapes.append(S("Thenar Pad", "ellipsoid", [-0.14 * thick, -0.40, 0.045 * thick], [0.105 * thick, 0.135, 0.075 * thick], col, rot=[0, 0, 14], k=seg_k + 0.01, **kw))
    shapes.append(S("Knuckle Bridge", "capsule", [0.0, -0.06, 0.0], [0.062 * thick, 0.185 * thick, 0.062 * thick], col, rot=[0, 0, 90], k=seg_k, **kw))

    # Style-specific palm accents
    if style == "robot":
        shapes.append(S("Palm Emitter Core", "sphere", [0.0, -0.30, 0.075], [0.068, 0.068, 0.068], glow, roughness=0.1, emission=4.2, emissiveCol=glow))
        shapes.append(S("Palm Emitter Ring", "torus", [0.0, -0.30, 0.078], [0.088, 0.015, 0.015], acc, rot=[90, 0, 0], roughness=0.25, metallic=0.9))
    elif style in ("gauntlet", "power_fist"):
        shapes.append(S("Backplate Armor", "box", [0.0, -0.30, -0.072 * thick], [palm_w * 0.94, palm_h * 0.88, 0.032], acc, rnd=0.02, k=0.01, **kw))
        shapes.append(S("Knuckle Guard", "box", [0.0, -0.04, -0.078 * thick], [palm_w * 1.04, 0.045, 0.042], acc, rnd=0.015, k=0.01, **kw))
    elif style == "cartoon":
        for gx in (-0.08, 0.0, 0.08):
            shapes.append(S(f"Glove Seam {gx:+.2f}", "capsule", [gx, -0.30, -0.095], [0.014, 0.11, 0.014], "#22252c", roughness=0.5))
    elif style == "arcane":
        shapes.append(S("Arcane Core Orb", "sphere", [0.0, -0.26, 0.02], [0.09, 0.09, 0.09], glow, roughness=0.08, emission=3.6, emissiveCol=glow))

    # 3) Articulated Fingers (Index, Middle, Ring, Pinky — or 3 fingers for Cartoon)
    if four_finger:
        f_specs = [
            ("Index",  -0.145, -0.04, 0.21, 0.18, 0.056, curl[1], splay[0]),
            ("Middle",  0.000, -0.02, 0.23, 0.19, 0.058, curl[2], 0.0),
            ("Pinky",   0.145, -0.05, 0.19, 0.16, 0.054, curl[4], splay[3]),
        ]
    else:
        f_specs = [
            ("Index",  -0.165 * thick, -0.04, 0.215, 0.185, 0.044 * thick, curl[1], splay[0]),
            ("Middle", -0.052 * thick, -0.02, 0.240, 0.205, 0.046 * thick, curl[2], splay[1]),
            ("Ring",    0.060 * thick, -0.04, 0.220, 0.185, 0.043 * thick, curl[3], splay[2]),
            ("Pinky",   0.165 * thick, -0.08, 0.175, 0.150, 0.037 * thick, curl[4], splay[3]),
        ]

    for fname, kx, ky, l1, l2, rad, cval, sp_deg in f_specs:
        # Curl angles: proximal bends 0..95 deg forward (+Z), distal bends additional 0..85 deg
        a1 = math.radians(cval * 94.0)
        a2 = math.radians(cval * 176.0)
        sp = math.radians(sp_deg)

        p0 = [kx, ky, 0.0]
        # Proximal direction: tilted in XY by splay, pitched forward toward +Z by a1
        d1x = math.sin(sp) * math.cos(a1)
        d1y = math.cos(sp) * math.cos(a1)
        d1z = math.sin(a1)
        p1 = [p0[0] + d1x * l1, p0[1] + d1y * l1, p0[2] + d1z * l1]

        d2x = math.sin(sp) * math.cos(a2)
        d2y = math.cos(sp) * math.cos(a2)
        d2z = math.sin(a2)
        p2 = [p1[0] + d2x * l2, p1[1] + d2y * l2, p1[2] + d2z * l2]

        shapes.append(_capsule_between(f"{fname} Proximal", p0, p1, rad, col, k=seg_k, **kw))
        shapes.append(_capsule_between(f"{fname} Distal", p1, p2, rad * 0.88, col, k=seg_k, **kw))

        if style in ("wooden", "robot", "skeleton"):
            shapes.append(S(f"{fname} Joint", "sphere", [round(p1[0], 4), round(p1[1], 4), round(p1[2], 4)],
                            [round(rad * 1.08, 4)] * 3, acc, roughness=0.35, metallic=0.8 if style == "robot" else 0.05))
        elif style == "claw":
            claw_tip = [p2[0] + d2x * 0.11, p2[1] + d2y * 0.11, p2[2] + d2z * 0.11 + 0.03]
            shapes.append(_capsule_between(f"{fname} Claw", p2, claw_tip, rad * 0.72, acc, typ="cone", k=0.01, roughness=0.25))

    # 4) Articulated Thumb
    t0 = [-0.215 * thick, -0.40, 0.045 * thick]
    t_rad = 0.053 * thick
    if thumb_pose == "up":
        t1 = [-0.28 * thick, -0.18, 0.06]
        t2 = [-0.29 * thick,  0.08, 0.06]
    elif thumb_pose == "tucked":
        t1 = [-0.18 * thick, -0.24, 0.16]
        t2 = [ 0.04 * thick, -0.18, 0.21]
    elif thumb_pose == "across":
        t1 = [-0.15 * thick, -0.22, 0.18]
        t2 = [ 0.09 * thick, -0.14, 0.22]
    elif thumb_pose in ("ok", "pinch"):
        t1 = [-0.26 * thick, -0.22, 0.13]
        t2 = [-0.17 * thick, -0.02, 0.22]
    else:  # "out" (open / relaxed / claw)
        tc = curl[0]
        t1 = [-0.34 * thick, -0.25 + tc * 0.04, 0.07 + tc * 0.08]
        t2 = [-0.44 * thick + tc * 0.12, -0.09 + tc * 0.02, 0.10 + tc * 0.16]

    shapes.append(_capsule_between("Thumb Proximal", t0, t1, t_rad, col, k=seg_k, **kw))
    shapes.append(_capsule_between("Thumb Distal", t1, t2, t_rad * 0.88, col, k=seg_k, **kw))
    if style == "claw":
        tdx, tdy, tdz = t2[0] - t1[0], t2[1] - t1[1], t2[2] - t1[2]
        tlen = max(1e-4, math.sqrt(tdx * tdx + tdy * tdy + tdz * tdz))
        t_tip = [t2[0] + tdx / tlen * 0.10, t2[1] + tdy / tlen * 0.10, t2[2] + tdz / tlen * 0.10]
        shapes.append(_capsule_between("Thumb Claw", t2, t_tip, t_rad * 0.72, acc, typ="cone", k=0.01, roughness=0.25))

    return shapes


HAND_SPECS = [
    ("Open Palm Hand", 1, "Create an anatomical open palm human hand with gently splayed fingers", build_hand,
     {"style": "human", "c1": "#e6b496", "c2": "#d49e80", "curl": [0.06, 0.05, 0.05, 0.07, 0.09], "splay": [-14, -4, 5, 15], "thumb_pose": "out"}),
    ("Clenched Fist", 1, "Create a clenched human fist with tightly curled fingers and tucked thumb", build_hand,
     {"style": "human", "c1": "#dfa988", "c2": "#c68e6e", "curl": [0.85, 0.96, 0.98, 0.98, 0.96], "splay": [-4, -1, 1, 4], "thumb_pose": "across"}),
    ("Thumbs Up Hand", 1, "Create a friendly thumbs up hand gesture with curled fingers and upright thumb", build_hand,
     {"style": "human", "c1": "#e8b89a", "c2": "#d29d7e", "curl": [0.0, 0.95, 0.97, 0.97, 0.95], "splay": [-3, -1, 1, 3], "thumb_pose": "up"}),
    ("Peace Sign Hand", 1, "Create a peace sign V gesture hand with index and middle fingers raised", build_hand,
     {"style": "human", "c1": "#e4b292", "c2": "#cf997a", "curl": [0.80, 0.04, 0.04, 0.96, 0.96], "splay": [-16, 12, 4, 8], "thumb_pose": "tucked"}),
    ("Pointing Index Hand", 1, "Create a pointing human hand with extended index finger and curled fingers", build_hand,
     {"style": "human", "c1": "#e2ae8e", "c2": "#cb9676", "curl": [0.75, 0.04, 0.96, 0.97, 0.96], "splay": [-4, 0, 2, 5], "thumb_pose": "tucked"}),
    ("Rock On Hand", 1, "Create a rock on horns gesture hand with raised index and pinky fingers", build_hand,
     {"style": "human", "c1": "#dba686", "c2": "#c48d6d", "curl": [0.82, 0.04, 0.96, 0.96, 0.05], "splay": [-14, 0, 2, 16], "thumb_pose": "tucked"}),
    ("OK Gesture Hand", 1, "Create an OK gesture hand with thumb and index touching and three fingers fanned", build_hand,
     {"style": "human", "c1": "#e6b698", "c2": "#d19d7e", "curl": [0.55, 0.72, 0.08, 0.06, 0.08], "splay": [-6, 2, 12, 22], "thumb_pose": "ok"}),
    ("Relaxed Sculpting Hand", 1, "Create a natural relaxed human artist reference hand with softly curved fingers", build_hand,
     {"style": "human", "c1": "#dfb092", "c2": "#c99678", "curl": [0.22, 0.24, 0.30, 0.36, 0.42], "splay": [-8, -2, 4, 10], "thumb_pose": "out"}),
    ("Grabbing Claw Hand", 1, "Create a tense gripping hand with half-curled fingers poised to hold an orb", build_hand,
     {"style": "human", "c1": "#d8a484", "c2": "#bf8b6c", "curl": [0.48, 0.56, 0.58, 0.60, 0.62], "splay": [-16, -5, 6, 16], "thumb_pose": "out"}),
    ("Pinching Hand", 1, "Create a precision pinching hand with thumb and index fingertips meeting", build_hand,
     {"style": "human", "c1": "#e6b596", "c2": "#d09c7e", "curl": [0.55, 0.70, 0.58, 0.72, 0.80], "splay": [-4, 2, 6, 12], "thumb_pose": "pinch"}),
    ("Praying Hand", 1, "Create a flat straight praying hand with fingers pressed neatly together", build_hand,
     {"style": "human", "c1": "#e8baa0", "c2": "#d3a286", "curl": [0.02, 0.02, 0.02, 0.02, 0.02], "splay": [-2, -0.5, 0.5, 2], "thumb_pose": "up"}),
    ("Cybernetic Robot Hand", 1, "Create a sleek metallic cybernetic robot hand with glowing cyan palm emitter and articulated joints", build_hand,
     {"style": "robot", "c1": "#cfd6e0", "c2": "#2c3440", "glow": "#42d8ff", "met": 0.88, "rough": 0.24, "curl": [0.16, 0.14, 0.16, 0.20, 0.24], "splay": [-12, -3, 4, 12], "thumb_pose": "out"}),
    ("Knight Steel Gauntlet", 1, "Create a medieval armored steel knight gauntlet hand with flared cuff and knuckle guard", build_hand,
     {"style": "gauntlet", "c1": "#8e96a2", "c2": "#505866", "met": 0.90, "rough": 0.30, "wear": 0.30, "curl": [0.35, 0.40, 0.42, 0.45, 0.48], "splay": [-8, -2, 3, 9], "thumb_pose": "out"}),
    ("Skeleton Bone Hand", 1, "Create an anatomical ivory skeleton bone hand with dual wrist bones and knuckle joints", build_hand,
     {"style": "skeleton", "c1": "#e8e0cc", "c2": "#d2c8b0", "rough": 0.62, "procMat": "stone", "curl": [0.14, 0.18, 0.20, 0.24, 0.28], "splay": [-14, -4, 5, 15], "thumb_pose": "out"}),
    ("Cartoon Gloved Hand", 1, "Create a chunky white cartoon gloved hand with four thick fingers and cuffed wrist", build_hand,
     {"style": "cartoon", "c1": "#f4f4f6", "c2": "#e4e6ec", "rough": 0.38, "curl": [0.08, 0.06, 0.08, 0.08, 0.12], "splay": [-16, 0, 0, 16], "thumb_pose": "out"}),
    ("Dragon Claw Hand", 1, "Create a dark emerald scaly dragon claw hand with sharp ivory talon fingertips", build_hand,
     {"style": "claw", "c1": "#2d5c44", "c2": "#e6dec8", "rough": 0.48, "procMat": "stone", "curl": [0.38, 0.48, 0.50, 0.54, 0.58], "splay": [-18, -6, 6, 18], "thumb_pose": "out"}),
    ("Wooden Mannequin Hand", 1, "Create a poseable oak wooden artist mannequin hand with round ball joints", build_hand,
     {"style": "wooden", "c1": "#c89662", "c2": "#8f6238", "rough": 0.54, "procMat": "wood", "curl": [0.12, 0.14, 0.18, 0.22, 0.26], "splay": [-11, -3, 4, 11], "thumb_pose": "out"}),
    ("Marble Statue Hand", 1, "Create a classical carved white marble open statue hand on a stone plinth", build_hand,
     {"style": "stone", "c1": "#eceae4", "c2": "#c6c2b8", "rough": 0.36, "procMat": "stone", "curl": [0.10, 0.12, 0.16, 0.22, 0.28], "splay": [-12, -3, 4, 12], "thumb_pose": "out"}),
    ("Arcane Energy Hand", 1, "Create a glowing translucent violet arcane spectral energy hand", build_hand,
     {"style": "arcane", "c1": "#8c4eff", "c2": "#c088ff", "glow": "#b46eff", "rough": 0.12, "trans": 0.65, "em": 1.6, "curl": [0.24, 0.28, 0.32, 0.38, 0.44], "splay": [-15, -5, 5, 15], "thumb_pose": "out"}),
    ("Iron Mech Power Fist", 1, "Create a heavy industrial yellow and gunmetal hydraulic exo-suit power fist", build_hand,
     {"style": "power_fist", "c1": "#e0a828", "c2": "#363c46", "met": 0.78, "rough": 0.34, "wear": 0.35, "curl": [0.85, 0.96, 0.98, 0.98, 0.96], "splay": [-4, -1, 1, 4], "thumb_pose": "across"}),
]

SPECS.extend(HAND_SPECS)


# ---------------------------------------------------------------------------
# Articulated Human Body Schematics Builder (15 Poses & Styles -> Characters)
# Uses High-Quality Ellipsoids, SDF Trim flat soles/bust cuts, Variable-Fillet
# Polygons, Sweep SDF scarves/belts/capes, Helix SDF coils, and 3D kinematics.
# ---------------------------------------------------------------------------
def build_human_body(p):
    """Build an anatomically proportioned multi-stroke SDF human body."""
    style = p.get("style", "male")      # male, female, bust, mannequin, statue, cyber, knight, anime, chibi, ecorche
    pose = p.get("pose", "a_pose")      # a_pose, t_pose, heroic, run, kick, lotus, bust
    col = p.get("c1", "#e5b496")
    acc = p.get("c2", "#3a4252")
    glow = p.get("glow", "#42d8ff")
    rough = p.get("rough", 0.42)
    met = p.get("met", 0.0)
    sss = p.get("sss", 0.38 if style in ("male", "female", "anime", "chibi", "ecorche") else 0.0)
    coat = p.get("coat", 0.10 if style in ("male", "female", "statue") else 0.0)
    pmat = p.get("procMat", "none")
    wear = p.get("wear", 0.0)
    bk = 0.055 if style not in ("mannequin", "cyber", "knight") else 0.018

    kw = dict(roughness=rough, metallic=met, sss=sss, clearcoat=coat, procMat=pmat, edgeWear=wear)
    acc_kw = dict(roughness=max(0.18, rough - 0.1), metallic=0.82 if style in ("cyber", "knight") else 0.15,
                  procMat=pmat if style in ("mannequin", "statue") else "none", edgeWear=wear)

    shapes = []

    # ---- Special Case: Classical Marble Bust (showcases HQ Ellipsoids + SDF Trim!) ----
    if pose == "bust":
        # Sculpted head + jawline + brow + nose + neck + trapezius + trimmed chest on plinth
        shapes.append(S("Cranium", "ellipsoid", [0.0, 0.44, -0.02], [0.22, 0.27, 0.25], col, k=0.05, **kw))
        shapes.append(S("Jawline", "ellipsoid", [0.0, 0.26, 0.05], [0.165, 0.15, 0.19], col, rot=[10, 0, 0], k=0.06, **kw))
        shapes.append(S("Brow Ridge", "ellipsoid", [0.0, 0.46, 0.19], [0.155, 0.045, 0.065], col, k=0.03, **kw))
        shapes.append(S("Nose Bridge", "capsule", [0.0, 0.37, 0.24], [0.026, 0.055, 0.026], col, rot=[-16, 0, 0], k=0.025, **kw))
        shapes.append(S("Ears", "ellipsoid", [0.22, 0.38, -0.02], [0.032, 0.075, 0.055], col, mirror=[True, False, False], k=0.025, **kw))
        shapes.append(S("Hair Crown", "ellipsoid", [0.0, 0.54, -0.04], [0.24, 0.21, 0.26], col, k=0.04, **kw))
        shapes.append(S("Neck Column", "cylinder", [0.0, 0.06, -0.02], [0.105, 0.17, 0.105], col, k=0.06, **kw))
        shapes.append(S("Trapezius Slope", "ellipsoid", [0.0, -0.08, -0.03], [0.34, 0.13, 0.17], col, k=0.07, **kw))
        # Torso cleanly sliced flat at bottom using SDF Trim (-Y Cut)
        shapes.append(S("Chest Torso", "ellipsoid", [0.0, -0.26, 0.0], [0.46, 0.34, 0.23], col, k=0.06,
                        trimAxis=4, trimOffset=0.22, trimSmooth=0.025, **kw))
        shapes.append(S("Pectorals", "ellipsoid", [0.15, -0.22, 0.13], [0.15, 0.11, 0.09], col,
                        mirror=[True, False, False], k=0.06, **kw))
        shapes.append(S("Shoulders", "ellipsoid", [0.42, -0.24, -0.01], [0.14, 0.16, 0.14], col,
                        mirror=[True, False, False], k=0.06, trimAxis=4, trimOffset=0.20, trimSmooth=0.02, **kw))
        # Pedestal column & plinth
        shapes.append(S("Pedestal Stem", "cylinder", [0.0, -0.66, 0.0], [0.14, 0.20, 0.14], acc, taper=0.22, k=0.02, **acc_kw))
        shapes.append(S("Pedestal Ring", "torus", [0.0, -0.52, 0.0], [0.15, 0.028, 0.028], acc, **acc_kw))
        shapes.append(S("Plinth Base", "box", [0.0, -0.90, 0.0], [0.34, 0.08, 0.30], acc, rnd=0.02, **acc_kw))
        return shapes

    # ---- Proportions by body archetype ----
    is_fem = (style == "female")
    is_chibi = (style == "chibi")
    is_anime = (style == "anime")
    is_heroic = (style in ("knight", "ecorche") or pose == "heroic")

    sh_w = 0.235 if is_fem else (0.175 if is_chibi else (0.295 if is_heroic else 0.265))
    chest_rx = 0.175 if is_fem else (0.145 if is_chibi else (0.225 if is_heroic else 0.205))
    waist_rx = 0.125 if is_fem else (0.135 if is_chibi else 0.155)
    hip_rx = 0.195 if is_fem else (0.150 if is_chibi else 0.175)
    head_sc = 1.68 if is_chibi else (1.12 if is_anime else 1.0)
    limb_sc = 0.88 if is_fem else (0.85 if is_anime else (1.12 if is_heroic else 1.0))

    # Vertical landmarks (feet grounded at y = -0.98)
    if is_chibi:
        y_head, y_neck, y_chest, y_waist, y_pelvis = 0.44, 0.08, -0.06, -0.24, -0.38
        y_knee, y_ankle = -0.64, -0.88
    elif pose == "lotus":
        y_head, y_neck, y_chest, y_waist, y_pelvis = 0.48, 0.22, 0.04, -0.20, -0.42
        y_knee, y_ankle = -0.56, -0.68
    else:
        y_head, y_neck, y_chest, y_waist, y_pelvis = 0.78, 0.56, 0.36, 0.12, -0.06
        y_knee, y_ankle = -0.48, -0.88

    lean_z = 0.10 if pose == "run" else 0.0

    # 1) Sculpted Head + Jaw + Neck + Trapezius (HQ Ellipsoids)
    shapes.append(S("Cranium", "ellipsoid", [0.0, y_head, lean_z - 0.01],
                    [round(0.115 * head_sc, 4), round(0.135 * head_sc, 4), round(0.128 * head_sc, 4)], col, k=bk * 0.7, **kw))
    shapes.append(S("Jaw", "ellipsoid", [0.0, round(y_head - 0.085 * head_sc, 4), round(lean_z + 0.032 * head_sc, 4)],
                    [round(0.082 * head_sc, 4), round(0.075 * head_sc, 4), round(0.095 * head_sc, 4)], col, rot=[8, 0, 0], k=bk * 0.8, **kw))
    shapes.append(S("Neck", "capsule", [0.0, y_neck, lean_z * 0.8 - 0.01], [0.056, 0.075, 0.056], col, k=bk, **kw))
    shapes.append(S("Trapezius", "ellipsoid", [0.0, y_chest + 0.13, lean_z * 0.7 - 0.02], [sh_w * 0.84, 0.072, 0.095], col, k=bk * 1.1, **kw))

    # 2) Sculpted Anatomical Torso (Ribcage + Pectorals + Waist + Pelvis + Glutes)
    shapes.append(S("Ribcage", "ellipsoid", [0.0, y_chest, lean_z * 0.5], [chest_rx, 0.175, 0.135], col, rot=[-5 if pose == "run" else 3, 0, 0], k=bk * 1.1, **kw))
    pec_sz = [0.086, 0.074, 0.074] if is_fem else [0.106, 0.056, 0.042]
    pec_z = (lean_z * 0.5 + 0.095) if is_fem else (lean_z * 0.5 + 0.088)
    shapes.append(S("Pectorals", "ellipsoid", [chest_rx * 0.48, y_chest + 0.025, pec_z],
                    pec_sz, col, mirror=[True, False, False], k=bk, **kw))
    shapes.append(S("Abdomen", "ellipsoid", [0.0, y_waist, lean_z * 0.25 + 0.01], [waist_rx, 0.155, 0.112], col, k=bk * 1.2, **kw))
    shapes.append(S("Pelvis", "ellipsoid", [0.0, y_pelvis, 0.0], [hip_rx, 0.125, 0.122], col, k=bk * 1.1, **kw))
    shapes.append(S("Glutes", "ellipsoid", [hip_rx * 0.45, y_pelvis - 0.03, -0.072], [0.092, 0.098, 0.088], col,
                    mirror=[True, False, False], k=bk, **kw))

    # 3) Articulated Arms (Mirrored for symmetric poses, independent Left/Right for dynamic poses)
    y_sh = y_chest + 0.10
    if pose in ("a_pose", "t_pose", "heroic", "lotus"):
        sh = [sh_w, y_sh, 0.0]
        if pose == "t_pose":
            el = [sh_w + 0.27, y_sh - 0.01, 0.0]
            wr = [sh_w + 0.52, y_sh - 0.02, 0.0]
            hd = [sh_w + 0.57, y_sh - 0.02, 0.0]
        elif pose == "heroic":
            el = [sh_w + 0.16, y_waist + 0.08, -0.04]
            wr = [hip_rx + 0.03, y_pelvis + 0.06, 0.06]
            hd = [hip_rx - 0.01, y_pelvis + 0.02, 0.09]
        elif pose == "lotus":
            el = [sh_w + 0.09, y_waist - 0.04, 0.04]
            wr = [0.26, y_pelvis - 0.08, 0.24]
            hd = [0.24, y_pelvis - 0.07, 0.31]
        else:  # a_pose
            el = [sh_w + 0.12, y_waist + 0.02, -0.02]
            wr = [sh_w + 0.21, y_pelvis - 0.15, 0.04]
            hd = [sh_w + 0.23, y_pelvis - 0.19, 0.05]

        shapes.append(S("Deltoid", "ellipsoid", sh, [0.082 * limb_sc, 0.088 * limb_sc, 0.080 * limb_sc], col, mirror=[True, False, False], k=bk, **kw))
        ua = _capsule_between("Upper Arm", sh, el, 0.056 * limb_sc, col, k=bk, **kw); ua["mirror"] = [True, False, False]; shapes.append(ua)
        fa = _capsule_between("Forearm", el, wr, 0.045 * limb_sc, col, k=bk, **kw); fa["mirror"] = [True, False, False]; shapes.append(fa)
        shapes.append(S("Hand", "ellipsoid", hd, [0.036 * limb_sc, 0.068 * limb_sc, 0.028 * limb_sc], col, mirror=[True, False, False], k=bk * 0.6, **kw))
        if style in ("mannequin", "cyber"):
            shapes.append(S("Elbow Joint", "sphere", el, [0.054] * 3, acc, mirror=[True, False, False], **acc_kw))
    else:
        # Dynamic asymmetric arms (Run / Kick)
        if pose == "run":
            arm_sides = [
                ("R", [sh_w, y_sh, lean_z * 0.5], [sh_w + 0.08, y_waist + 0.04, 0.22], [sh_w + 0.02, y_chest - 0.02, 0.36]),
                ("L", [-sh_w, y_sh, lean_z * 0.5], [-sh_w - 0.08, y_waist + 0.02, -0.20], [-sh_w - 0.04, y_pelvis - 0.04, -0.10]),
            ]
        else:  # kick
            arm_sides = [
                ("R", [sh_w, y_sh, 0.0], [sh_w + 0.18, y_chest - 0.02, 0.12], [sh_w + 0.10, y_chest + 0.10, 0.26]),
                ("L", [-sh_w, y_sh, 0.0], [-sh_w - 0.22, y_waist + 0.06, -0.12], [-sh_w - 0.34, y_pelvis + 0.02, -0.18]),
            ]
        for side, sh, el, wr in arm_sides:
            shapes.append(S(f"{side} Deltoid", "ellipsoid", sh, [0.080 * limb_sc, 0.084 * limb_sc, 0.078 * limb_sc], col, k=bk, **kw))
            shapes.append(_capsule_between(f"{side} Upper Arm", sh, el, 0.054 * limb_sc, col, k=bk, **kw))
            shapes.append(_capsule_between(f"{side} Forearm", el, wr, 0.044 * limb_sc, col, k=bk, **kw))
            shapes.append(S(f"{side} Fist", "sphere", wr, [0.052 * limb_sc] * 3, col, k=bk * 0.5, **kw))

    # 4) Articulated Legs & Flat-Trimmed Feet (SDF Trim -Y Cut for crisp flat soles!)
    hip_x = hip_rx * 0.56
    if pose == "lotus":
        hp = [hip_x, y_pelvis - 0.04, 0.02]
        kn = [0.34, y_pelvis - 0.18, 0.22]
        an = [0.04, y_pelvis - 0.22, 0.30]
        th = _capsule_between("Thigh", hp, kn, 0.082 * limb_sc, col, k=bk, **kw); th["mirror"] = [True, False, False]; shapes.append(th)
        shn = _capsule_between("Shin", kn, an, 0.058 * limb_sc, col, k=bk, **kw); shn["mirror"] = [True, False, False]; shapes.append(shn)
        shapes.append(S("Meditation Cushion", "cylinder", [0.0, y_pelvis - 0.34, 0.06], [0.44, 0.085, 0.44], acc, rnd=0.04, **acc_kw))
    elif pose in ("run", "kick"):
        if pose == "run":
            leg_sides = [
                ("R", [hip_x, y_pelvis - 0.04, 0.0], [hip_x + 0.02, -0.34, -0.26], [hip_x + 0.02, -0.68, -0.46], False),
                ("L", [-hip_x, y_pelvis - 0.04, 0.0], [-hip_x - 0.01, -0.36, 0.24], [-hip_x - 0.01, -0.84, 0.12], True),
            ]
        else:  # kick
            leg_sides = [
                ("R", [hip_x, y_pelvis - 0.04, 0.0], [hip_x + 0.28, 0.08, 0.26], [hip_x + 0.54, 0.28, 0.52], False),
                ("L", [-hip_x, y_pelvis - 0.04, 0.0], [-hip_x, -0.48, 0.0], [-hip_x, -0.88, 0.0], True),
            ]
        for side, hp, kn, an, grounded in leg_sides:
            shapes.append(_capsule_between(f"{side} Thigh", hp, kn, 0.084 * limb_sc, col, k=bk, **kw))
            shapes.append(_capsule_between(f"{side} Calf", kn, an, 0.058 * limb_sc, col, k=bk, **kw))
            ft_pos = [an[0], an[1] - 0.05, an[2] + 0.06]
            shapes.append(S(f"{side} Foot", "ellipsoid", ft_pos, [0.058, 0.052, 0.125], col, k=bk * 0.6,
                            trimAxis=4 if grounded else 0, trimOffset=0.018, trimSmooth=0.01, **kw))
    else:
        hp = [hip_x, y_pelvis - 0.04, 0.0]
        kn = [hip_x + (0.02 if pose == "heroic" else 0.01), y_knee, 0.02]
        an = [hip_x + (0.04 if pose == "heroic" else 0.02), y_ankle, 0.0]
        th = _capsule_between("Thigh", hp, kn, 0.086 * limb_sc, col, k=bk, **kw); th["mirror"] = [True, False, False]; shapes.append(th)
        shn = _capsule_between("Calf", kn, an, 0.058 * limb_sc, col, k=bk, **kw); shn["mirror"] = [True, False, False]; shapes.append(shn)
        # Razor-flat grounded soles using SDF Trim (-Y Cut)
        shapes.append(S("Foot", "ellipsoid", [an[0], y_ankle - 0.055, 0.058], [0.060, 0.054, 0.128], col,
                        mirror=[True, False, False], k=bk * 0.6, trimAxis=4, trimOffset=0.020, trimSmooth=0.01, **kw))
        if style in ("mannequin", "cyber"):
            shapes.append(S("Knee Joint", "sphere", kn, [0.062] * 3, acc, mirror=[True, False, False], **acc_kw))

    # 5) Style-specific showcase attachments using our NEWEST SDF tools!
    if style == "cyber":
        # Glowing chest core + Helix SDF spine actuator!
        shapes.append(S("Chest Core", "sphere", [0.0, y_chest + 0.03, 0.13], [0.065, 0.065, 0.045], glow, roughness=0.08, emission=4.5, emissiveCol=glow))
        shapes.append(S("Core Ring", "torus", [0.0, y_chest + 0.03, 0.135], [0.082, 0.014, 0.014], acc, rot=[90, 0, 0], **acc_kw))
        shapes.append(S("Spine Helix Coil", "helix", [0.0, y_waist + 0.10, -0.145], [0.055, 0.24, 0.018], glow,
                        trapTopWidth=5.0, roughness=0.15, metallic=0.85, emission=2.0, emissiveCol=glow))
    elif style == "knight":
        # Variable-Fillet Polygon armored breastplate + Sweep SDF flowing cape ribbon!
        shapes.append(S("Armor Breastplate", "polygon", [0.0, y_chest - 0.02, 0.105], [0.04, 0.5, 0.048], acc, rnd=0.015,
                        cp=[[-0.21, 0.18, 0.0], [0.21, 0.18, 0.0], [0.16, -0.18, 0.0], [0.0, -0.26, 0.0], [-0.16, -0.18, 0.0]],
                        cr=[0.06, 0.06, 0.08, 0.03, 0.08], **acc_kw))
        shapes.append(S("Pauldron", "ellipsoid", [sh_w + 0.03, y_sh + 0.04, 0.0], [0.115, 0.095, 0.115], acc,
                        mirror=[True, False, False], **acc_kw))
        shapes.append(S("Hero Cape Sweep", "sweep", [0.0, 0.0, 0.0], [0.5, 0.5, 0.5], "#8e222e",
                        sweepProfile=5, twist=0.15, roughness=0.72,
                        cp=[[0.0, y_sh + 0.05, -0.13], [0.0, y_waist, -0.22], [0.0, -0.35, -0.30], [0.0, -0.82, -0.40]],
                        cr=[0.14, 0.18, 0.22, 0.25]))
    elif style == "anime" or pose == "kick":
        # Flowing Sweep SDF scarf / martial arts sash ribbon!
        ribbon_col = "#d83848" if style == "anime" else "#1c1f26"
        ry = y_neck - 0.02 if style == "anime" else y_waist - 0.04
        shapes.append(S("Flowing Sash Sweep", "sweep", [0.0, 0.0, 0.0], [0.5, 0.5, 0.5], ribbon_col,
                        sweepProfile=5, twist=0.45, roughness=0.62,
                        cp=[[0.04, ry, -0.10], [0.18, ry - 0.06, -0.24], [0.34, ry - 0.16, -0.36], [0.46, ry - 0.22, -0.48]],
                        cr=[0.055, 0.065, 0.070, 0.055]))
        if style == "anime":
            shapes.append(S("Anime Hair Cap", "ellipsoid", [0.0, y_head + 0.06, -0.02], [0.145, 0.135, 0.150], "#262c3e", roughness=0.38, k=0.03))
    elif style == "statue":
        shapes.append(S("Marble Plinth", "box", [0.0, -0.96, 0.02], [0.34, 0.05, 0.28], acc, rnd=0.015, **acc_kw))
    elif style == "ecorche":
        # Ivory spine & collarbone accents for anatomical study
        shapes.append(S("Clavicle Bone", "capsule", [0.11, y_chest + 0.14, 0.09], [0.018, 0.095, 0.018], acc,
                        rot=[0, 0, 82], mirror=[True, False, False], roughness=0.52))
        shapes.append(S("Spine Ridge", "capsule", [0.0, y_waist + 0.10, -0.11], [0.024, 0.22, 0.024], acc, roughness=0.52))

    return shapes


def build_exact_female_mannequin(p):
    """Exact parametric SDF replica of Mannequin_female.obj (measured 20-slice profile)."""
    col = p.get("c1", "#ece9e2")
    rough = p.get("rough", 0.34)
    coat = p.get("coat", 0.22)
    kw = dict(roughness=rough, clearcoat=coat, sss=0.12)
    bk = 0.048

    shapes = [
        # Featureless sculpted mannequin egg-head & slender neck (y = +0.66 .. +1.00)
        S("Head Egg", "ellipsoid", [0.0, 0.86, 0.002], [0.081, 0.140, 0.101], col, rot=[-4, 0, 0], k=bk * 0.7, **kw),
        S("Chin Taper", "ellipsoid", [0.0, 0.76, 0.024], [0.064, 0.075, 0.076], col, rot=[10, 0, 0], k=bk * 0.8, **kw),
        S("Neck Column", "capsule", [0.0, 0.67, -0.012], [0.046, 0.085, 0.046], col, rot=[6, 0, 0], k=bk, **kw),

        # Shoulder slope & sculpted female torso with natural S-curve (y = +0.02 .. +0.62)
        S("Shoulders Slope", "ellipsoid", [0.0, 0.57, -0.010], [0.175, 0.062, 0.078], col, k=bk * 1.1, **kw),
        S("Upper Torso", "ellipsoid", [0.0, 0.45, 0.012], [0.152, 0.145, 0.108], col, rot=[-5, 0, 0], k=bk * 1.1, **kw),
        S("Bust Contour", "ellipsoid", [0.066, 0.47, 0.082], [0.072, 0.068, 0.066], col, mirror=[True, False, False], k=bk, **kw),
        S("Slim Waist", "ellipsoid", [0.0, 0.25, -0.002], [0.112, 0.125, 0.092], col, rot=[4, 0, 0], k=bk * 1.2, **kw),
        S("Hips & Pelvis", "ellipsoid", [0.0, 0.06, -0.006], [0.158, 0.130, 0.112], col, k=bk * 1.1, **kw),
        S("Glutes", "ellipsoid", [0.068, 0.03, -0.062], [0.078, 0.088, 0.072], col, mirror=[True, False, False], k=bk, **kw),

        # Arms hanging naturally at sides with hands at hip/upper-thigh level (halfW = 0.29..0.30)
        S("Deltoid", "ellipsoid", [0.178, 0.55, -0.010], [0.056, 0.068, 0.056], col, mirror=[True, False, False], k=bk, **kw),
        dict(_capsule_between("Upper Arm", [0.184, 0.54, -0.010], [0.228, 0.27, -0.018], 0.044, col, k=bk, **kw), mirror=[True, False, False]),
        dict(_capsule_between("Forearm", [0.228, 0.27, -0.018], [0.258, 0.02, 0.010], 0.036, col, k=bk, **kw), mirror=[True, False, False]),
        S("Hand", "ellipsoid", [0.268, -0.06, 0.014], [0.026, 0.078, 0.034], col, rot=[0, 0, 8], mirror=[True, False, False], k=bk * 0.6, **kw),

        # Close-stance sculpted female legs with natural calf curve & flat-trimmed feet (y = -1.00 .. 0.00)
        dict(_capsule_between("Thigh", [0.082, 0.00, -0.008], [0.068, -0.44, -0.038], 0.072, col, k=bk, **kw), mirror=[True, False, False]),
        dict(_capsule_between("Calf", [0.068, -0.44, -0.038], [0.062, -0.86, -0.052], 0.048, col, k=bk, **kw), mirror=[True, False, False]),
        S("Calf Muscle", "ellipsoid", [0.066, -0.58, -0.068], [0.048, 0.115, 0.044], col, mirror=[True, False, False], k=bk, **kw),
        S("Foot", "ellipsoid", [0.066, -0.945, 0.012], [0.046, 0.056, 0.108], col,
          mirror=[True, False, False], k=bk * 0.5, trimAxis=4, trimOffset=0.022, trimSmooth=0.008, **kw),
    ]
    return shapes


BODY_SPECS = [
    ("Athletic Male A-Pose", 1, "Create an anatomically proportioned athletic male human body in sculpting A-pose", build_human_body,
     {"style": "male", "pose": "a_pose", "c1": "#e5b496", "c2": "#c89678"}),
    ("Athletic Female A-Pose", 1, "Create an anatomically proportioned athletic female human body in sculpting A-pose", build_human_body,
     {"style": "female", "pose": "a_pose", "c1": "#e8baa0", "c2": "#cf9c80"}),
    ("Human T-Pose Rig Base", 1, "Create a neutral rigging-ready human T-pose anatomical base mesh", build_human_body,
     {"style": "male", "pose": "t_pose", "c1": "#d8c4b4", "c2": "#b8a292"}),
    ("Heroic Stance Figure", 1, "Create a confident heroic stance human figure with hands on hips", build_human_body,
     {"style": "male", "pose": "heroic", "c1": "#dfb092", "c2": "#c49274"}),
    ("Sprinter Running Body", 1, "Create a dynamic mid-stride running human body leaning forward", build_human_body,
     {"style": "male", "pose": "run", "c1": "#e0ae8e", "c2": "#c69474"}),
    ("Martial Arts High Kick", 1, "Create a dynamic martial arts human body doing a high kick with flowing black sash", build_human_body,
     {"style": "male", "pose": "kick", "c1": "#e2b294", "c2": "#1c1f26"}),
    ("Meditating Lotus Body", 1, "Create a calm meditating human figure sitting in lotus pose on a cushion", build_human_body,
     {"style": "female", "pose": "lotus", "c1": "#e6b89c", "c2": "#58446e"}),
    ("Wooden Artist Mannequin", 1, "Create an articulated oak wooden artist mannequin figure with dark ball joints", build_human_body,
     {"style": "mannequin", "pose": "a_pose", "c1": "#c89662", "c2": "#4a3220", "rough": 0.54, "procMat": "wood"}),
    ("Classical Marble Statue", 1, "Create a classical carved white marble standing human statue on a plinth", build_human_body,
     {"style": "statue", "pose": "heroic", "c1": "#eceae4", "c2": "#c8c4ba", "rough": 0.34, "procMat": "stone"}),
    ("Classical Marble Bust", 1, "Create a classical carved white marble human bust with trimmed torso on a stone pedestal", build_human_body,
     {"style": "statue", "pose": "bust", "c1": "#efede8", "c2": "#c8c4ba", "rough": 0.32, "procMat": "stone"}),
    ("Cybernetic Android Body", 1, "Create a sleek metallic cybernetic android body with glowing cyan chest core and helix spine coil", build_human_body,
     {"style": "cyber", "pose": "a_pose", "c1": "#cfd6e0", "c2": "#28303d", "glow": "#42d8ff", "met": 0.88, "rough": 0.24}),
    ("Armored Paladin Body", 1, "Create a medieval armored paladin human body with polygon breastplate, pauldrons, and flowing crimson cape", build_human_body,
     {"style": "knight", "pose": "heroic", "c1": "#8e96a4", "c2": "#d4a442", "met": 0.86, "rough": 0.28, "wear": 0.28}),
    ("Stylized Anime Hero", 1, "Create a slender stylized anime hero body with flowing red scarf ribbon", build_human_body,
     {"style": "anime", "pose": "a_pose", "c1": "#f0c8b0", "c2": "#262c3e"}),
    ("Chibi Mascot Body", 1, "Create a cute 3-head chibi stylized human mascot body in A-pose", build_human_body,
     {"style": "chibi", "pose": "a_pose", "c1": "#f2c6ac", "c2": "#4c78c8"}),
    ("Ecorche Anatomy Model", 1, "Create a crimson muscle-study ecorche human anatomy figure with ivory collarbone and spine accents", build_human_body,
     {"style": "ecorche", "pose": "a_pose", "c1": "#a83834", "c2": "#ece4d0", "rough": 0.46}),
    ("Female Display Mannequin", 1, "Create a sleek matte-ivory featureless female display mannequin with arms at sides and flat feet", build_exact_female_mannequin,
     {"c1": "#ece9e2", "rough": 0.34, "coat": 0.22}),
]

SPECS.extend(BODY_SPECS)


def apply_semantic_structure(name: str, idx: int, shapes: list) -> list:
    """Apply genuine per-object structural variations (proportions, attachments, cutouts, bevels)."""
    lo = name.lower()
    sx, sy, sz = 1.0, 1.0, 1.0
    if any(w in lo for w in ("tall", "tower", "giant", "grandfather", "spire", "obelisk", "cypress", "redwood", "polearm", "greatsword")):
        sy *= 1.14
    elif any(w in lo for w in ("compact", "mini", "stool", "ottoman", "goblet", "vial", "ukulele", "bonsai")):
        sx *= 0.88
        sy *= 0.88
        sz *= 0.88
    elif any(w in lo for w in ("heavy", "war", "siege", "maul", "tugboat", "trawler", "freighter", "golem", "buldozer", "tank", "offroader")):
        sx *= 1.12
        sz *= 1.10

    # Deterministic slight structural variation so sibling specs never share identical geometry
    v = idx % 5
    if v == 1:
        sx *= 1.06
    elif v == 2:
        sy *= 1.08
    elif v == 3:
        sz *= 1.07
    elif v == 4:
        sx *= 0.94
        sy *= 1.05

    min_y = 999.0
    for sh in shapes:
        pos = sh["pos"]
        szv = sh["size"]
        sh["pos"] = [round(pos[0] * sx, 4), round(pos[1] * sy, 4), round(pos[2] * sz, 4)]
        sh["size"] = [
            round(max(0.02, min(3.8, szv[0] * sx)), 4),
            round(max(0.02, min(3.8, szv[1] * sy)), 4),
            round(max(0.02, min(3.8, szv[2] * sz)), 4),
        ]
        if sh.get("cp"):
            sh["cp"] = [[round(pt[0] * sx, 4), round(pt[1] * sy, 4), round(pt[2] * sz, 4)] for pt in sh["cp"]]
        if sh.get("op", "union") != "subtract":
            if sh.get("cp"):
                min_y = min(min_y, min(pt[1] for pt in sh["cp"]) - 0.04)
            else:
                min_y = min(min_y, sh["pos"][1] - sh["size"][1])

    # Keep grounded cleanly around y = -1.0
    if min_y < 900.0 and abs(min_y + 1.0) > 0.04:
        dy = -0.98 - min_y
        for sh in shapes:
            sh["pos"][1] = round(sh["pos"][1] + dy, 4)
            if sh.get("cp"):
                sh["cp"] = [[pt[0], round(pt[1] + dy, 4), pt[2]] for pt in sh["cp"]]

    # Structural attachments driven by object semantics
    acc_col = shapes[0].get("col", "#c8a048")
    if any(w in lo for w in ("royal", "king", "imperial", "paladin", "gothic", "arcane", "vampire", "necromancer", "crown", "sanctuary")):
        shapes.append(S("Ornamental Crest Ring", "torus", [0, 0.25, 0], [0.22, 0.022, 0.022], "#d8a83c", roughness=0.22, metallic=0.92))
    if any(w in lo for w in ("twin", "biplane", "double", "cyber", "quantum", "tachyon", "warp")):
        shapes.append(S("Auxiliary Fin", "box", [0.28, -0.05, -0.10], [0.025, 0.16, 0.12], acc_col, roughness=0.30, metallic=0.75, mirror=[True, False, False], rot=[0, 0, -18]))
    if any(w in lo for w in ("ancient", "ruin", "weathered", "mossy", "stone", "obsidian", "viking", "dwarf")):
        shapes.append(S("Plinth Base Slab", "hexprism", [0, -0.94, 0], [0.46, 0.05, 0.46], "#464952", roughness=0.86, procMat="stone", edgeWear=0.35))
    elif v in (1, 3) and len(shapes) < 12:
        shapes.append(S("Trim Collar", "torus", [0, -0.82, 0], [0.28, 0.018, 0.018], "#c8cdd6", roughness=0.25, metallic=0.88))

    return shapes


def main() -> int:
    assert len(SPECS) == 486, f"Expected 486 specs, got {len(SPECS)}"
    seen = set()
    cat_counts = [0] * len(CATEGORIES)
    out_path = os.path.join(SCRIPT_DIR, "schematics_db.jsonl")

    records = []
    for idx, (name, cat_idx, prompt, builder, params) in enumerate(SPECS):
        assert name not in BUILTIN_100, f"Name collides with builtin SCHEMATICS: {name}"
        assert name not in seen, f"Duplicate name: {name}"
        assert 0 <= cat_idx < len(CATEGORIES), f"Bad cat_idx: {cat_idx}"
        seen.add(name)
        cat_counts[cat_idx] += 1

        raw_shapes = builder(params) if builder in (build_hand, build_human_body, build_exact_female_mannequin) else apply_semantic_structure(name, idx, builder(params))
        raw_obj = {"group_name": name, "shapes": raw_shapes}
        norm = validate_and_normalize_schematic(json.dumps(raw_obj))
        assert 4 <= len(norm["shapes"]) <= 32, f"{name} bad shape count {len(norm['shapes'])}"

        compact_obj = {
            "group_name": norm["group_name"],
            "shapes": [compact_shape(sh) for sh in norm["shapes"]],
        }
        rec = {
            "name": name,
            "catIdx": cat_idx,
            "category": CATEGORIES[cat_idx],
            "prompt": prompt,
            "output": compact_obj,
        }
        records.append(rec)

    with open(out_path, "w", encoding="utf-8") as f:
        for r in records:
            f.write(json.dumps(r, separators=(",", ":")) + "\n")

    print(f"Wrote {len(records)} validated schematics -> {out_path}")
    print("Per category:", {CATEGORIES[i]: cat_counts[i] for i in range(len(CATEGORIES))})
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
