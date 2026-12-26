#pragma once

#include <lukasx/scene.hpp>

namespace ax {

struct Project {
    std::filesystem::path file;
    std::string name;

    std::filesystem::path directory() const { return file.parent_path(); }
    std::filesystem::path scenes() const { return directory() / "Cenas"; }
    std::filesystem::path captures() const { return directory() / "Capturas"; }
    std::filesystem::path startingScene() const { return scenes() / "Cena-Inicial.lxscene"; }
};

// Creates a new directory. Existing projects or folders are never overwritten.
Project createProject(const std::filesystem::path& directory, const std::string& name, const Scene& initial = {});
Project loadProject(const std::filesystem::path& file);
std::vector<std::filesystem::path> listProjectScenes(const Project& project);
void validateProjectName(const std::string& name);

}
