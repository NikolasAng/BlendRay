#!/usr/bin/env python3
"""Isolated local & optional cloud Image-to-3D worker CLI for BlendRay."""

import argparse
import base64
import importlib.util
import json
import os
import sys
import time
import traceback
import types
import urllib.error
import urllib.request

_SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
_TRIPOSR_DIR = os.path.join(_SCRIPT_DIR, "TripoSR")
_HUNYUAN_DIR = os.path.join(_SCRIPT_DIR, "Hunyuan3D-2")
for _p in (_HUNYUAN_DIR, _TRIPOSR_DIR, _SCRIPT_DIR):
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
    hy3d_ok = 1 if (_has_spec("hy3dgen") and _has_spec("diffusers")) else 0
    bake_ok = 1 if (_has_spec("xatlas") and _has_spec("moderngl")) else 0
    if missing:
        sys.stdout.write(f"CHECK:MISSING:{','.join(missing)}:hy3d={hy3d_ok}:bake={bake_ok}\n")
        sys.stdout.flush()
        return 3
    cuda_ok = False
    try:
        import torch
        cuda_ok = bool(torch.cuda.is_available())
    except Exception:
        cuda_ok = False
    sys.stdout.write(f"CHECK:OK:cuda={1 if cuda_ok else 0}:hy3d={hy3d_ok}:bake={bake_ok}\n")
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


def _upscale_small_sprite(img, smooth_aa: bool = False, min_edge: int = 512):
    from PIL import Image, ImageFilter
    import numpy as np

    w, h = img.size
    upscaled = False
    if 0 < max(w, h) < 384:
        upscaled = True
        scale = float(min_edge) / float(max(w, h))
        nw, nh = max(1, int(round(w * scale))), max(1, int(round(h * scale)))
        if img.mode == "RGBA":
            arr = np.array(img).astype(np.float32) / 255.0
            a = arr[:, :, 3:4]
            premult = np.concatenate([arr[:, :, :3] * a, a], axis=-1)
            up = Image.fromarray((premult * 255.0).clip(0, 255).astype(np.uint8), mode="RGBA").resize(
                (nw, nh), Image.Resampling.LANCZOS
            )
            uarr = np.array(up).astype(np.float32) / 255.0
            ua = np.maximum(uarr[:, :, 3:4], 1e-4)
            rgb = np.where(uarr[:, :, 3:4] > 0.01, np.clip(uarr[:, :, :3] / ua, 0.0, 1.0), 0.0)
            rgba = np.concatenate([rgb, uarr[:, :, 3:4]], axis=-1)
            img = Image.fromarray((rgba * 255.0).clip(0, 255).astype(np.uint8), mode="RGBA")
        else:
            img = img.resize((nw, nh), Image.Resampling.LANCZOS)

    if smooth_aa and upscaled:
        if img.mode == "RGBA":
            arr = np.array(img).astype(np.float32) / 255.0
            rgb = Image.fromarray((arr[:, :, :3] * 255.0).clip(0, 255).astype(np.uint8), mode="RGB").filter(
                ImageFilter.GaussianBlur(radius=0.8)
            )
            alpha = Image.fromarray((arr[:, :, 3] * 255.0).clip(0, 255).astype(np.uint8), mode="L").filter(
                ImageFilter.GaussianBlur(radius=0.6)
            )
            r_arr = np.array(rgb)
            a_arr = np.array(alpha)[:, :, None]
            img = Image.fromarray(np.concatenate([r_arr, a_arr], axis=-1), mode="RGBA")
        else:
            img = img.filter(ImageFilter.GaussianBlur(radius=0.8))
    return img


