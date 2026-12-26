#pragma once

#include <filesystem>
#include <glm/vec3.hpp>
#include <optional>
#include <string>
#include <vector>

namespace ax {

enum class SceneMaterial { Concrete, Asphalt, Building, Paint, Metal, Glass, Emissive };

struct SceneObject {
    std::string name = "Bloco";
    glm::vec3 position{0.f, 0.5f, 0.f};
    glm::vec3 size{1.f};
    glm::vec3 color{0.48f, 0.52f, 0.56f};
    float yaw = 0.f; // Degrees around the world Y axis.
    SceneMaterial material = SceneMaterial::Concrete;
    bool collision = true;
    bool visible = true;
};

struct SceneSpawn {
    glm::vec3 position{2.f, 0.f, -11.f}; // Foot position in world metres.
    float yaw = 0.f;
};

struct Scene {
    static constexpr std::size_t maxObjects = 1024;
    float daylight = 0.674f;
    float rain = 0.f;
    std::optional<SceneSpawn> playerSpawn;
    std::vector<SceneObject> objects;
};

// Throws std::runtime_error for invalid input. The format is versioned and locale independent.
Scene loadScene(const std::filesystem::path& path);
void saveScene(const Scene& scene, const std::filesystem::path& path);
void validateScene(const Scene& scene);

// Intersects a ray with the visible, rotated box. Direction must be normalized.
std::optional<float> pickSceneObject(const SceneObject& object, glm::vec3 origin, glm::vec3 direction);

}
