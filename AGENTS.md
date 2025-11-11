# Repository Guidelines

## Project Structure & Module Organization
- `main.cpp` hosts the render loop, camera input, and procedural geometry; add new effects there or split helpers when reused.
- `include/` contains vendored GLAD/KHR headers, while `src/glad.c` is the only compiled third-party source—regenerate rather than hand-edit.
- `shaders/` keeps standalone GLSL stages for experiments; load them via `shaders/<name>.vert` or `.frag`.
- `build/` is disposable CMake output and must stay untracked.

## Build, Test, and Development Commands
- `make build` — configures CMake in `build/` and builds every executable.
- `cmake -S . -B build && cmake --build build` — use when passing cache flags like `-D CMAKE_BUILD_TYPE=Debug`.
- `make run` — launches `build/main`; run it from a desktop session with OpenGL 4.1 or better.
- `make clean` — removes `build/`; run before switching dependencies or compilers.

## Coding Style & Naming Conventions
- Target C++17, 4-space indentation, and K&R braces (`void foo() { … }`). Keep functions tight and descriptive (`makeDiskMesh`, `uploadGridBuffers`).
- Prefix OpenGL objects with their type (`gridVAO`, `sphereProg`) and constants with `k` (`kGridResolution`).
- Avoid new global `using namespace`; prefer explicit `glm::`.
- Run `clang-format -style=LLVM main.cpp` before submitting; format GLSL with two-space indents for uniformity.

## Testing Guidelines
- There is no automated suite; validation is interactive. After code changes, run `make run`, orbit the camera, zoom, and confirm the accretion disk animation still pulses smoothly.
- For platform issues, rebuild with `cmake -S . -B build -D CMAKE_BUILD_TYPE=Debug` and run `GLFW_DEBUG=1 build/main` to expose context or shader errors.

## Commit & Pull Request Guidelines
- History shows compact imperative subjects (`fix orbit clamp`, `add grid warp`); keep them under 60 characters and add a blank-line-separated body when rationale matters.
- Reference issues in the body (`Refs #12`) and call out new assets or shader files explicitly.
- Pull requests should provide a short summary, commands/tests executed, GPU/OS used, and screenshots or clips whenever visuals change.

## Security & Configuration Tips
- Install GLFW3 and GLM via Homebrew (`brew install glfw glm`), and ensure `pkg-config` can locate them before running CMake.
- Keep GPU drivers up to date; mismatched OpenGL stacks commonly cause shader compilation errors.
- Never commit credentials or local asset paths; shader constants for experimentation belong in tracked GLSL files instead of ad-hoc binaries.
