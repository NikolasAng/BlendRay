param(
  [switch]$CpuOnly
)

$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

if (-not (Test-Path ".venv\Scripts\python.exe")) {
  Write-Host "[1/5] Creating Python .venv..."
  python -m venv .venv
} else {
  Write-Host "[1/5] Using existing .venv."
}

$py = Join-Path $PSScriptRoot ".venv\Scripts\python.exe"
& $py -m pip install --upgrade pip

if ($CpuOnly) {
  Write-Host "[2/5] Installing PyTorch (CPU)..."
  & $py -m pip install torch torchvision
} else {
  Write-Host "[2/5] Installing PyTorch (CUDA 12.1)..."
  & $py -m pip install torch torchvision --index-url https://download.pytorch.org/whl/cu121
}

Write-Host "[3/5] Installing worker dependencies (requirements.txt)..."
& $py -m pip install -r (Join-Path $PSScriptRoot "requirements.txt")

if (-not (Test-Path (Join-Path $PSScriptRoot "TripoSR\tsr\system.py"))) {
  Write-Host "[4/5] Cloning stabilityai/VAST-AI-Research TripoSR..."
  git clone --depth 1 https://github.com/VAST-AI-Research/TripoSR.git (Join-Path $PSScriptRoot "TripoSR")
} else {
  Write-Host "[4/5] TripoSR repository already present."
}

Write-Host "[5/5] Verifying AI worker environment..."
& $py (Join-Path $PSScriptRoot "worker.py") --check
if ($LASTEXITCODE -ne 0) {
  throw "Worker dependency check failed with exit code $LASTEXITCODE"
}
Write-Host "Setup complete. Click Refresh in BlendRay -> AI Image-to-3D (Beta)."
