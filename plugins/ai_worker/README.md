# BlendRay Isolated TripoSR Worker (`plugins/ai_worker/`)

BlendRay keeps its C++ engine lightweight and isolated from Python/ML runtimes. To enable **AI Image-to-3D (Beta)** inside BlendRay, set up an isolated Python `.venv` in this directory.

## Hardware Guidance
- **Recommended GPU:** NVIDIA GPU with **~6 GB+ VRAM** (CUDA) for ~3–10s draft generation.
- **CPU Fallback:** Supported via `--device cpu` (no GPU VRAM limit, ~30–120s per draft).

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