def _preprocess_image(image_path: str, remove_bg: bool, smooth_aa: bool = False):
    import numpy as np
    from PIL import Image

    try:
        img = Image.open(image_path)
    except Exception as exc:
        fail(2, f"Failed to open input image '{image_path}': {exc}")

    sys.stdout.write("STAGE:preprocessing\n")
    sys.stdout.flush()
    try:
        if remove_bg:
            has_alpha = (img.mode == "RGBA" and img.getextrema()[3][0] < 255)
            if has_alpha:
                from tsr.utils import resize_foreground
                img = _upscale_small_sprite(img, smooth_aa=smooth_aa)
                img = resize_foreground(img, 0.85)
            else:
                try:
                    import rembg
                    from tsr.utils import remove_background, resize_foreground
                    rembg_sess = rembg.new_session()
                    img = remove_background(img, rembg_sess)
                    img = _upscale_small_sprite(img, smooth_aa=smooth_aa)
                    img = resize_foreground(img, 0.85)
                except ImportError:
                    sys.stdout.write("INFO: rembg/tsr.utils not installed; using raw image.\n")
                    sys.stdout.flush()
                    img = _upscale_small_sprite(img, smooth_aa=smooth_aa)
                    if img.mode != "RGB":
                        img = img.convert("RGB")
        else:
            img = _upscale_small_sprite(img, smooth_aa=smooth_aa)

        if img.mode == "RGBA":
            arr = np.array(img).astype(np.float32) / 255.0
            rgb = arr[:, :, :3] * arr[:, :, 3:4] + (1.0 - arr[:, :, 3:4]) * 0.5
            img = Image.fromarray((rgb * 255.0).clip(0, 255).astype(np.uint8))
        elif img.mode != "RGB":
            img = img.convert("RGB")
        return img
    except Exception as exc:
        fail(2, f"Image preprocessing failed: {exc}")


def _to_front_y_up(mesh):
    import numpy as np
    import trimesh

    # Canonical TripoSR (+X front, +Y right, +Z up) -> BlendRay (+X right, +Y up, +Z front)
    mesh.apply_transform(trimesh.transformations.rotation_matrix(-np.pi / 2.0, [1, 0, 0]))
    mesh.apply_transform(trimesh.transformations.rotation_matrix(-np.pi / 2.0, [0, 1, 0]))
    return mesh


def _smooth_vertex_colors(mesh, colors_float, passes: int = 3, alpha: float = 0.35):
    import numpy as np
    from scipy.sparse import coo_matrix

    n = len(colors_float)
    if n == 0 or len(mesh.edges_unique) == 0 or passes <= 0:
        return colors_float
    edges = np.asarray(mesh.edges_unique, dtype=np.int64)
    rows = np.concatenate([edges[:, 0], edges[:, 1]])
    cols = np.concatenate([edges[:, 1], edges[:, 0]])
    data = np.ones(len(rows), dtype=np.float32)
    adj = coo_matrix((data, (rows, cols)), shape=(n, n)).tocsr()
    deg = np.maximum(np.asarray(adj.sum(axis=1)).ravel(), 1.0).astype(np.float32)
    c = colors_float.astype(np.float32).copy()
    for _ in range(passes):
        nbr_avg = (adj @ c) / deg[:, None]
        c = c * (1.0 - alpha) + nbr_avg * alpha
    return np.clip(c, 0.0, 1.0)


