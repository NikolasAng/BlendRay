#!/usr/bin/env python3
"""Multi-Axis External Reward Critic for BlendRay Verifier-Grounded Self-Learning.

Combines:
1. Geometric verification (connected_components, grounding error, shape/primitive/CSG/material diversity)
2. 4-View silhouette & visual contrast analysis (via PIL + NumPy on rendered PNGs)
3. Optional Vision-Language alignment critic (SigLIP / CLIP via HuggingFace transformers)
"""

import argparse
import json
import math
import os
import sys
from typing import Optional

import numpy as np
from PIL import Image


def _clamp(v: float, lo: float = 0.0, hi: float = 1.0) -> float:
    return max(lo, min(hi, float(v)))


def score_geometry(metrics: dict) -> tuple[float, float, list[str]]:
    if not metrics or not metrics.get("ok"):
        err = metrics.get("error", "invalid scene") if metrics else "missing metrics"
        return 0.0, 0.0, [f"compile failed: {err}"]

    feedback = []
    shape_count = int(metrics.get("shape_count", 0))
    solid_count = int(metrics.get("solid_count", 0))
    sub_count = int(metrics.get("subtract_count", 0))
    smooth_count = int(metrics.get("smooth_blend_count", 0))
    mir_count = int(metrics.get("mirror_count", 0))
    arr_count = int(metrics.get("array_count", 0))
    prim_cnt = int(metrics.get("unique_primitives", 0))
    mat_div = int(metrics.get("material_diversity", 0))
    comps = int(metrics.get("connected_components", 99))
    float_parts = int(metrics.get("floating_parts", 0))
    ground_err = float(metrics.get("ground_error", 1.0))
    aspect = float(metrics.get("bbox_aspect_ratio", 10.0))

    cov = metrics.get("coverage") or {}
    cov_vals = [float(cov.get(k, 0.0)) for k in ("front", "iso", "side", "top")]
    max_cov = max(cov_vals) if cov_vals else 0.0

    hard_gate = 1.0
    if shape_count < 4 or shape_count > 40 or solid_count < 3 or max_cov < 0.015:
        hard_gate = 0.0
    if comps > 1:
        # Keep non-zero differentiation between 1 floating part vs 5 for DPO preference margins,
        # while strictly disqualifying disconnected objects from sft_eligible.
        hard_gate *= _clamp(0.62 - 0.14 * (comps - 2), 0.15, 0.62)
        feedback.append(f"{comps} disconnected components ({float_parts} floating parts)")

    # Subscores
    conn_score = 1.0 if comps == 1 else _clamp(1.0 - 0.35 * (comps - 1))
    if ground_err > 0.08:
        feedback.append(f"not grounded cleanly (ground_error={ground_err:.2f})")
    ground_score = _clamp(1.0 - max(0.0, ground_err - 0.02) * 2.2)

    if shape_count < 6:
        feedback.append(f"low shape detail ({shape_count} parts)")
    detail_score = _clamp((shape_count - 2) / 10.0) * 0.55 + _clamp((prim_cnt - 1) / 4.0) * 0.45

    craft_hits = (1 if sub_count > 0 else 0) + (1 if smooth_count > 0 else 0) + (1 if mir_count > 0 else 0) + (1 if arr_count > 0 else 0)
    craft_score = _clamp(craft_hits / 3.0)

    if mat_div < 2:
        feedback.append("low material/color diversity")
    mat_score = _clamp((mat_div - 1) / 3.0) * 0.75 + (0.25 if (metrics.get("has_emission") or metrics.get("has_transmission")) else 0.0)

    if aspect > 4.5:
        feedback.append(f"extreme aspect ratio ({aspect:.1f}:1)")
    aspect_score = 1.0 if aspect <= 3.2 else _clamp(1.0 - (aspect - 3.2) * 0.22)

    geo = (
        0.28 * conn_score
        + 0.16 * ground_score
        + 0.24 * detail_score
        + 0.12 * craft_score
        + 0.12 * mat_score
        + 0.08 * aspect_score
    )
    return hard_gate, _clamp(geo * hard_gate), feedback


