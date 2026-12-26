#include <lukasx/scene.hpp>
#include "sim.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>

namespace ax {
namespace {

bool between(float value, float low, float high) { return value >= low && value <= high; }
bool between(vec3 value, float low, float high) {
    return between(value.x, low, high) && between(value.y, low, high) && between(value.z, low, high);
}

void positionValid(vec3 position, const std::string& label) {
    if (!between(position.x, -HALF + 1, HALF - 1) || !between(position.z, -HALF + 1, HALF - 1) ||
        !between(position.y, -40, 320))
        throw std::runtime_error(label + ": coordenadas fora do mapa");
}

void vectorOut(std::ostream& output, vec3 vector) {
    output << vector.x << ' ' << vector.y << ' ' << vector.z;
}

std::istream& vectorIn(std::istream& input, vec3& vector) {
    return input >> vector.x >> vector.y >> vector.z;
}

vec3 rotateY(vec3 vector, float degrees) {
    const float angle = glm::radians(degrees);
    const float c = std::cos(angle), s = std::sin(angle);
    return {c * vector.x + s * vector.z, vector.y, -s * vector.x + c * vector.z};
}

struct SaveDirectory {
    std::filesystem::path directory;
    explicit SaveDirectory(const std::filesystem::path& parent) {
        const auto clock = std::chrono::steady_clock::now().time_since_epoch().count();
        for (int attempt = 0; attempt < 32; ++attempt) {
            const auto candidate = parent / (".lxsave-" + std::to_string(clock) + '-' + std::to_string(attempt));
            if (std::filesystem::create_directory(candidate)) { directory=candidate; return; }
        }
        throw std::runtime_error("Nao foi possivel criar o diretorio temporario da cena");
    }
    std::filesystem::path file() const { return directory / "scene.tmp"; }
    ~SaveDirectory() {
        std::error_code ignored;
        std::filesystem::remove(file(), ignored);
        std::filesystem::remove(directory, ignored);
    }
};

}

void validateScene(const Scene& scene) {
    if (!between(scene.daylight, 0, 1) || !between(scene.rain, 0, 1))
        throw std::runtime_error("Luz e chuva devem estar entre 0 e 1");
    if (scene.objects.size() > Scene::maxObjects)
        throw std::runtime_error("Cena excede 1024 objetos");
    if (scene.playerSpawn) {
        positionValid(scene.playerSpawn->position, "Inicio do jogador");
        if (!between(scene.playerSpawn->yaw, -360, 360)) throw std::runtime_error("Rotacao inicial invalida");
    }
    for (const auto& object : scene.objects) {
        if (object.name.empty() || object.name.size() > 96 || std::any_of(object.name.begin(), object.name.end(), [](unsigned char ch) {
                return ch < 32 || ch == 127;
            })) throw std::runtime_error("Nome de objeto invalido");
        positionValid(object.position, object.name);
        if (!between(object.size, 0.05f, 200.f) || !between(object.color, 0, 1) || !between(object.yaw, -360, 360) ||
            int(object.material) < 0 || int(object.material) > int(SceneMaterial::Emissive))
            throw std::runtime_error(object.name + ": dimensoes, cor, rotacao ou material invalidos");
    }
}

Scene loadScene(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Nao foi possivel abrir a cena: " + path.u8string());
    input.seekg(0, std::ios::end);
    if (input.tellg() < 0 || input.tellg() > 512 * 1024) throw std::runtime_error("Arquivo de cena excede 512 KiB");
    input.seekg(0);
    input.imbue(std::locale::classic());

    std::string magic;
    int version = 0;
    if (!(input >> magic >> version) || magic != "LXSCENE" || version != 1)
        throw std::runtime_error("Formato de cena invalido. Esperado LXSCENE 1");
    Scene scene;
    std::string key;
    if (!(input >> key >> scene.daylight >> scene.rain) || key != "environment")
        throw std::runtime_error("Registro environment invalido");
    int spawn = 0;
    if (!(input >> key >> spawn) || key != "spawn" || (spawn != 0 && spawn != 1))
        throw std::runtime_error("Registro spawn invalido");
    if (spawn) {
        scene.playerSpawn.emplace();
        if (!(vectorIn(input, scene.playerSpawn->position) >> scene.playerSpawn->yaw))
            throw std::runtime_error("Posicao inicial invalida");
    }
    std::size_t count = 0;
    if (!(input >> key >> count) || key != "objects" || count > Scene::maxObjects)
        throw std::runtime_error("Quantidade de objetos invalida");
    scene.objects.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        SceneObject object;
        int material = 0, collision = 0, visible = 0;
        if (!(input >> key >> std::quoted(object.name)) || key != "object" ||
            !vectorIn(input, object.position) || !vectorIn(input, object.size) ||
            !vectorIn(input, object.color) || !(input >> object.yaw >> material >> collision >> visible) ||
            (collision != 0 && collision != 1) || (visible != 0 && visible != 1))
            throw std::runtime_error("Registro invalido no objeto " + std::to_string(index + 1));
        object.material = static_cast<SceneMaterial>(material);
        object.collision = collision != 0;
        object.visible = visible != 0;
        scene.objects.push_back(std::move(object));
    }
    input >> std::ws;
    if (!input.eof() || input.bad()) throw std::runtime_error("Conteudo extra ou erro de leitura na cena");
    validateScene(scene);
    return scene;
}