def _run_triposr(args) -> None:
    import numpy as np
    import torch
    import trimesh
    from PIL import Image
    from scipy.ndimage import gaussian_filter

    _ensure_torchmcubes()
    try:
        from tsr.system import TSR
        from tsr.utils import scale_tensor
    except ImportError as exc:
        fail(3, f"TripoSR package ('tsr') not installed ({exc}). Run 'Install AI Worker (One-Time)' or plugins/ai_worker/setup_venv.ps1.")

    device = args.device
    if device == "cuda" and not torch.cuda.is_available():
        sys.stdout.write("INFO: CUDA unavailable, falling back to CPU.\n")
        sys.stdout.flush()
        device = "cpu"

    smooth = max(0.0, min(1.0, float(args.smooth)))
    if args.smooth_iters == 0:
        smooth = 0.0
    res = max(64, min(384, int(args.mc_resolution)))

    img = _preprocess_image(args.image, not args.no_remove_bg, smooth_aa=(smooth >= 0.4))

    sys.stdout.write("STAGE:loading_model\n")
    sys.stdout.flush()
    try:
        model = _load_tsr_model("stabilityai/TripoSR", "config.yaml", "model.ckpt", TSR)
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
            scene_code = scene_codes[0]
            model.set_marching_cubes_resolution(res)
            grid_pts = scale_tensor(
                model.isosurface_helper.grid_vertices.to(device),
                model.isosurface_helper.points_range,
                (-model.renderer.cfg.radius, model.renderer.cfg.radius),
            )
            density = model.renderer.query_triplane(model.decoder, grid_pts, scene_code)["density_act"]
            if smooth > 0.0:
                sigma = (0.7 + 2.1 * smooth) * (float(res) / 256.0)
                d_np = density.detach().cpu().numpy().reshape(res, res, res).astype(np.float32)
                d_smooth = gaussian_filter(d_np, sigma=sigma, mode="nearest")
                density = torch.from_numpy(d_smooth.reshape(-1)).to(device=device, dtype=density.dtype)

            v_pos, t_pos_idx = model.isosurface_helper(-(density - 25.0))
            v_pos = scale_tensor(
                v_pos,
                model.isosurface_helper.points_range,
                (-model.renderer.cfg.radius, model.renderer.cfg.radius),
            )
            mesh = trimesh.Trimesh(
                vertices=v_pos.cpu().numpy(),
                faces=t_pos_idx.cpu().numpy(),
                process=True,
            )
    except Exception as exc:
        msg = str(exc).lower()
        if "out of memory" in msg or "cuda error" in msg:
            fail(5, "CUDA out of memory (~6 GB VRAM recommended). Retry with CPU mode or close other GPU apps.")
        fail(1, f"TripoSR inference failed: {exc}")

    if len(mesh.vertices) == 0 or len(mesh.faces) == 0:
        fail(1, "TripoSR returned an empty mesh list.")

    if smooth > 0.0:
        sys.stdout.write("STAGE:smoothing\n")
        sys.stdout.flush()
        try:
            parts = mesh.split(only_watertight=False)
            if len(parts) > 1:
                max_faces = max(len(p.faces) for p in parts)
                min_keep = max(4, int(max_faces * 0.015))
                kept = [p for p in parts if len(p.faces) >= min_keep]
                if kept:
                    mesh = kept[0] if len(kept) == 1 else trimesh.util.concatenate(kept)
                    mesh.process(validate=True)
        except Exception as exc:
            sys.stdout.write(f"INFO: Island cleanup skipped ({exc}).\n")
            sys.stdout.flush()

        taubin_iters = max(10, int(round((16.0 + 44.0 * smooth) * (float(res) / 256.0))))
        try:
            trimesh.smoothing.filter_taubin(mesh, lamb=0.5, nu=-0.53, iterations=taubin_iters)
        except Exception as exc:
            sys.stdout.write(f"INFO: Taubin smoothing skipped ({exc}).\n")
            sys.stdout.flush()

    baked_ok = False
    if args.bake_texture:
        if _has_spec("xatlas") and _has_spec("moderngl"):
            sys.stdout.write("STAGE:baking\n")
            sys.stdout.flush()
            try:
                from tsr.bake_texture import bake_texture
                bake_out = bake_texture(mesh, model, scene_code, max(256, min(2048, args.tex_resolution)))
                tex_img = Image.fromarray((bake_out["colors"] * 255.0).clip(0, 255).astype(np.uint8)).transpose(
                    Image.FLIP_TOP_BOTTOM
                )
                mat = trimesh.visual.material.PBRMaterial(
                    baseColorTexture=tex_img,
                    metallicFactor=0.0,
                    roughnessFactor=0.85,
                )
                vis = trimesh.visual.TextureVisuals(uv=bake_out["uvs"], material=mat)
                mesh = trimesh.Trimesh(
                    vertices=mesh.vertices[bake_out["vmapping"]],
                    faces=bake_out["indices"],
                    visual=vis,
                    process=False,
                )
                baked_ok = True
            except Exception as exc:
                sys.stdout.write(f"INFO: UV texture baking failed ({exc}); using smoothed vertex colors.\n")
                sys.stdout.flush()
        else:
            sys.stdout.write("INFO: xatlas/moderngl not installed; using smoothed vertex colors.\n")
            sys.stdout.flush()

    if not baked_ok:
        try:
            with torch.no_grad():
                v_t = torch.from_numpy(np.asarray(mesh.vertices, dtype=np.float32)).to(device)
                cols = model.renderer.query_triplane(model.decoder, v_t, scene_code)["color"].cpu().numpy()
                if smooth >= 0.4:
                    cols = _smooth_vertex_colors(mesh, cols, passes=3, alpha=0.35)
                rgba = np.concatenate(
                    [(cols * 255.0).clip(0, 255).astype(np.uint8), np.full((len(cols), 1), 255, dtype=np.uint8)],
                    axis=1,
                )
                mesh.visual = trimesh.visual.ColorVisuals(mesh=mesh, vertex_colors=rgba)
        except Exception as exc:
            fail(1, f"Failed to query TripoSR surface colors: {exc}")

    sys.stdout.write("STAGE:exporting\n")
    sys.stdout.flush()
    try:
        mesh = _to_front_y_up(mesh)
        _ = mesh.vertex_normals
        mesh.export(args.out)
    except Exception as exc:
        fail(1, f"Failed to export GLB '{args.out}': {exc}\n{traceback.format_exc()}")


