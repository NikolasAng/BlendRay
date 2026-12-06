param(
  [switch]$CpuOnly
)

$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

function Fail-Setup([string]$msg) {
  [Console]::Error.WriteLine("ERROR: $msg")
  exit 1
}

if (-not (Get-Command python -ErrorAction SilentlyContinue)) {
  Fail-Setup "Python 3.10/3.11 not found on PATH. Install Python and restart BlendRay."
}
if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
  Fail-Setup "Git not found on PATH. Install Git for Windows and restart BlendRay."
}

Write-Output "STAGE:venv"
if (-not (Test-Path ".venv\Scripts\python.exe")) {
  Write-Output "[1/5] Creating Python .venv..."
  & python -m venv .venv
  if ($LASTEXITCODE -ne 0) { Fail-Setup "Failed to create Python .venv (exit $LASTEXITCODE)." }
} else {
  Write-Output "[1/5] Using existing .venv."
}

$py = Join-Path $PSScriptRoot ".venv\Scripts\python.exe"
if (-not (Test-Path $py)) { Fail-Setup "Missing venv interpreter at $py" }

& $py -m pip install --upgrade pip
if ($LASTEXITCODE -ne 0) { Fail-Setup "Failed to upgrade pip (exit $LASTEXITCODE)." }

Write-Output "STAGE:pytorch"
if ($CpuOnly) {
  Write-Output "[2/5] Installing PyTorch (CPU)..."
  & $py -m pip install torch torchvision
} else {
  Write-Output "[2/5] Installing PyTorch (CUDA 12.1)..."
  & $py -m pip install torch torchvision --index-url https://download.pytorch.org/whl/cu121
}
if ($LASTEXITCODE -ne 0) { Fail-Setup "Failed to install PyTorch (exit $LASTEXITCODE)." }

Write-Output "STAGE:deps"
Write-Output "[3/5] Installing worker dependencies (requirements.txt)..."
& $py -m pip install -r (Join-Path $PSScriptRoot "requirements.txt")
if ($LASTEXITCODE -ne 0) { Fail-Setup "Failed to install requirements.txt (exit $LASTEXITCODE)." }

Write-Output "STAGE:triposr"
$tripoDir = Join-Path $PSScriptRoot "TripoSR"
if (-not (Test-Path (Join-Path $tripoDir "tsr\system.py"))) {
  Write-Output "[4/5] Cloning VAST-AI-Research/TripoSR..."
  & git clone --depth 1 https://github.com/VAST-AI-Research/TripoSR.git $tripoDir
  if ($LASTEXITCODE -ne 0) { Fail-Setup "Failed to clone TripoSR repository (exit $LASTEXITCODE)." }
} else {
  Write-Output "[4/5] TripoSR repository already present."
}

Write-Output "STAGE:verify"
Write-Output "[5/5] Verifying AI worker environment..."
& $py (Join-Path $PSScriptRoot "worker.py") --check
if ($LASTEXITCODE -ne 0) {
  Fail-Setup "Worker dependency check failed (exit $LASTEXITCODE)."
}
Write-Output "Setup complete."
exit 0
