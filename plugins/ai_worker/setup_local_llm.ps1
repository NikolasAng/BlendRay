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
Write-Output "[1/3] Installing huggingface_hub and official llama.cpp Vulkan x64 runtime..."
& $py -m pip install --upgrade huggingface_hub
if ($LASTEXITCODE -ne 0) { Fail-Setup "Failed to install huggingface_hub." }

$llamaDir = Join-Path $PSScriptRoot "llama_bin"
$hasLlamaExe = (Test-Path (Join-Path $llamaDir "llama-completion.exe")) -or (Test-Path (Join-Path $llamaDir "llama-cli.exe"))
if (-not $hasLlamaExe) {
  New-Item -ItemType Directory -Force -Path $llamaDir | Out-Null
  & $py -c "
import json, os, shutil, urllib.request, zipfile

rels = json.loads(urllib.request.urlopen('https://api.github.com/repos/ggml-org/llama.cpp/releases?per_page=8', timeout=20).read())
dl_url, fname = '', ''
for r in rels:
    for a in r.get('assets', []):
        nm = a.get('name', '').lower()
        if nm.endswith('-bin-win-vulkan-x64.zip'):
            dl_url = a['browser_download_url']
            fname = a['name']
            break
    if dl_url:
        break
if not dl_url:
    for r in rels:
        for a in r.get('assets', []):
            nm = a.get('name', '').lower()
            if nm.endswith('-bin-win-cpu-x64.zip'):
                dl_url = a['browser_download_url']
                fname = a['name']
                break
        if dl_url:
            break
if not dl_url:
    raise RuntimeError('No Windows llama.cpp release archive found.')

zip_path = os.path.join(r'$llamaDir', fname)
print('Downloading', fname)
urllib.request.urlretrieve(dl_url, zip_path)
with zipfile.ZipFile(zip_path, 'r') as zf:
    zf.extractall(r'$llamaDir')
os.remove(zip_path)
# Flatten nested folder if release wrapped files inside a top-level folder
entries = os.listdir(r'$llamaDir')
if len(entries) == 1 and os.path.isdir(os.path.join(r'$llamaDir', entries[0])):
    sub = os.path.join(r'$llamaDir', entries[0])
    for item in os.listdir(sub):
        shutil.move(os.path.join(sub, item), os.path.join(r'$llamaDir', item))
    os.rmdir(sub)
print('EXTRACTED_LLAMA_BIN:', len(os.listdir(r'$llamaDir')))
"
  if ($LASTEXITCODE -ne 0) { Fail-Setup "Failed to download/extract llama.cpp Windows Vulkan runtime." }
} else {
  Write-Output "[1/3] llama.cpp runtime already present in llama_bin."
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
Write-Output "[3/3] Verifying GGUF model & llama.cpp runtime..."
& $py (Join-Path $PSScriptRoot "sdf_generator.py") --probe
Write-Output "Small GGUF model setup complete."
exit 0