def _run_hunyuan3d(args) -> None:
    import numpy as np
    import torch
    import trimesh
    from PIL import Image

    try:
        from hy3dgen.shapegen import Hunyuan3DDiTFlowMatchingPipeline
    except ImportError as exc:
        fail(3, f"Hunyuan3D add-on ('hy3dgen') not installed ({exc}). Click 'Install Hunyuan3D Add-on' or run plugins/ai_worker/setup_hunyuan.ps1.")

    device = args.device
    if device == "cuda" and not torch.cuda.is_available():
        sys.stdout.write("INFO: CUDA unavailable, falling back to CPU for Hunyuan3D.\n")
        sys.stdout.flush()
        device = "cpu"

    try:
        img = Image.open(args.image)
    except Exception as exc:
        fail(2, f"Failed to open input image '{args.image}': {exc}")

    sys.stdout.write("STAGE:preprocessing\n")
    sys.stdout.flush()
    if not args.no_remove_bg and not (img.mode == "RGBA" and img.getextrema()[3][0] < 255):
        try:
            import rembg
            img = rembg.remove(img)
        except Exception:
            pass
    if img.mode != "RGBA" and img.mode != "RGB":
        img = img.convert("RGB")

    sys.stdout.write("STAGE:loading_model\n")
    sys.stdout.flush()
    try:
        pipe = Hunyuan3DDiTFlowMatchingPipeline.from_pretrained(
            "tencent/Hunyuan3D-2mini",
            subfolder="hunyuan3d-dit-v2-mini",
        )
        if hasattr(pipe, "to"):
            pipe.to(device)
    except Exception as exc:
        fail(4, f"Failed to load Hunyuan3D-2mini model: {exc}")

    sys.stdout.write("STAGE:generating\n")
    sys.stdout.flush()
    try:
        with torch.no_grad():
            res = pipe(image=img)
        mesh = res[0] if isinstance(res, (list, tuple)) else res
    except Exception as exc:
        msg = str(exc).lower()
        if "out of memory" in msg or "cuda error" in msg:
            fail(5, "CUDA out of memory for Hunyuan3D-2mini (~6-8 GB VRAM recommended). Retry with CPU or Cloud API.")
        fail(1, f"Hunyuan3D inference failed: {exc}")

    try:
        from hy3dgen.texgen import Hunyuan3DPaintPipeline
        sys.stdout.write("STAGE:baking\n")
        sys.stdout.flush()
        tex_pipe = Hunyuan3DPaintPipeline.from_pretrained("tencent/Hunyuan3D-2mini")
        mesh = tex_pipe(mesh, image=img)
    except Exception:
        pass

    sys.stdout.write("STAGE:exporting\n")
    sys.stdout.flush()
    try:
        if isinstance(mesh, trimesh.Trimesh):
            mesh.export(args.out)
        else:
            mesh.export(args.out)
    except Exception as exc:
        fail(1, f"Failed to export Hunyuan3D GLB '{args.out}': {exc}")


def _http_json(url: str, method: str = "GET", headers: dict = None, body_bytes: bytes = None, timeout: int = 60) -> dict:
    req = urllib.request.Request(url, data=body_bytes, method=method)
    for k, v in (headers or {}).items():
        req.add_header(k, v)
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            raw = resp.read().decode("utf-8", errors="replace")
            return json.loads(raw) if raw else {}
    except urllib.error.HTTPError as exc:
        err_body = exc.read().decode("utf-8", errors="replace")
        if exc.code in (401, 403):
            fail(6, f"Cloud API authentication failed (HTTP {exc.code}). Check your API key.")
        if exc.code == 429:
            fail(6, f"Cloud API rate limit / quota exceeded (HTTP 429): {err_body[:160]}")
        fail(6, f"Cloud API error (HTTP {exc.code}): {err_body[:180]}")
    except Exception as exc:
        fail(6, f"Cloud API network error: {exc}")


