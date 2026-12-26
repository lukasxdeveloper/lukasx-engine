# LukasX Engine 2.1.0

**LukasX Engine** is a C++17 / OpenGL 4.5 3D game engine by **LukasX Games**. It gives you a ready-made open-world driving and character simulation (fixed 120 Hz physics, vehicles, ragdolls, traffic, police, water and a procedural island) that you can play as the **Distrito 07** demo, edit visually in **LukasX Studio**, or link into your own game through the `LukasX::Core` SDK.

[Website](https://lukasxgames.vercel.app/lukasx-engine/) · [SDK guide](docs/SDK.md) · [LukasX Studio](docs/STUDIO.md) · [Release notes](docs/RELEASE-NOTES.md) · [Distrito 07 guide](docs/DISTRITO-07.md) · [Performance](docs/PERFORMANCE.md) · [MIT License](LICENSE)

![CI](https://github.com/lukasxdeveloper/lukasx-engine/actions/workflows/ci.yml/badge.svg)

![Distrito 07 demo: a sports car on a grassy hillside of the procedural island, among low-poly trees and rocks](docs/assets/distrito-07.png)

![LukasX Studio editing the Oficina-Distrito-07 scene: object list on the left, 3D viewport with transform gizmo in the center, inspector on the right](docs/assets/lukasx-studio.png)

![LukasX Engine architecture: LukasX::Core feeds your game through the SDK, the Distrito 07 demo and LukasX Studio; the demo and Studio render through the OpenGL 4.5 LukasX::Renderer; 27 CTest cases test the core headlessly](docs/assets/architecture.svg)

## Quick start

On Windows, from an **x64 Native Tools Command Prompt for VS** (CMake 3.24+ and MSVC required, see [Requirements](#requirements)):

```powershell
git clone https://github.com/lukasxdeveloper/lukasx-engine.git
cd lukasx-engine
cmake -S . -B build -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Then run `jogar.cmd` to play Distrito 07, or `Abrir-LukasX-Studio.cmd` to open the scene editor. `build.cmd` does the same configure and build in one step.

## Quick usage example

Drive the simulation from your own C++ program with the headless SDK (no window or GPU needed):

```cpp
#include <lukasx/core.hpp>

int main() {
    ax::Game game;
    ax::Input input;
    ax::FixedStep clock;

    for (int frame = 0; frame < 600; ++frame) {   // about 5 seconds at 120 Hz
        clock.addFrame(1.0 / 120.0);
        while (clock.nextTick()) {
            game.tick(input);                    // one fixed 120 Hz simulation step
        }
    }
}
```

Build it by adding the engine with `add_subdirectory` and linking `LukasX::Core`; see [Use as an SDK](#use-as-an-sdk) and `examples/starter`.

## Features

- **Rendering.** OpenGL 4.5 core forward PBR, three-cascade shadow maps, HDR post-processing, procedural surface detail for grass, rock, bark, foliage and sand, sky and atmosphere, water rendering, and hot-reloadable GLSL assets in `assets/shaders`.
- **120 Hz simulation.** Fixed-step clock (`ax::FixedStep`) shared by the demo and the SDK, with internal job threads for AI and ragdolls.
- **Vehicle physics.** Suspension and tyre model with per-wheel surface grip (asphalt, wet roads, vegetation, sand), punctured tyres, rollovers, unflip assistance, boats, cargo that shifts the centre of gravity, and regional damage that detaches hoods, doors, bumpers, lights, mirrors and wheels.
- **Character physics.** Articulated characters and ragdolls, health, drowning, pushing, fighting, arrests and ejection from vehicles.
- **World and traffic.** Procedural island with city, coast, lake, forest and mountain roads, rain and wet surfaces, wind-driven vegetation, trees that bend and fall on impact, breakable posts, traffic AI and a police / wanted system with pursuits.
- **Scenes and projects.** Versioned `.lxscene` scene files and `.lxproj` projects, read and written by the SDK, Studio and the demo. A sample scene ships in `projects/Oficina-Distrito-07.lxscene`.
- **LukasX Studio.** Windows scene editor with a 3D viewport, inspector, transform gizmos, undo/redo, scene import, object arrays, camera bookmarks, PNG screenshots and silent MP4 capture, and "save and play" in Distrito 07.
- **Distrito 07 demo.** Keyboard, mouse and Xbox controller support, English and Portuguese UI, fullscreen toggle, benchmark mode and scripted test scenes (`testar-*.cmd`).

## Requirements

| | |
| --- | --- |
| Language | C++17 |
| Build system | CMake 3.24 or newer |
| Compiler | MSVC (Visual Studio or Build Tools with *Desktop development with C++* and a Windows SDK) |
| Platform | Windows x64 (validated target) |
| Graphics | GPU and driver with OpenGL 4.5 (demo and Studio only) |

All dependencies are vendored in `vendor/`, so configuring does not need network access: GLFW 3.4, GLM 1.0.1, Dear ImGui 1.92.6 and GLAD 2.0.8 (OpenGL 4.5 core).

## Build

From an **x64 Native Tools Command Prompt for VS**:

```powershell
cmake -S . -B build -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Or simply run `build.cmd`, which locates Visual Studio, configures and builds into `build/`.

The build produces:

| Output | Target | Description |
| --- | --- | --- |
| `build/Distrito07.exe` | `Distrito07` | Distrito 07 demo (Windows GUI app) |
| `build/LukasXEngine.exe` | `LukasXEngine` | Distrito 07 demo with a console, used by benchmarks and test scenes |
| `build/LukasXStudio.exe` | `LukasXEditor` | LukasX Studio scene editor |
| `build/lukasx_core.lib` | `LukasX::Core` | Simulation, scenes and projects |
| `build/lukasx_renderer.lib` | `LukasX::Renderer` | OpenGL 4.5 renderer |

Run the demo with `jogar.cmd`, the Studio with `Abrir-LukasX-Studio.cmd`, the sample edited scene with `Testar-Cena-Editada.cmd`, and benchmarks with `benchmark.cmd`.

### CMake options

| Option | Default (top-level) | Description |
| --- | --- | --- |
| `LUKASX_BUILD_DEMO` | `ON` | Build the Distrito 07 demo |
| `LUKASX_BUILD_EDITOR` | `ON` on Windows | Build LukasX Studio |
| `LUKASX_BUILD_RENDERER` | `ON` when the demo or editor is built | Build the OpenGL renderer library |
| `LUKASX_BUILD_TESTS` | `ON` | Build the regression tests |

When LukasX Engine is added to another project with `add_subdirectory`, the demo, editor, renderer and tests default to `OFF`.

## Tests

```powershell
ctest --test-dir build --output-on-failure
```

The suite has 27 headless regression tests covering simulation, vehicles, chassis, tyres, rollovers, water, boats, ragdolls, NPCs, traffic, police, wanted level, props, island, terrain, scenes, projects and the SDK. They do not need a GPU.

## Use as an SDK

Add the engine source tree to your CMake project and link `LukasX::Core`:

```cmake
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/third_party/lukasx" "lukasx-build")
target_link_libraries(my_game PRIVATE LukasX::Core)
```

```cpp
#include <lukasx/core.hpp>

ax::Game game;
ax::FixedStep clock;

void frame(double elapsedSeconds, ax::Input& input) {
    clock.addFrame(elapsedSeconds);
    while (clock.nextTick()) {
        game.tick(input);
        input.interact = input.jump = input.sprintTap = input.push = input.punch = false;
    }
    // Use clock.alpha() to interpolate presentation between simulation ticks.
}
```

| Target | Header | Contents |
| --- | --- | --- |
| `LukasX::Core` | `<lukasx/core.hpp>` | `ax::Game`, `ax::Input`, `ax::FixedStep`, `ax::Registry` and simulation types |
| `LukasX::Renderer` | `<lukasx/renderer.hpp>` | `ax::Renderer`, `ax::Camera`, `ax::View` (enable `LUKASX_BUILD_RENDERER`) |
| scenes | `<lukasx/scene.hpp>` | `ax::Scene`, `ax::loadScene`, `ax::saveScene`, `ax::pickSceneObject` |
| projects | `<lukasx/project.hpp>` | `ax::createProject`, `ax::loadProject`, `ax::listProjectScenes` |

`examples/starter` is a standalone CMake project that drives the cornering scenario and loads a Studio scene without a window or GPU:

```powershell
cmake -S examples/starter -B build-starter -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build-starter
ctest --test-dir build-starter --output-on-failure
```

See [docs/SDK.md](docs/SDK.md) for the full integration guide.

## Repository layout

```
assets/shaders/     GLSL shaders used by the renderer
cmake/              Generated version header template
docs/               SDK, Studio, Distrito 07, performance and release notes
examples/starter/   Standalone CMake example using LukasX::Core
include/lukasx/     Public SDK headers
projects/           Sample .lxscene scene
src/                Engine, renderer, demo, Studio and tests
vendor/             GLFW, GLM, Dear ImGui archives and GLAD sources, with licenses
```

## Playing Distrito 07

| Action | Keyboard and mouse | Xbox controller |
| --- | --- | --- |
| Move / look | WASD / mouse | Left / right stick |
| Jump | Space | X |
| Enter / exit vehicle | E | Y |
| Climb onto a nearby vehicle roof | G | B |
| Sprint | Shift | Hold / tap A repeatedly |
| Accelerate / brake and reverse | W / S | RT / LT |
| Handbrake | Shift | A or RB |
| Push NPC | F | B |
| Pause, screenshots and recording | Esc | Menu |

**F1** shows the controls, **Alt+Enter** toggles fullscreen, and **F6**, **F7**, **F8** and **F11** trigger the pedestrian knockdown, ejection, explosion and rollover showcases. The game starts in English; switch language in **Settings → Language**. Screenshots and silent MP4 recordings are saved to `Documents/Distrito 07/Capturas`.

## Português

A LukasX Engine é uma engine 3D em C++17 e OpenGL 4.5 da **LukasX Games**, com simulação a 120 Hz, física de veículos e personagens, ilha procedural e o editor LukasX Studio. O Distrito 07 é a demo jogável. Para compilar no Windows, instale CMake 3.24+ e o Visual Studio Build Tools com desenvolvimento desktop em C++ e execute `build.cmd` e depois `ctest --test-dir build --output-on-failure`. Os guias em `docs/` estão em português.

## License

Original engine code is released under the [MIT License](LICENSE), copyright (c) 2026 LukasX. Bundled third-party libraries keep their own licenses; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and `vendor/`.