def score_aesthetic_from_pngs(eval_dir: str, metrics: dict) -> tuple[float, dict, list[str]]:
    cov = metrics.get("coverage") or {}
    cf = float(cov.get("front", 0.0))
    ci = float(cov.get("iso", 0.0))
    cs = float(cov.get("side", 0.0))
    ct = float(cov.get("top", 0.0))
    mean_cov = 0.25 * (cf + ci + cs + ct)
    feedback = []

    if mean_cov < 0.02:
        feedback.append("nearly invisible silhouette across views")
        cov_bal = _clamp(mean_cov / 0.02) * 0.25
    elif mean_cov <= 0.08:
        cov_bal = 0.25 + 0.75 * ((mean_cov - 0.02) / 0.06)
    elif mean_cov <= 0.52:
        cov_bal = 1.0
    else:
        cov_bal = _clamp(1.0 - (mean_cov - 0.52) / 0.38, 0.25, 1.0)

    view_consistency = _clamp(min(cf, cs) / max(0.015, max(cf, cs)))
    if view_consistency < 0.35 and max(cf, cs) > 0.05:
        feedback.append("flat 2D side silhouette")

    rgb_std = 0.0
    iso_path = os.path.join(eval_dir, "view_iso.png")
    if os.path.isfile(iso_path):
        try:
            arr = np.asarray(Image.open(iso_path).convert("RGB"), dtype=np.float32) / 255.0
            bg = (arr[0, 0] + arr[0, -1] + arr[-1, 0] + arr[-1, -1]) * 0.25
            fg_mask = np.abs(arr - bg).sum(axis=2) > 0.14
            if int(fg_mask.sum()) > 32:
                fg_px = arr[fg_mask]
                rgb_std = float(fg_px.std(axis=0).mean())
        except Exception:
            rgb_std = 0.0

    contrast_score = _clamp(rgb_std / 0.16)
    if rgb_std > 0.0 and rgb_std < 0.05:
        feedback.append("flat monochrome surface shading")

    aesthetic = _clamp(0.40 * cov_bal + 0.35 * view_consistency + 0.25 * contrast_score)
    details = {
        "mean_coverage": round(mean_cov, 4),
        "view_consistency": round(view_consistency, 4),
        "fg_rgb_std": round(rgb_std, 4),
    }
    return aesthetic, details, feedback


class VisionCritic:
    """Frozen external SigLIP / CLIP multi-view visual alignment scorer."""

    def __init__(self, model_name: str = "google/siglip-base-patch16-224", mode: str = "auto"):
        self.model_name = model_name
        self.mode = mode  # "auto" | "on" | "off"
        self._loaded = False
        self._failed = False
        self._model = None
        self._processor = None

    def available(self) -> bool:
        if self.mode == "off" or self._failed:
            return False
        if self._loaded:
            return True
        try:
            import torch  # noqa: F401
            from transformers import AutoModel, AutoProcessor

            local_only = self.mode == "auto"
            self._processor = AutoProcessor.from_pretrained(self.model_name, local_files_only=local_only)
            self._model = AutoModel.from_pretrained(self.model_name, local_files_only=local_only)
            self._model.eval()
            self._loaded = True
            return True
        except Exception:
            self._failed = True
            return False

    def score_views(self, view_paths: list[str], prompt: str) -> Optional[float]:
        if not self.available():
            return None
        imgs = []
        for vp in view_paths:
            if os.path.isfile(vp):
                try:
                    imgs.append(Image.open(vp).convert("RGB"))
                except Exception:
                    pass
        if not imgs:
            return None

        import torch

        texts = [
            f"a clean 3D studio render of {prompt}",
            "a floating disconnected broken grey primitive",
            "an empty blank grey background",
            "a deformed abstract flat blob",
        ]
        try:
            inputs = self._processor(text=texts, images=imgs, padding="max_length", truncation=True, return_tensors="pt")
            with torch.no_grad():
                outputs = self._model(**inputs)
                logits = outputs.logits_per_image  # [num_views, 4]
                probs = torch.sigmoid(logits) if "siglip" in self.model_name.lower() else torch.softmax(logits, dim=-1)
                pos = float(probs[:, 0].mean().item())
                neg = float(probs[:, 1:].mean().item())
                margin = _clamp(0.5 + (pos - neg) * 1.4, 0.0, 1.0)
                return round(margin, 4)
        except Exception:
            return None