def _download_file(url: str, out_path: str, timeout: int = 120) -> None:
    try:
        with urllib.request.urlopen(url, timeout=timeout) as resp, open(out_path, "wb") as f:
            while True:
                chunk = resp.read(65536)
                if not chunk:
                    break
                f.write(chunk)
    except Exception as exc:
        fail(6, f"Failed to download generated GLB from cloud: {exc}")


def _run_cloud_tripo(args) -> None:
    api_key = (os.environ.get("RAYFIELD_AI_API_KEY") or os.environ.get("TRIPO_API_KEY") or "").strip()
    if not api_key:
        fail(6, "Missing Tripo3D API key. Enter it in AI Image-to-3D or set TRIPO_API_KEY.")

    sys.stdout.write("STAGE:preprocessing\n")
    sys.stdout.flush()
    ext = os.path.splitext(args.image)[1].lower().lstrip(".") or "png"
    mime = "image/jpeg" if ext in ("jpg", "jpeg") else f"image/{ext}"
    with open(args.image, "rb") as f:
        img_bytes = f.read()

    boundary = "----BlendRayTripoUpload7890"
    fn = os.path.basename(args.image)
    body = (
        f"--{boundary}\r\n"
        f'Content-Disposition: form-data; name="file"; filename="{fn}"\r\n'
        f"Content-Type: {mime}\r\n\r\n"
    ).encode("utf-8") + img_bytes + f"\r\n--{boundary}--\r\n".encode("utf-8")

    up_resp = _http_json(
        "https://api.tripo3d.ai/v2/openapi/upload",
        method="POST",
        headers={
            "Authorization": f"Bearer {api_key}",
            "Content-Type": f"multipart/form-data; boundary={boundary}",
        },
        body_bytes=body,
    )
    img_token = ((up_resp.get("data") or {}).get("image_token")) or ""
    if not img_token:
        fail(6, f"Tripo3D upload did not return an image_token: {str(up_resp)[:180]}")

    sys.stdout.write("STAGE:generating\n")
    sys.stdout.flush()
    task_payload = json.dumps({
        "type": "image_to_model",
        "file": {"type": ext if ext in ("png", "jpg", "jpeg", "webp") else "png", "file_token": img_token},
        "texture": True,
        "pbr": True,
    }).encode("utf-8")
    task_resp = _http_json(
        "https://api.tripo3d.ai/v2/openapi/task",
        method="POST",
        headers={"Authorization": f"Bearer {api_key}", "Content-Type": "application/json"},
        body_bytes=task_payload,
    )
    task_id = ((task_resp.get("data") or {}).get("task_id")) or ""
    if not task_id:
        fail(6, f"Tripo3D failed to start task: {str(task_resp)[:180]}")

    model_url = ""
    deadline = time.monotonic() + 300.0
    while time.monotonic() < deadline:
        st_resp = _http_json(
            f"https://api.tripo3d.ai/v2/openapi/task/{task_id}",
            headers={"Authorization": f"Bearer {api_key}"},
        )
        data = st_resp.get("data") or {}
        st = data.get("status", "")
        if st == "success":
            out = data.get("output") or {}
            model_url = out.get("pbr_model") or out.get("model") or ""
            break
        if st in ("failed", "cancelled", "unknown"):
            fail(6, f"Tripo3D task {st}: {str(data)[:180]}")
        sys.stdout.write("STAGE:generating\n")
        sys.stdout.flush()
        time.sleep(2.0)

    if not model_url:
        fail(6, "Tripo3D task timed out or produced no model URL.")
    sys.stdout.write("STAGE:exporting\n")
    sys.stdout.flush()
    _download_file(model_url, args.out)


