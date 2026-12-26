#include <lukasx/project.hpp>

#include <chrono>
#include <iostream>
#include <stdexcept>

namespace {
namespace fs = std::filesystem;

struct Directory {
    fs::path root = fs::temp_directory_path() / ("lukasx-project-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    ~Directory() {
        std::error_code error;
        for (const auto& name : {"Cenas/Outra.lxscene","Cenas/Cena-Inicial.lxscene","Projeto.lxproj","Capturas","Cenas"})
            fs::remove(root/name,error);
        fs::remove(root,error);
    }
};

void require(bool result,const char* message) { if (!result) throw std::runtime_error(message); }
}

int main() {
    try {
        Directory test;
        ax::Scene original;
        original.rain=.35f;
        const auto created=ax::createProject(test.root,u8"Minha oficina e ação",original);
        const auto loaded=ax::loadProject(created.file);
        require(created.name==loaded.name,"project name changed");
        require(fs::is_directory(loaded.captures()),"missing capture folder");
        require(ax::loadScene(loaded.startingScene()).rain==.35f,"scene template lost");
        ax::saveScene({},loaded.scenes()/"Outra.lxscene");
        require(ax::listProjectScenes(loaded).size()==2,"scene index failed");
        bool blocked=false;
        try { ax::createProject(test.root,"Outro projeto"); } catch (const std::runtime_error&) { blocked=true; }
        require(blocked && ax::loadProject(created.file).name==created.name,"existing project overwritten");
        blocked=false;
        try { ax::validateProjectName("COM1.txt"); } catch (const std::runtime_error&) { blocked=true; }
        require(blocked,"reserved Windows filename accepted");
    } catch (const std::exception& error) { std::cerr<<error.what()<<'\n';return 1; }
    return 0;
}