def score_candidate(eval_dir: str, prompt: str, vision_critic: Optional[VisionCritic] = None) -> dict:
    mpath = os.path.join(eval_dir, "metrics.json")
    if not os.path.isfile(mpath):
        res = {
            "ok": False,
            "reward": 0.0,
            "geo_score": 0.0,
            "aesthetic_score": 0.0,
            "vision_score": None,
            "sft_eligible": False,
            "connected_components": 99,
            "feedback": ["missing metrics.json"],
        }
        return res

    with open(mpath, "r", encoding="utf-8") as f:
        metrics = json.load(f)

    hard_gate, geo_score, fb_geo = score_geometry(metrics)
    aes_score, aes_det, fb_aes = score_aesthetic_from_pngs(eval_dir, metrics)
    feedback = fb_geo + fb_aes

    vis_score = None
    if hard_gate > 0.0 and vision_critic is not None:
        vdict = metrics.get("views") or {}
        vpaths = [vdict[k] for k in ("iso", "front", "side", "top") if k in vdict]
        vis_score = vision_critic.score_views(vpaths, prompt)

    if vis_score is not None:
        raw_r = 0.42 * geo_score + 0.23 * (aes_score * hard_gate) + 0.35 * (vis_score * hard_gate)
    else:
        raw_r = 0.62 * geo_score + 0.38 * (aes_score * hard_gate)

    reward = round(_clamp(raw_r), 4)
    comps = int(metrics.get("connected_components", 99))
    cov = metrics.get("coverage") or {}
    min_cov = min(float(cov.get(k, 0.0)) for k in ("front", "iso", "side", "top"))
    sft_ok = bool(
        metrics.get("ok")
        and hard_gate >= 0.99
        and comps == 1
        and int(metrics.get("shape_count", 0)) >= 5
        and min_cov >= 0.015
    )

    out = {
        "ok": bool(metrics.get("ok")),
        "group_name": metrics.get("group_name", ""),
        "reward": reward,
        "hard_gate": round(hard_gate, 4),
        "geo_score": round(geo_score, 4),
        "aesthetic_score": round(aes_score, 4),
        "vision_score": vis_score,
        "sft_eligible": sft_ok,
        "connected_components": comps,
        "shape_count": int(metrics.get("shape_count", 0)),
        "aesthetic_details": aes_det,
        "feedback": feedback,
    }
    with open(os.path.join(eval_dir, "score.json"), "w", encoding="utf-8") as sf:
        json.dump(out, sf, indent=2)
    return out


def main() -> int:
    parser = argparse.ArgumentParser(description="Score an evaluated BlendRay SDF candidate directory")
    parser.add_argument("--eval-dir", required=True, help="Directory created by BlendRay --eval-sdf-json")
    parser.add_argument("--prompt", required=True, help="Original object prompt")
    parser.add_argument("--vision", default="auto", choices=["auto", "on", "off"], help="SigLIP vision critic mode")
    parser.add_argument("--vision-model", default="google/siglip-base-patch16-224")
    args = parser.parse_args()

    critic = VisionCritic(model_name=args.vision_model, mode=args.vision)
    res = score_candidate(args.eval_dir, args.prompt, critic)
    print(json.dumps(res, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