def _run_cloud_fal(args) -> None:
    api_key = (os.environ.get("RAYFIELD_AI_API_KEY") or os.environ.get("FAL_KEY") or "").strip()
    if not api_key:
        fail(6, "Missing fal.ai API key. Enter it in AI Image-to-3D or set FAL_KEY.")

    sys.stdout.write("STAGE:preprocessing\n")
    sys.stdout.flush()
    ext = os.path.splitext(args.image)[1].lower().lstrip(".") or "png"
    mime = "image/jpeg" if ext in ("jpg", "jpeg") else f"image/{ext}"
    with open(args.image, "rb") as f:
        b64 = base64.b64encode(f.read()).decode("ascii")
    data_uri = f"data:{mime};base64,{b64}"

    sys.stdout.write("STAGE:generating\n")
    sys.stdout.flush()
    q_resp = _http_json(
        "https://queue.fal.run/fal-ai/hunyuan3d/v2",
        method="POST",
        headers={"Authorization": f"Key {api_key}", "Content-Type": "application/json"},
        body_bytes=json.dumps({"input_image_url": data_uri, "textured_mesh": True}).encode("utf-8"),
    )
    status_url = q_resp.get("status_url") or ""
    resp_url = q_resp.get("response_url") or ""
    if not status_url or not resp_url:
        fail(6, f"fal.ai queue response missing URLs: {str(q_resp)[:180]}")

    deadline = time.monotonic() + 300.0
    completed = False
    while time.monotonic() < deadline:
        st = _http_json(status_url, headers={"Authorization": f"Key {api_key}"})
        s = st.get("status", "")
        if s == "COMPLETED":
            completed = True
            break
        if s in ("FAILED", "CANCELLED"):
            fail(6, f"fal.ai job {s}: {str(st)[:180]}")
        sys.stdout.write("STAGE:generating\n")
        sys.stdout.flush()
        time.sleep(2.0)

    if not completed:
        fail(6, "fal.ai Hunyuan3D request timed out.")

    res = _http_json(resp_url, headers={"Authorization": f"Key {api_key}"})
    model_url = ((res.get("model_mesh") or {}).get("url")) or ((res.get("model_glb") or {}).get("url")) or ""
    if not model_url:
        fail(6, f"fal.ai result missing model_mesh.url: {str(res)[:180]}")
    sys.stdout.write("STAGE:exporting\n")
    sys.stdout.flush()
    _download_file(model_url, args.out)


def main() -> None:
    parser = argparse.ArgumentParser(description="BlendRay local & cloud Image-to-3D worker")
    parser.add_argument("--check", action="store_true", help="Probe installed dependencies & CUDA availability and exit")
    parser.add_argument(
        "--backend",
        default="triposr",
        choices=["triposr", "hunyuan3d", "cloud_tripo", "cloud_fal"],
        help="3D generation backend",
    )
    parser.add_argument("--image", required=False, help="Path to input 2D image (.png/.jpg)")
    parser.add_argument("--out", required=False, help="Output .glb mesh path")
    parser.add_argument("--device", default="cuda", choices=["cuda", "cpu"], help="Execution device")
    parser.add_argument("--no-remove-bg", action="store_true", help="Skip rembg foreground extraction")
    parser.add_argument("--mc-resolution", type=int, default=256, help="Marching cubes resolution (default: 256)")
    parser.add_argument("--smooth-iters", type=int, default=10, help="Taubin smoothing iterations for TripoSR (0 disables)")
    parser.add_argument("--smooth", type=float, default=0.65, help="Surface smoothness strength 0.0..1.0 (default: 0.65)")
    parser.add_argument("--bake-texture", action="store_true", help="Bake UV texture atlas for TripoSR (requires xatlas+moderngl)")
    parser.add_argument("--tex-resolution", type=int, default=1024, help="Baked texture resolution (default: 1024)")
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

    if args.backend == "triposr":
        _run_triposr(args)
    elif args.backend == "hunyuan3d":
        _run_hunyuan3d(args)
    elif args.backend == "cloud_tripo":
        _run_cloud_tripo(args)
    elif args.backend == "cloud_fal":
        _run_cloud_fal(args)

    if not os.path.isfile(args.out):
        fail(1, f"Output GLB was not written: {args.out}")

    sys.stdout.write(f"DONE:{os.path.abspath(args.out)}\n")
    sys.stdout.flush()


if __name__ == "__main__":
    main()
