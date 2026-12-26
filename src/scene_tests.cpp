#include <lukasx/core.hpp>
#include <lukasx/scene.hpp>

#include <chrono>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace ax;
namespace fs = std::filesystem;

void expect(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct TestFile {
    fs::path path = fs::temp_directory_path() / ("lukasx-scene-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".lxscene");
    ~TestFile() { std::error_code error; fs::remove(path, error); }
};

void roundTrip() {
    Scene scene;
    scene.rain = 0.37f;
    scene.playerSpawn = SceneSpawn{{2,0,-11},30};
    scene.objects.push_back({"Entrada \"A\"", {2,1,-34}, {1,2,3}, {.4f,.5f,.6f}, 62.f,
                             SceneMaterial::Metal, true, false});
    TestFile file;
    saveScene(scene, file.path);
    scene.objects[0].visible = true;
    saveScene(scene, file.path);
    const Scene loaded = loadScene(file.path);
    expect(loaded.rain == scene.rain && loaded.playerSpawn && loaded.playerSpawn->yaw == 30, "environment or spawn lost");
    expect(loaded.objects.size() == 1, "objects lost");
    const auto& box = loaded.objects.front();
    expect(box.name == scene.objects[0].name && box.size == scene.objects[0].size && box.visible && box.collision &&
           box.yaw == 62 && box.material == SceneMaterial::Metal, "object changed in round trip");
    std::ofstream(file.path, std::ios::app) << "extra\n";
    bool rejected = false;
    try { loadScene(file.path); } catch (const std::runtime_error&) { rejected = true; }
    expect(rejected, "malformed file accepted");
    scene.objects.front().size.x = std::numeric_limits<float>::quiet_NaN();
    rejected = false;
    try { saveScene(scene, file.path); } catch (const std::runtime_error&) { rejected = true; }
    expect(rejected, "nonfinite size accepted");
}

void queryScene() {
    Scene scene;
    scene.objects.push_back({"Travessia", {0,8,0}, {5,2,1}, {.4f,.5f,.6f}, 90.f});
    const auto hit = pickSceneObject(scene.objects.front(), {0,8,-5}, {0,0,1});
    expect(hit && *hit > 2.49f && *hit < 2.51f, "rotated box picking failed");
    Game game;
    game.world.setScene(scene);
    int hits = 0;
    game.world.nearby({-2,-5},{2,5},[&](const Bounds& bounds) {
        if (bounds.lo.y == 7 && bounds.hi.y == 9) ++hits;
    });
    expect(hits == 1, "cross-tile collider reported more than once or missing");
    expect(game.world.capsuleBlocked({0,7.2f,1},.29f,1.7f), "authored collision not present");
    expect(!game.placePlayer({{0,7.2f,1},0}), "blocked player spawn accepted");
    scene.objects[0].collision = false;
    game.world.setScene(scene);
    expect(!game.world.capsuleBlocked({0,7.2f,1},.29f,1.7f), "removed collider still present");
    expect(game.placePlayer({{0,7.2f,1},45}), "unblocked player spawn rejected");
    expect(game.ecs.get<Transform>(game.player).p == vec3(0,7.2f,1), "player spawn not applied");
    game.world.setScene({});
    expect(game.world.sceneInstances().empty(), "cleared project left objects in the world");
}
}

int main() {
    try { roundTrip(); queryScene(); }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    return 0;
}
