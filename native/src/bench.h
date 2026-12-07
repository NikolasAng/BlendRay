#pragma once
#include "scene.h"
#include "textures.h"
#include <string>

// Deterministic 300-stroke scene generator with mixed CSG ops, groups, arrays, and curves.
void buildStress300Scene(SceneState& state);

// Loads a named benchmark scene ("bed", "stress300", "tokamak") into state.
bool loadBenchScene(const std::string& sceneArg, SceneState& state, TextureBank& texBank, std::string& errOut);

// Computes RGB Mean Absolute Difference (0..255 scale) between two PNG files.
bool comparePngMad(const std::string& imgA, const std::string& imgB, double& outMad, std::string& errOut);

// CLI entrypoint for: BlendRay.exe --bench <scene> <WxH> <samples> [--out <png>] [--ref <ref.png>] [--tol <mad>] [--json <path>]
int runBenchCli(int argc, char** argv, const std::string& exeDir);

// CLI test verifying save -> load -> save byte identity AND identical render output (MAD == 0.0).
int runProjectTestCli(const std::string& exeDir);

// CLI test verifying top-bar layout & Export button bounds across resolutions and DPI scales.
int runUiDpiTestCli();

// CLI unit test verifying 3-level nested rotated group gizmo transforms match flattenScene().
int runGroupGizmoTestCli();

// CLI unit test verifying external mesh loading (.obj/.glb), normalization, .blendray persistence, and missing-asset handling.
int runMeshImportTestCli(const std::string& exeDir);

// CLI unit test verifying AI SDF schematic validator, JSON-to-SceneState spawning, and Ollama offline probe handling.
int runSdfGenTestCli(const std::string& exeDir);

// Headless multi-view GPU render + geometric verifier for AI SDF candidates:
//   BlendRay.exe --eval-sdf-json <in.json> --out-dir <dir> [--res 384x384] [--samples 4]
//   BlendRay.exe --eval-sdf-batch <manifest.jsonl> [--res 384x384] [--samples 4]
int runEvalSdfCli(int argc, char** argv, const std::string& exeDir);
