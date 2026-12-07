# BlendRay Isolated TripoSR Worker (`plugins/ai_worker/`)

BlendRay keeps its C++ engine lightweight and isolated from Python/ML runtimes. To enable **AI Image-to-3D (Beta)** inside BlendRay, set up an isolated Python `.venv` in this directory.

## Backends Supported
0. **AI SDF Generator** (`sdf_composer.cpp` + `layout_solver.py` + `sdf_generator.py`):
   - **Instant Composer (Offline, 0 MB, <5 ms)** — parametric prompt-to-SDF composer built into C++ matching all **550+ schematics** (`SCHEMATICS[0..99]` + `plugins/ai_worker/schematics_db.jsonl`) plus 7 built-in fantasy archetypes.
   - **Small Model (1.5B GGUF via Vulkan `llama.cpp`, no Ollama required)** — click **Install Small Model (~1.1 GB)** or run `.\setup_local_llm.ps1` (downloads official `llama.cpp` Windows Vulkan runtime into `plugins/ai_worker/llama_bin/` — avoiding AVX-512 `0xC000001d` crashes on Ryzen/non-AVX-512 CPUs — plus `Qwen2.5-1.5B-Instruct`). Uses **Semantic Layout DSL + Constraint Solver** (`layout_solver.py`) so the LLM specifies spatial attachments (`on`, `above`, `sides_of`, `face_pair`, `under_corners`, `inside`, `around`, `ring_on_top`) instead of error-prone raw 3D coordinates. Automatically prefers any custom `blendray-sdf*.gguf` in `plugins/ai_worker/models/`.
   - **Custom LoRA Dataset & Fine-Tuning** — export all schematics + UI **Save Group to Dataset** (`plugins/ai_worker/dataset/user_schematics.jsonl`) with `BlendRay.exe --export-schematics-dataset dataset\base_schematics.jsonl`, expand into Semantic Layout DSL pairs via `python augment_dataset.py --in dataset\base_schematics.jsonl --train-out dataset\train.jsonl --val-out dataset\val.jsonl`, and train using `train_lora.py` (CUDA) or upload `train_blendray_sdf_colab.ipynb` to Google Colab (free T4 GPU) to export `blendray-sdf-1.5b-q4_k_m.gguf`.
   - **Verifier-Grounded Stochastic Mining (Phases 1–3)** — `BlendRay.exe --eval-sdf-json` / `--eval-sdf-batch` renders 4 canonical views on GPU and computes exact connectivity (`connected_components`), grounding, and silhouette metrics; `stochastic_miner.py` keeps `llama-server.exe` hot on Vulkan to sample Best-of-N candidates across temperatures, evolves hybrids via DSL subtree crossover & mutation, scores them with `reward_critic.py` (geometry + 4-view contrast + optional SigLIP vision), and outputs `mined_sft.jsonl`, `mined_dpo.jsonl`, `mined_repair.jsonl`, and `gallery.html`.
   - **Recursive Self-Learning Loop & Promotion Gate (Phases 4–6)** — `self_learn.py` automates closed-loop generations without model collapse:
     - `python self_learn.py mine --gen 0` (failure-driven curriculum prompt fuzzer + evolutionary mining into replay buffers)
     - `python self_learn.py mix --gen 0` (>=45% Golden Anchor mix + user-saved 3x boost + SFT/Repair/DPO training package `gen0_train_pkg/`)
     - Train Stage A QLoRA SFT + Stage B DPO (`train_lora.py --dpo ...` or `train_blendray_sdf_colab.ipynb`)
     - `python self_learn.py eval --tag gen1 --gguf-path ...` (deterministic frozen benchmark `eval_50.jsonl`)
     - `python self_learn.py promote --candidate-tag gen1 --baseline-tag gen0 --candidate-gguf ...` (promotes to `models/blendray-sdf-1.5b-active.gguf` only if held-out `eval_50` reward improves).
   - **Local Ollama** (`--engine ollama`) — text or vision-image prompts via `ollama pull qwen2.5:7b` / `qwen2.5vl:7b`.
1. **Local: TripoSR** (`--backend triposr`) — fast draft generation with **Taubin volume-preserving mesh smoothing**, small-sprite pre-upscaling, and optional UV texture baking (`xatlas` + `moderngl` when available). Quality presets: `Fast (192)`, `Balanced (256)`, `High (320)`.
2. **Local: Hunyuan3D-2mini** (`--backend hunyuan3d`) — higher-detail local 3D diffusion (`tencent/Hunyuan3D-2mini`). Install add-on via **Install Hunyuan3D Add-on** in UI or `.\setup_hunyuan.ps1` (~6–8 GB VRAM recommended for GPU; CPU works slowly).
3. **Cloud: Tripo3D API** (`--backend cloud_tripo`) — production-grade textured `.glb` in ~15–30s. Set `TRIPO_API_KEY` environment variable or enter key in UI (never saved to `.blendray` files).
4. **Cloud: fal.ai Hunyuan3D v2** (`--backend cloud_fal`) — cloud Hunyuan3D v2 `.glb` + textures in ~20–40s. Set `FAL_KEY` environment variable or enter key in UI (never saved to `.blendray` files).

## Hardware Guidance
- **Local TripoSR:** ~6 GB VRAM CUDA (3–10s) or CPU fallback (~30–90s).
- **Local Hunyuan3D-2mini:** ~6–8 GB VRAM CUDA recommended.
- **Cloud APIs:** Zero local GPU/PyTorch requirements (uses system/venv Python standard library).

## Step-by-Step Windows Setup

### Option A: Automated PowerShell Setup (Recommended)

Open PowerShell inside `G:\RayField\plugins\ai_worker\`:

```powershell
# NVIDIA CUDA (~6 GB+ VRAM):
.\setup_venv.ps1

# AMD / Intel / CPU-only systems:
.\setup_venv.ps1 -CpuOnly
```

### Option B: Manual Setup

Open PowerShell inside `G:\RayField\plugins\ai_worker\`:

```powershell
# 1. Create an isolated virtual environment (Python 3.10 or 3.11 recommended)
python -m venv .venv

# 2. Activate the virtual environment
.\.venv\Scripts\Activate.ps1

# 3. Install PyTorch (CUDA 12.1 example — or omit --index-url for CPU-only)
pip install torch torchvision --index-url https://download.pytorch.org/whl/cu121

# 4. Install dependencies (uses PyMCubes prebuilt wheel — no MSVC CUDA compiler needed)
pip install -r requirements.txt

# 5. Clone TripoSR into plugins/ai_worker/TripoSR (worker.py prepends it to sys.path)
git clone --depth 1 https://github.com/VAST-AI-Research/TripoSR.git TripoSR

# 6. Verify readiness
.\.venv\Scripts\python.exe worker.py --check
```

## Pre-Caching / Verifying Weights

The first run automatically downloads `stabilityai/TripoSR` (`config.yaml` and `model.ckpt`) into your local HuggingFace cache (`%USERPROFILE%\.cache\huggingface\hub\models--stabilityai--TripoSR`). You can verify end-to-end execution from the CLI:

```powershell
.\.venv\Scripts\python.exe worker.py --image path\to\object.png --out test_out.glb --device cuda
```

Once `.venv\Scripts\python.exe` and the cached weights exist, **BlendRay** automatically detects them in `AI Image-to-3D (Beta)`.
