#!/usr/bin/env python3
"""Isolated local TripoSR Image-to-3D worker CLI for BlendRay."""

import argparse
import os
import sys
import traceback


def fail(code: int, msg: str) -> None:
    single = " ".join(str(msg).strip().splitlines())
    sys.stderr.write(f"ERROR: {single}\n")
    sys.stderr.flush()
    sys.exit(code)


def main() -> None:
    parser = argparse.ArgumentParser(description="BlendRay local TripoSR Image-to-3D worker")
    parser.add_argument("--image", required=True, help="Path to input 2D image (.png/.jpg)")
    parser.add_argument("--out", required=True, help="Output .glb mesh path")
    parser.add_argument("--device", default="cuda", choices=["cuda", "cpu"], help="Execution device")
    parser.add_argument("--no-remove-bg", action="store_true", help="Skip rembg foreground extraction")
    parser.add_argument("--mc-resolution", type=int, default=256, help="Marching cubes resolution (default: 256)")
    args = parser.parse_args()

    if not os.path.isfile(args.image):
        fail(2, f"Input image not found: {args.image}")

    out_dir = os.path.dirname(os.path.abspath(args.out))
    if out_dir:
        os.makedirs(out_dir, exist_ok=True)

    try:
        import numpy as np
        from PIL import Image
        import torch
    except ImportError as exc:
        fail(3, f"Missing core Python dependency ({exc}). Activate plugins/ai_worker/.venv and install requirements.txt.")

    try:
        from tsr.system import TSR
        from tsr.utils import remove_background, resize_foreground
    except ImportError as exc:
        fail(3, f"TripoSR package ('tsr') not installed in this Python environment ({exc}). See plugins/ai_worker/README.md.")

    device = args.device
    if device == "cuda" and not torch.cuda.is_available():
        sys.stdout.write("INFO: CUDA unavailable, falling back to CPU.\n")
        sys.stdout.flush()
        device = "cpu"

    try:
        img = Image.open(args.image)
    except Exception as exc:
        fail(2, f"Failed to open input image '{args.image}': {exc}")

    sys.stdout.write("STAGE:preprocessing\n")
    sys.stdout.flush()
    try:
        if not args.no_remove_bg:
            try:
                import rembg
                rembg_sess = rembg.new_session()
                img = remove_background(img, rembg_sess)
                img = resize_foreground(img, 0.85)
            except ImportError:
                sys.stdout.write("INFO: rembg not installed; using raw image without background removal.\n")
                sys.stdout.flush()
                if img.mode != "RGB":
                    img = img.convert("RGB")
        if img.mode == "RGBA":
            arr = np.array(img).astype(np.float32) / 255.0
            rgb = arr[:, :, :3] * arr[:, :, 3:4] + (1.0 - arr[:, :, 3:4]) * 0.5
            img = Image.fromarray((rgb * 255.0).clip(0, 255).astype(np.uint8))
        elif img.mode != "RGB":
            img = img.convert("RGB")
    except Exception as exc:
        fail(2, f"Image preprocessing failed: {exc}")

    sys.stdout.write("STAGE:loading_model\n")
    sys.stdout.flush()
    try:
        model = TSR.from_pretrained(
            "stabilityai/TripoSR",
            config_name="config.yaml",
            weight_name="model.ckpt",
        )
        model.renderer.set_chunk_size(8192)
        model.to(device)
    except Exception as exc:
        msg = str(exc).lower()
        if "connection" in msg or "404" in msg or "not found" in msg or "huggingface" in msg or "ckpt" in msg:
            fail(4, f"TripoSR model weights missing or could not be loaded: {exc}")
        fail(4, f"Failed to initialize TripoSR model: {exc}")

    sys.stdout.write("STAGE:generating\n")
    sys.stdout.flush()
    try:
        with torch.no_grad():
            scene_codes = model([img], device=device)
            meshes = model.extract_mesh(
                scene_codes,
                has_vertex_color=True,
                resolution=max(64, min(384, args.mc_resolution)),
            )
    except Exception as exc:
        msg = str(exc).lower()
        if "out of memory" in msg or "cuda error" in msg:
            fail(5, "CUDA out of memory (~6 GB VRAM recommended). Retry with CPU mode or close other GPU apps.")
        fail(1, f"TripoSR inference failed: {exc}")

    if not meshes:
        fail(1, "TripoSR returned an empty mesh list.")

    sys.stdout.write("STAGE:exporting\n")
    sys.stdout.flush()
    try:
        meshes[0].export(args.out)
    except Exception as exc:
        fail(1, f"Failed to export GLB '{args.out}': {exc}\n{traceback.format_exc()}")

    if not os.path.isfile(args.out):
        fail(1, f"Output GLB was not written: {args.out}")

    sys.stdout.write(f"DONE:{os.path.abspath(args.out)}\n")
    sys.stdout.flush()


if __name__ == "__main__":
    main()
