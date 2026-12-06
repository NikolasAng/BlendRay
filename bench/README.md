# BlendRay Benchmarks (`--bench`)

This directory stores reference renders, baseline JSON timings, and reproducible regression scripts for BlendRay.

## How to Run

```powershell
# Run default tiled benchmark (8 Render samples after warmup)
G:\RayField\native\build\BlendRay.exe --bench <scene> <WxH> <samples>

# Examples
G:\RayField\native\build\BlendRay.exe --bench bed 1920x1080 8 --ref G:\RayField\bench\ref\bed_1920x1080.png --tol 1.5
G:\RayField\native\build\BlendRay.exe --bench stress300 2560x1440 8 --ref G:\RayField\bench\ref\stress300_2560x1440.png --tol 1.5
```

CLI flags:
- `--out <path>`: Output PNG path (default: `bench/output/<scene>_<WxH>.png`).
- `--ref <path>`: Reference PNG path for RGB Mean Absolute Difference (`MAD`) check (exits with code `2` if `MAD > tol`).
- `--tol <float>`: Allowed RGB MAD in `0..255` units (default `1.5`).
- `--no-tile`: Disable time-budgeted adaptive tiling (diagnostic comparison only).
- `--budget <ms>`: Override per-dispatch adaptive tile budget (default `250 ms`, hard max `500 ms`).
- `--watchdog <sec>`: Watchdog timeout before hard abort on hung GPU dispatches (default `120 s`, exit code `3`).
- `--json <path>`: Write JSON report to a file in addition to stdout.

## What `--bench` Measures

1. **Fixed Benchmark Environment:**
   - Hidden OpenGL 4.6 Core context (`GLFW_LOSE_CONTEXT_ON_RESET` enabled when supported).
   - **VSync OFF** (`glfwSwapInterval(0)`), **renderScale = `1.0`**, **interactivePreview = `false`**, fixed camera poses, and deterministic PCG RNG seeds (`st` derived strictly from pixel coords and sample index).
   - **Bounce Count:** `4` bounces (`G.bounces = 4`). Note: **Sample 0 behavior** matches the current renderer (`bounces = min(2, G.bounces)` on sample 0 until Commit 5c removes the stationary sample-0 bounce cap, after which `baseline.json` documents the expected shift).
   - **Adaptive Tiling:** Starts conservatively at an `8×8` interleaved grid (`uTileGrid = 8`) on every new scene or resolution, times each dispatch via `GL_TIME_ELAPSED` with `glFinish()` per tile, and adapts `uTileGrid` (`1..16`) with hysteresis to keep every GPU submission within the `250 ms` budget (`500 ms` hard max). Tiling starts on sample 0 and covers Model mode as well.

2. **Model Mode (`model_ms_per_frame` / `model_fps`):**
   - Executes **3 warm-up frames** followed by **7 timed frames**, reporting the **median GPU frame time** (`GL_TIME_ELAPSED` summed across all tiles of a frame).
   - **Relation to Interactive Viewport:** In the interactive window, Model mode runs with **VSync ON** (capped at monitor refresh, e.g. `60 FPS`), `renderScale` defaults to `0.75`, and `effScale` drops to `0.5` during camera drag on heavy scenes. `--bench` measures true **uncapped 100%-resolution GPU throughput** (`1000.0 / model_ms_per_frame`).

3. **Render Mode (`render_ms_per_sample` / `render_samples_per_sec`):**
   - Executes **2 warm-up full samples** (including sample 0) so the adaptive tile grid settles and caches stabilize, followed by **`N` timed full samples** (`N = 8` for standard runs), reporting the **median GPU ms per full sample** and `samples/sec`.

4. **Output & Reference Comparison:**
   - Exports `m_accumTex` through the offscreen display FBO (`display.frag` ACES + sRGB gamma) to PNG and checks RGB Mean Absolute Difference (`MAD`) against `bench/ref/`. Documented tolerance: **`1.5 / 255`**.
