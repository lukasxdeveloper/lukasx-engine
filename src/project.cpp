#include <lukasx/project.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <string_view>

namespace ax {
namespace fs = std::filesystem;

void validateProjectName(const std::string& name) {
    if (name.empty() || name.size() > 80 || name.front() == ' ' || name.back() == ' ' || name.back() == '.' ||
        name.find_first_of("<>:\"/\\|?*") != std::string::npos || std::any_of(name.begin(),name.end(),[](unsigned char ch) {
            return ch < 32 || ch == 127;
        })) throw std::runtime_error("Use um nome de projeto com 1 a 80 caracteres, sem barras ou caracteres reservados");
    auto stem = name.substr(0,name.find('.'));
    for (auto& letter : stem) letter = char(std::toupper(static_cast<unsigned char>(letter)));
    constexpr std::string_view reserved[] = {"CON","PRN","AUX","NUL","COM1","COM2","COM3","COM4","COM5","COM6","COM7",
        "COM8","COM9","LPT1","LPT2","LPT3","LPT4","LPT5","LPT6","LPT7","LPT8","LPT9"};
    if (std::find(std::begin(reserved),std::end(reserved),stem) != std::end(reserved))
        throw std::runtime_error("Nome reservado pelo Windows");
}

Project createProject(const fs::path& directory, const std::string& name, const Scene& initial) {
    validateProjectName(name);
    validateScene(initial);
    const auto root = fs::absolute(directory);
    if (!fs::create_directory(root)) throw std::runtime_error("A pasta do projeto ja existe: " + root.u8string());
    const Project project{root / "Projeto.lxproj", name};
    try {
        fs::create_directory(project.scenes());
        fs::create_directory(project.captures());
        saveScene(initial, project.startingScene());
        std::ofstream file(project.file, std::ios::binary);
        file << "LXPROJECT 1\nname " << std::quoted(name) << '\n';
        file.close();
        if (!file) throw std::runtime_error("Nao foi possivel gravar o projeto");
    } catch (...) {
        std::error_code ignored;
        for (const auto& path : {project.file, project.startingScene(), project.scenes(), project.captures(), root})
            fs::remove(path,ignored);
        throw;
    }
    return project;
}

Project loadProject(const fs::path& file) {
    Project project{fs::absolute(file), {}};
    std::ifstream input(project.file,std::ios::binary);
    if (!input) throw std::runtime_error("Nao foi possivel abrir o projeto: " + file.u8string());
    input.seekg(0,std::ios::end);
    if (input.tellg()<0 || input.tellg()>4096) throw std::runtime_error("Arquivo de projeto maior que 4 KiB");
    input.seekg(0);
    std::string magic, key;
    int version = 0;
    if (!(input >> magic >> version >> key >> std::quoted(project.name)) || magic != "LXPROJECT" || version != 1 || key != "name")
        throw std::runtime_error("Formato de projeto invalido. Esperado LXPROJECT 1");
    input >> std::ws;
    if (!input.eof() || input.bad()) throw std::runtime_error("Conteudo extra no arquivo de projeto");
    validateProjectName(project.name);
    if (!fs::is_directory(project.scenes())) throw std::runtime_error("Pasta Cenas do projeto nao encontrada");
    return project;
}

std::vector<fs::path> listProjectScenes(const Project& project) {
    std::vector<fs::path> scenes;
    for (const auto& entry : fs::directory_iterator(project.scenes())) {
        auto extension = entry.path().extension().u8string();
        for (auto& letter : extension) letter = char(std::tolower(static_cast<unsigned char>(letter)));
        if (extension == ".lxscene" && entry.is_regular_file()) scenes.push_back(entry.path());
    }
    std::sort(scenes.begin(),scenes.end());
    return scenes;
}
}