void saveScene(const Scene& scene, const std::filesystem::path& path) {
    validateScene(scene);
    const SaveDirectory scratch(path.parent_path());
    const auto temp = scratch.file();
    std::ofstream output(temp, std::ios::binary | std::ios::trunc);
    if (!output) throw std::runtime_error("Nao foi possivel gravar: " + temp.u8string());
    output.imbue(std::locale::classic());
    output << std::setprecision(std::numeric_limits<float>::max_digits10)
           << "LXSCENE 1\nenvironment " << scene.daylight << ' ' << scene.rain << "\nspawn " << bool(scene.playerSpawn);
    if (scene.playerSpawn) {
        output << ' ';
        vectorOut(output, scene.playerSpawn->position);
        output << ' ' << scene.playerSpawn->yaw;
    }
    output << "\nobjects " << scene.objects.size() << '\n';
    for (const auto& object : scene.objects) {
        output << "object " << std::quoted(object.name) << ' ';
        vectorOut(output, object.position);
        output << ' ';
        vectorOut(output, object.size);
        output << ' ';
        vectorOut(output, object.color);
        output << ' ' << object.yaw << ' ' << int(object.material) << ' ' << object.collision << ' ' << object.visible << '\n';
    }
    output.close();
    std::error_code error;
    if (!output) error = std::make_error_code(std::errc::io_error);
    else std::filesystem::rename(temp, path, error);
    if (error) throw std::runtime_error("Nao foi possivel salvar a cena: " + error.message());
}

std::optional<float> pickSceneObject(const SceneObject& object, vec3 origin, vec3 direction) {
    if (!object.visible) return std::nullopt;
    origin = rotateY(origin - object.position, -object.yaw);
    direction = rotateY(direction, -object.yaw);
    const vec3 half = object.size * 0.5f;
    float enter = 0.f, leave = std::numeric_limits<float>::infinity();
    for (int axis = 0; axis < 3; ++axis) {
        if (std::abs(direction[axis]) < 1e-6f) {
            if (std::abs(origin[axis]) > half[axis]) return std::nullopt;
            continue;
        }
        float a = (-half[axis] - origin[axis]) / direction[axis];
        float b = (half[axis] - origin[axis]) / direction[axis];
        if (a > b) std::swap(a, b);
        enter = std::max(enter, a);
        leave = std::min(leave, b);
        if (enter > leave) return std::nullopt;
    }
    return enter;
}

void World::setScene(const Scene& scene) {
    validateScene(scene);
    constexpr Surface materials[] = {Concrete, Asphalt, Building, Paint, Metal, Glass, Lamp};
    std::vector<SceneInstance> instances;
    instances.reserve(scene.objects.size());
    std::vector<std::vector<std::size_t>> buckets;
    for (const auto& object : scene.objects) {
        const mat4 rotation = glm::rotate(glm::translate(mat4(1), object.position), glm::radians(object.yaw), vec3(0,1,0));
        const vec3 half = object.size * 0.5f;
        const vec3 extent = glm::abs(vec3(rotation[0])) * half.x + glm::abs(vec3(rotation[1])) * half.y +
                            glm::abs(vec3(rotation[2])) * half.z;
        const Bounds bounds{object.position - extent, object.position + extent};
        if (object.collision) {
            if (buckets.empty()) buckets.resize(GRID * GRID);
            for (int z = tileIndex(bounds.lo.z); z <= tileIndex(bounds.hi.z); ++z)
                for (int x = tileIndex(bounds.lo.x); x <= tileIndex(bounds.hi.x); ++x)
                    buckets[z * GRID + x].push_back(instances.size());
        }
        instances.push_back({box({}, object.size, object.color, materials[int(object.material)], rotation), bounds,
                             object.collision, object.visible});
    }
    sceneObjects = std::move(instances);
    sceneBuckets = std::move(buckets);
}

bool Game::placePlayer(const SceneSpawn& spawn) {
    if (driving() || down()) return false;
    if (!between(spawn.position.x,-HALF+7,HALF-7) || !between(spawn.position.z,-HALF+7,HALF-7) ||
        !between(spawn.position.y,-40,320) || !between(spawn.yaw,-360,360)) return false;
    vec3 position = spawn.position;
    position.y = std::max(position.y, world.ground(position));
    if (world.capsuleBlocked(position, .29f, 1.7f)) return false;
    const auto& carPose = ecs.get<Transform>(car);
    if (std::abs(carPose.p.y - position.y) < 2.f && glm::distance(vec2(carPose.p.x, carPose.p.z), vec2(position.x, position.z)) < 2.6f)
        return false;
    const float yaw = glm::radians(spawn.yaw);
    climb.reset();roofRide.reset();roofLaunchVehicle=-1;roofLaunchVelocity={};
    ecs.get<Transform>(player) = {position, position, yaw, yaw};
    return true;
}

}
