param(
  [switch]$CpuOnly
)

$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

function Fail-Setup([string]$msg) {
  [Console]::Error.WriteLine("ERROR: $msg")
  exit 1
}

$py = Join-Path $PSScriptRoot ".venv\Scripts\python.exe"
if (-not (Test-Path $py)) {
  Fail-Setup "Base .venv not found. Run 'Install AI Worker (One-Time)' (setup_venv.ps1) first."
}
if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
  Fail-Setup "Git not found on PATH."
}

Write-Output "STAGE:triposr"
$hyDir = Join-Path $PSScriptRoot "Hunyuan3D-2"
if (-not (Test-Path (Join-Path $hyDir "hy3dgen\shapegen\pipelines.py"))) {
  Write-Output "[1/3] Cloning Tencent/Hunyuan3D-2..."
  & git clone --depth 1 https://github.com/Tencent-Hunyuan/Hunyuan3D-2.git $hyDir
  if ($LASTEXITCODE -ne 0) { Fail-Setup "Failed to clone Hunyuan3D-2 (exit $LASTEXITCODE)." }
} else {
  Write-Output "[1/3] Hunyuan3D-2 repository already present."
}

Write-Output "STAGE:deps"
Write-Output "[2/3] Installing Hunyuan3D-2 & UV baking packages..."
& $py -m pip install diffusers accelerate safetensors
if ($LASTEXITCODE -ne 0) { Fail-Setup "Failed to install diffusers/accelerate (exit $LASTEXITCODE)." }
if (Test-Path (Join-Path $hyDir "requirements.txt")) {
  & $py -m pip install -r (Join-Path $hyDir "requirements.txt")
}
# Optional UV texture baker deps (non-fatal if no wheel/compiler)
& $py -m pip install xatlas moderngl 2>$null | Out-Null

Write-Output "STAGE:verify"
Write-Output "[3/3] Verifying Hunyuan3D add-on..."
& $py (Join-Path $PSScriptRoot "worker.py") --check
if ($LASTEXITCODE -ne 0) {
  Fail-Setup "Worker check failed after Hunyuan3D setup (exit $LASTEXITCODE)."
}
Write-Output "Hunyuan3D setup complete."
exit 0
