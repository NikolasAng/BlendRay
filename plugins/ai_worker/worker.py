#!/usr/bin/env python3
"""Isolated local TripoSR Image-to-3D worker CLI for BlendRay."""

import argparse
import importlib.util
import os
import sys
import traceback
import types

_SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
_TRIPOSR_DIR = os.path.join(_SCRIPT_DIR, "TripoSR")
for _p in (_TRIPOSR_DIR, _SCRIPT_DIR):
    if os.path.isdir(_p) and _p not in sys.path:
        sys.path.insert(0, _p)


def fail(code: int, msg: str) -> None:
    single = " ".join(str(msg).strip().splitlines())
    sys.stderr.write(f"ERROR: {single}\n")
    sys.stderr.flush()
    sys.exit(code)


def _has_spec(name: str) -> bool:
    try:
        return importlib.util.find_spec(name) is not None
    except Exception:
        return False


def _ensure_torchmcubes() -> None:
    if _has_spec("torchmcubes"):
        return
    shim = types.ModuleType("torchmcubes")
    if _has_spec("mcubes"):
        import mcubes
        import torch

        def marching_cubes(density, threshold: float):
            arr = density.detach().cpu().numpy() if hasattr(density, "detach") else density
            verts, faces = mcubes.marching_cubes(arr, threshold)
            verts = verts[:, [2, 1, 0]]
            return (
                torch.from_numpy(verts.copy()).float(),
                torch.from_numpy(faces.copy()).long(),
            )

        shim.marching_cubes = marching_cubes
        sys.modules["torchmcubes"] = shim
    elif _has_spec("skimage"):
        from skimage.measure import marching_cubes as _sk_mc
        import torch

        def marching_cubes(density, threshold: float):
            arr = density.detach().cpu().numpy() if hasattr(density, "detach") else density
            verts, faces, _, _ = _sk_mc(arr, level=threshold)
            verts = verts[:, [2, 1, 0]]
            return (
                torch.from_numpy(verts.copy()).float(),
                torch.from_numpy(faces.copy()).long(),
            )

        shim.marching_cubes = marching_cubes
        sys.modules["torchmcubes"] = shim


def run_check() -> int:
    required = [
        "numpy",
        "PIL",
        "torch",
        "trimesh",
        "einops",
        "omegaconf",
        "huggingface_hub",
        "transformers",
        "tsr",
    ]
    missing = [m for m in required if not _has_spec(m)]
    has_mc = _has_spec("torchmcubes") or _has_spec("mcubes") or _has_spec("skimage")
    if not has_mc:
        missing.append("PyMCubes")
    if missing:
        sys.stdout.write("CHECK:MISSING:" + ",".join(missing) + "\n")
        sys.stdout.flush()
        return 3
    cuda_ok = False
    try:
        import torch
        cuda_ok = bool(torch.cuda.is_available())
    except Exception:
        cuda_ok = False
    sys.stdout.write(f"CHECK:OK:cuda={1 if cuda_ok else 0}\n")
    sys.stdout.flush()
    return 0


def _remap_vit_state_dict(ckpt: dict, model_keys: set) -> dict:
    old_prefix = "image_tokenizer.model.encoder.layer."
    new_prefix = "image_tokenizer.model.layers."
    expects_new = any(k.startswith(new_prefix) for k in model_keys)
    has_old = any(k.startswith(old_prefix) for k in ckpt.keys())
    if not (expects_new and has_old):
        return ckpt

    layer_map = (
        (".attention.attention.query.", ".attention.q_proj."),
        (".attention.attention.key.", ".attention.k_proj."),
        (".attention.attention.value.", ".attention.v_proj."),
        (".attention.output.dense.", ".attention.o_proj."),
        (".intermediate.dense.", ".mlp.fc1."),
        (".output.dense.", ".mlp.fc2."),
        (".layernorm_before.", ".layernorm_before."),
        (".layernorm_after.", ".layernorm_after."),
    )
    remapped = {}
    for k, v in ckpt.items():
        nk = k
        if k.startswith(old_prefix):
            rest = k[len(old_prefix):]
            layer_idx, sep, tail = rest.partition(".")
            if sep:
                dot_tail = "." + tail
                for src_pat, dst_pat in layer_map:
                    if dot_tail.startswith(src_pat):
                        suffix = dot_tail[len(src_pat):]
                        nk = f"{new_prefix}{layer_idx}{dst_pat}{suffix}"
                        break
        remapped[nk] = v
    return remapped


def _load_tsr_model(repo_id: str, config_name: str, weight_name: str, tsr_cls):
    import torch
    from huggingface_hub import hf_hub_download
    from omegaconf import OmegaConf

    if os.path.isdir(repo_id):
        config_path = os.path.join(repo_id, config_name)
        weight_path = os.path.join(repo_id, weight_name)
    else:
        config_path = hf_hub_download(repo_id=repo_id, filename=config_name)
        weight_path = hf_hub_download(repo_id=repo_id, filename=weight_name)

    cfg = OmegaConf.load(config_path)
    OmegaConf.resolve(cfg)
    model = tsr_cls(cfg)
    ckpt = torch.load(weight_path, map_location="cpu", weights_only=False)
    ckpt = _remap_vit_state_dict(ckpt, set(model.state_dict().keys()))
    model.load_state_dict(ckpt, strict=True)
    return model


def main() -> None:
    parser = argparse.ArgumentParser(description="BlendRay local TripoSR Image-to-3D worker")
    parser.add_argument("--check", action="store_true", help="Probe installed dependencies & CUDA availability and exit")
    parser.add_argument("--image", required=False, help="Path to input 2D image (.png/.jpg)")
    parser.add_argument("--out", required=False, help="Output .glb mesh path")
    parser.add_argument("--device", default="cuda", choices=["cuda", "cpu"], help="Execution device")
    parser.add_argument("--no-remove-bg", action="store_true", help="Skip rembg foreground extraction")
    parser.add_argument("--mc-resolution", type=int, default=256, help="Marching cubes resolution (default: 256)")
    args = parser.parse_args()

    if args.check:
        sys.exit(run_check())

    if not args.image or not args.out:
        fail(2, "--image and --out are required unless --check is specified.")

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
        fail(3, f"Missing core Python dependency ({exc}). Run setup_venv.ps1 inside plugins/ai_worker.")

    _ensure_torchmcubes()

    try:
        from tsr.system import TSR
        from tsr.utils import remove_background, resize_foreground, to_gradio_3d_orientation
    except ImportError as exc:
        fail(3, f"TripoSR package ('tsr') not installed in this Python environment ({exc}). Run plugins/ai_worker/setup_venv.ps1 or see plugins/ai_worker/README.md.")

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
            has_alpha = (img.mode == "RGBA" and img.getextrema()[3][0] < 255)
            if has_alpha:
                img = resize_foreground(img, 0.85)
            else:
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
        model = _load_tsr_model(
            "stabilityai/TripoSR",
            "config.yaml",
            "model.ckpt",
            TSR,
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
        mesh_out = to_gradio_3d_orientation(meshes[0])
        mesh_out.export(args.out)
    except Exception as exc:
        fail(1, f"Failed to export GLB '{args.out}': {exc}\n{traceback.format_exc()}")

    if not os.path.isfile(args.out):
        fail(1, f"Output GLB was not written: {args.out}")

    sys.stdout.write(f"DONE:{os.path.abspath(args.out)}\n")
    sys.stdout.flush()


if __name__ == "__main__":
    main()
