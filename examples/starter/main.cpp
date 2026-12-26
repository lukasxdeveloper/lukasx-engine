#include <lukasx/core.hpp>
#include <lukasx/scene.hpp>

#include <iostream>

int main(int argc, char** argv) {
    if (argc == 2) {
        try {
            const auto scene = ax::loadScene(std::filesystem::u8path(argv[1]));
            ax::Game game;
            game.world.setScene(scene);
            if (!game.placePlayer(scene.playerSpawn.value_or(ax::SceneSpawn{}))) return 1;
            for (int i = 0; i < 120; ++i) game.tick({});
            std::cout << "Loaded scene with " << game.world.sceneInstances().size() << " objects\n";
            return game.world.sceneInstances().size() == scene.objects.size() ? 0 : 1;
        } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    }
    if (argc != 1) return 1;
    ax::Game game;
    game.resetScenario(ax::Scenario::Corner);
    const auto start = game.focus().p;

    ax::FixedStep clock;
    int ticks = 0;
    for (int frame = 0; frame < 240; ++frame) {
        clock.addFrame(1.0 / 60.0);
        while (clock.nextTick()) {
            game.tick(ax::cornerPilot(game));
            ++ticks;
        }
    }

    const auto distance = glm::distance(start, game.focus().p);
    const auto& vehicle = game.ecs.get<ax::Vehicle>(game.car);
    std::cout << "LukasX " << LUKASX_VERSION << " | " << ticks << " ticks | "
              << distance << " m from spawn | " << vehicle.speed * 3.6f << " km/h\n";
    return ticks == 480 && distance > 20.f && game.telemetry.impacts == 0 ? 0 : 1;
}
