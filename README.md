# BlendRay

BlendRay is a real-time 3D modeling and rendering studio built around signed distance fields (SDFs). Instead of editing polygon meshes directly, create models by combining editable shapes with Boolean operations, smooth blends, and procedural modifiers.

![BlendRay showcase](saves/showcase2.png)

## Features

- **Live SDF modeling:** Build with parametric primitives, curves, text, imported images, and volumetric mesh SDFs.
- **Non-destructive CSG:** Union, subtract, intersect, and paint shapes, with adjustable smooth blending.
- **Procedural modifiers:** Mirror, shell, trim, twist, bend, taper, and make linear or radial arrays.
- **Real-time rendering:** Switch between a responsive studio viewport and progressive GPU path tracing with PBR materials, environment lighting, and depth of field.
- **Scene workflow:** Organize models into groups, use linked instances, and edit with undo/redo and interactive gizmos.
- **Import and export:** Work with mesh and vector assets; save `.bray` projects and export meshes as GLB, OBJ, or STL.
- **Optional AI tools:** Generate editable SDF groups using the local AI worker/composer.

## Get started

The primary application is a native Windows desktop app. It requires a C++20 compiler, CMake 3.20 or newer, and a GPU/driver supporting OpenGL 4.6. CMake downloads GLFW, Dear ImGui, and `stb` during the first configure, so an internet connection is needed.

From the repository root, configure and build:

```powershell
cmake -S native -B native/build
cmake --build native/build --config Release
```

The executable and its required shaders and assets are produced in the build directory. Launch `BlendRay.exe` from that directory.

## Documentation

- [Studio overview and feature guide](guideinfo.md)
- [Step-by-step tutorial](tutorial.md)
- [Native application architecture notes](ARCHITECTURE.md)
- [AI worker documentation](plugins/ai_worker/README.md)

The repository also contains an earlier WebGL2/Vite prototype. Its development scripts are in [package.json](package.json).
