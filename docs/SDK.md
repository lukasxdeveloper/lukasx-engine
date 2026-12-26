# LukasX SDK 2.1.0

[Português](#português) · [English](#english)

## Português

O SDK é distribuído como código-fonte. Em um projeto CMake 3.24+ com C++17, aponte `add_subdirectory` para a raiz extraída e vincule seu executável a `LukasX::Core`. Quando usado como subprojeto, demo, testes, editor e renderer ficam desativados por padrão. `examples/starter` executa o cenário de curva e carrega uma cena criada no editor sem precisar de uma GPU.

```powershell
cmake -S examples/starter -B build-starter -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build-starter
ctest --test-dir build-starter --output-on-failure
```

Execute os comandos no **x64 Native Tools Command Prompt** do Visual Studio. Para usar a engine de outra pasta, passe `-DLUKASX_SOURCE_DIR="C:/caminho/LukasX-SDK-2.1.0"`.

## English

The SDK is distributed as source. With CMake 3.24+ and C++17, use `add_subdirectory` on the extracted SDK root and link your executable to `LukasX::Core`. The demo, tests and renderer default to off when embedded in another CMake project. `examples/starter` is a standalone CMake project that runs the cornering scenario without a GPU. Run the commands above in a Visual Studio x64 Native Tools Command Prompt.

## CMake

```cmake
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/third_party/lukasx" "lukasx-build")
target_link_libraries(my_game PRIVATE LukasX::Core)
```

| Target | Header | API |
| --- | --- | --- |
| `LukasX::Core` | `<lukasx/core.hpp>` | `ax::Game`, `ax::Input`, `ax::FixedStep`, `ax::Registry` and simulation types |
| `LukasX::Renderer` | `<lukasx/renderer.hpp>` | `ax::Renderer`, `ax::Camera`, `ax::View`. Set `LUKASX_BUILD_RENDERER=ON` before `add_subdirectory` |

`LukasX::Renderer` requires a current OpenGL 4.5 core context on the rendering thread and GLAD initialized before constructing `ax::Renderer`. Pass the directory containing the shader files, typically `assets/shaders`, to the renderer. Destroy the renderer before destroying its context. See `src/main.cpp` for a working GLFW host, input and render loop.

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
    const float alpha = clock.alpha();
    // Supply alpha to ax::View or use it to interpolate previous and current transforms.
}
```

Keep edge-triggered inputs latched until a tick consumes them, including across frames without a tick. The simulation runs at 120 Hz and `FixedStep` caps the time added per frame at 160 ms. Step the `Game` and read its state on the owning thread. The engine can dispatch work internally. The SDK exposes the simulation through a source API.

## Scene API

`<lukasx/scene.hpp>` exposes `ax::Scene`, `ax::SceneObject`, `ax::loadScene`, `ax::saveScene` and `ax::pickSceneObject`. Apply a scene to `ax::World` to install its static geometry and collision data. Scene objects, positions and dimensions use metres. Yaw is expressed in degrees around the Y axis. A scene can be replaced while retaining the base city. Apply the environment settings to the frame and simulation when hosting a scene in your own app.

```cpp
#include <lukasx/core.hpp>
#include <lukasx/scene.hpp>

const auto scene = ax::loadScene("projects/Oficina-Distrito-07.lxscene");
ax::Game game;
game.world.setScene(scene);
game.wetness = scene.rain;
const bool spawnIsClear = game.placePlayer(scene.playerSpawn.value_or(ax::SceneSpawn{}));
```

The renderer accepts `ax::View::outputFramebuffer` for an OpenGL framebuffer owned by the caller, and `ax::View::hud` controls the demo HUD. The viewport and framebuffer dimensions must match. Set `LUKASX_BUILD_EDITOR=ON` to build LukasX Studio on Windows.

`<lukasx/project.hpp>` exposes `ax::createProject`, `ax::loadProject` and `ax::listProjectScenes`. A `.lxproj` file points to its sibling `Cenas` and `Capturas` directories. A project stores separate `.lxscene` files in `Cenas`.

## Escopo / Scope

O fluxo validado é Windows x64 com MSVC. Edite cenas de caixas no LukasX Studio e use C++ e GLSL para estender o runtime. A distribuição inclui a licença MIT e os avisos das dependências.

The validated target is Windows x64 with MSVC. Use LukasX Studio to edit box-based scenes and C++ and GLSL to extend the runtime. The distribution includes the MIT license and third-party notices.
