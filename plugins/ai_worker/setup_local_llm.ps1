$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

function Fail-Setup([string]$msg) {
  [Console]::Error.WriteLine("ERROR: $msg")
  exit 1
}

$py = Join-Path $PSScriptRoot ".venv\Scripts\python.exe"
if (-not (Test-Path $py)) {
  if (-not (Get-Command python -ErrorAction SilentlyContinue)) {
    Fail-Setup "Python not found on PATH. Install Python 3.10/3.11 and retry."
  }
  Write-Output "STAGE:venv"
  & python -m venv .venv
  if ($LASTEXITCODE -ne 0) { Fail-Setup "Failed to create Python .venv." }
}

Write-Output "STAGE:deps"
Write-Output "[1/3] Installing llama-cpp-python (CPU prebuilt wheel) + huggingface_hub..."
& $py -m pip install --upgrade huggingface_hub
if ($LASTEXITCODE -ne 0) { Fail-Setup "Failed to install huggingface_hub." }

& $py -m pip install llama-cpp-python --extra-index-url https://abetlen.github.io/llama-cpp-python/whl/cpu
if ($LASTEXITCODE -ne 0) {
  & $py -m pip install llama-cpp-python
  if ($LASTEXITCODE -ne 0) { Fail-Setup "Failed to install llama-cpp-python wheel." }
}

Write-Output "STAGE:model"
$modelsDir = Join-Path $PSScriptRoot "models"
New-Item -ItemType Directory -Force -Path $modelsDir | Out-Null
$targetGguf = Join-Path $modelsDir "qwen2.5-1.5b-instruct-q4_k_m.gguf"

if (-not (Test-Path $targetGguf)) {
  Write-Output "[2/3] Downloading Qwen2.5-1.5B-Instruct Q4_K_M (~1.1 GB)..."
  & $py -c "
from huggingface_hub import hf_hub_download
import shutil, os
p = hf_hub_download('Qwen/Qwen2.5-1.5B-Instruct-GGUF', filename='qwen2.5-1.5b-instruct-q4_k_m.gguf')
shutil.copy2(p, r'$targetGguf')
print('SAVED_GGUF:', os.path.getsize(r'$targetGguf'))
"
  if ($LASTEXITCODE -ne 0 -or -not (Test-Path $targetGguf)) {
    Fail-Setup "Failed to download Qwen2.5-1.5B-Instruct GGUF."
  }
} else {
  Write-Output "[2/3] GGUF model already present."
}

Write-Output "STAGE:verify"
Write-Output "[3/3] Verifying GGUF model & llama_cpp..."
& $py (Join-Path $PSScriptRoot "sdf_generator.py") --probe
Write-Output "Small GGUF model setup complete."
exit 0
