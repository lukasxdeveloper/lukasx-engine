#include <lukasx/core.hpp>
#include <lukasx/project.hpp>
#include <lukasx/renderer.hpp>
#include <lukasx/scene.hpp>
#include "media_capture.hpp"

#include <glad/gl.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>
#include <imgui.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_opengl3.h>

#include <array>
#include <cctype>
#include <chrono>
#include <deque>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace {
using namespace ax;
namespace fs = std::filesystem;
constexpr ImVec4 accent{.49f, .91f, .77f, 1.f};
constexpr ImVec4 primary{.16f,.42f,.37f,1.f};
constexpr ImVec4 danger{.57f,.21f,.25f,1.f};

void studioMark(float size) {
    auto* draw=ImGui::GetWindowDrawList();
    const auto pos=ImGui::GetCursorScreenPos();
    const auto point=[&](float x,float y){return ImVec2(pos.x+x*size,pos.y+y*size);};
    draw->AddRectFilled(point(0,0),point(1,1),IM_COL32(25,49,53,255),size*.22f);
    draw->AddRect(point(0,0),point(1,1),IM_COL32(66,129,123,255),size*.22f);
    const ImU32 mint=IM_COL32(133,245,213,255);
    const ImVec2 letter[]={point(.24f,.28f),point(.24f,.72f),point(.49f,.72f)};
    const ImVec2 arrow[]={point(.54f,.29f),point(.76f,.50f),point(.54f,.71f)};
    draw->AddPolyline(letter,3,mint,0,size*.074f);
    draw->AddPolyline(arrow,3,mint,0,size*.074f);
    ImGui::Dummy({size,size});
}

bool primaryButton(const char* label,ImVec2 size={0,0},ImVec4 color=primary) {
    ImGui::PushStyleColor(ImGuiCol_Button,color);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,{std::min(1.f,color.x+.08f),std::min(1.f,color.y+.08f),
                                                std::min(1.f,color.z+.08f),1});
    const bool clicked=ImGui::Button(label,size);
    ImGui::PopStyleColor(2);
    return clicked;
}

fs::path knownFolder(REFKNOWNFOLDERID id) {
    PWSTR value = nullptr;
    if (FAILED(SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &value))) return {};
    const fs::path path(value);
    CoTaskMemFree(value);
    return path;
}

fs::path chooseFolder(HWND owner) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(dialog.GetAddressOf()))))
        return {};
    FILEOPENDIALOGOPTIONS options = 0;
    if (FAILED(dialog->GetOptions(&options)) || FAILED(dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM |
                                                                          FOS_PATHMUSTEXIST))) return {};
    dialog->SetTitle(L"Escolha onde criar o projeto");
    if (FAILED(dialog->Show(owner))) return {};
    ComPtr<IShellItem> item;
    PWSTR value = nullptr;
    if (FAILED(dialog->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &value))) return {};
    const fs::path folder(value);
    CoTaskMemFree(value);
    return folder;
}

struct ComApartment {
    const HRESULT result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    ~ComApartment() { if (SUCCEEDED(result)) CoUninitialize(); }
};

struct Window {
    GLFWwindow* handle = nullptr;
    explicit Window(bool hidden,bool compact) {
        if (!glfwInit()) throw std::runtime_error("GLFW indisponivel");
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_VISIBLE, hidden ? GLFW_FALSE : GLFW_TRUE);
        int x=0,y=0,availableWidth=1440,availableHeight=900;
        if (!hidden) if (const auto monitor=glfwGetPrimaryMonitor()) glfwGetMonitorWorkarea(monitor,&x,&y,&availableWidth,&availableHeight);
        const int width=hidden?(compact?1024:1440):std::clamp(availableWidth-36,640,1440);
        const int height=hidden?(compact?640:900):std::clamp(availableHeight-56,520,900);
        handle = glfwCreateWindow(width, height, "LukasX Studio " LUKASX_VERSION, nullptr, nullptr);
        if (!handle) { glfwTerminate(); throw std::runtime_error("Nao foi possivel abrir um contexto OpenGL 4.5"); }
        glfwMakeContextCurrent(handle);
        if (!gladLoadGL(glfwGetProcAddress) || !GLAD_GL_VERSION_4_5) {
            glfwDestroyWindow(handle); glfwTerminate();
            throw std::runtime_error("Driver OpenGL 4.5 necessario");
        }
        glfwSwapInterval(hidden ? 0 : 1);
        glfwSetWindowSizeLimits(handle, std::min(width,960), std::min(height,600), GLFW_DONT_CARE, GLFW_DONT_CARE);
        if (!hidden) glfwSetWindowPos(handle,x+(availableWidth-width)/2,y+(availableHeight-height)/2);
        const auto native = glfwGetWin32Window(handle);
        const auto module = GetModuleHandleW(nullptr);
        for (const auto size : {ICON_BIG, ICON_SMALL}) {
            const int metric = size==ICON_BIG ? SM_CXICON : SM_CXSMICON;
            const int pixels = GetSystemMetrics(metric);
            const auto icon = LoadImageW(module, MAKEINTRESOURCEW(101), IMAGE_ICON, pixels, pixels, LR_SHARED);
            if (icon) SendMessageW(native, WM_SETICON, size, reinterpret_cast<LPARAM>(icon));
        }
    }
    ~Window() { glfwDestroyWindow(handle); glfwTerminate(); }
};

struct Gui {
    explicit Gui(GLFWwindow* window) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        std::array<wchar_t,MAX_PATH> windowsDir{};
        const auto length=GetWindowsDirectoryW(windowsDir.data(),static_cast<UINT>(windowsDir.size()));
        if (length && length < windowsDir.size()) {
            const auto font=fs::path(windowsDir.data())/"Fonts/segoeui.ttf";
            if (fs::is_regular_file(font)) io.Fonts->AddFontFromFileTTF(font.string().c_str(),16.f);
        }
        ImGui::StyleColorsDark();
        auto& style = ImGui::GetStyle();
        style.WindowRounding = 0;
        style.ChildRounding = 9;
        style.FrameRounding = 6;
        style.PopupRounding = 10;
        style.WindowPadding = {14, 11};
        style.ItemSpacing = {10, 8};
        style.FramePadding = {10, 6};
        style.Colors[ImGuiCol_WindowBg] = {.046f,.064f,.088f,1};
        style.Colors[ImGuiCol_ChildBg] = {.072f,.103f,.137f,1};
        style.Colors[ImGuiCol_MenuBarBg] = {.074f,.104f,.137f,1};
        style.Colors[ImGuiCol_PopupBg] = {.075f,.105f,.14f,1};
        style.Colors[ImGuiCol_Border] = {.17f,.25f,.31f,1};
        style.Colors[ImGuiCol_TextDisabled] = {.55f,.64f,.70f,1};
        style.Colors[ImGuiCol_FrameBg] = {.106f,.151f,.190f,1};
        style.Colors[ImGuiCol_Button] = {.116f,.170f,.209f,1};
        style.Colors[ImGuiCol_ButtonHovered] = {.19f,.31f,.32f,1};
        style.Colors[ImGuiCol_Header] = {.18f,.32f,.31f,1};
        style.Colors[ImGuiCol_HeaderHovered] = {.22f,.40f,.38f,1};
        style.Colors[ImGuiCol_CheckMark] = accent;
        if (!ImGui_ImplGlfw_InitForOpenGL(window, true)) {
            ImGui::DestroyContext();
            throw std::runtime_error("ImGui GLFW indisponivel");
        }
        if (!ImGui_ImplOpenGL3_Init("#version 450 core")) {
            ImGui_ImplGlfw_Shutdown(); ImGui::DestroyContext();
            throw std::runtime_error("ImGui OpenGL indisponivel");
        }
    }
    ~Gui() { ImGui_ImplOpenGL3_Shutdown(); ImGui_ImplGlfw_Shutdown(); ImGui::DestroyContext(); }
};

struct PreviewTarget {
    GLuint framebuffer = 0, texture = 0;
    int width = 0, height = 0;
    PreviewTarget() { glCreateFramebuffers(1, &framebuffer); }
    ~PreviewTarget() { glDeleteTextures(1, &texture); glDeleteFramebuffers(1, &framebuffer); }
    void resize(int w, int h) {
        if (w == width && h == height) return;
        width = w; height = h;
        glDeleteTextures(1, &texture);
        glCreateTextures(GL_TEXTURE_2D, 1, &texture);
        glTextureStorage2D(texture, 1, GL_RGBA8, w, h);
        glTextureParameteri(texture, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTextureParameteri(texture, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glNamedFramebufferTexture(framebuffer, GL_COLOR_ATTACHMENT0, texture, 0);
        if (glCheckNamedFramebufferStatus(framebuffer, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Framebuffer do editor incompleto");
    }
};

fs::path findAssets(const fs::path& executable) {
    const auto directory = fs::absolute(executable).parent_path();
    for (const auto& path : {directory / "assets", directory.parent_path() / "assets", fs::current_path() / "assets"})
        if (fs::is_regular_file(path / "shaders/scene.vert")) return path;
    throw std::runtime_error("Assets da engine nao encontrados");
}

struct EditorCamera {
    vec3 eye{22.f, 13.f, -17.f};
    float yaw = 0, pitch = 0;
    vec3 direction() const {
        return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
    }
    Camera camera() const { return {eye, eye + direction()}; }
    void aim(vec3 target) {
        const auto offset=target-eye;
        if (glm::dot(offset,offset)<1e-6f) return;
        const auto direction = glm::normalize(offset);
        yaw = std::atan2(direction.x, -direction.z);
        pitch = std::asin(glm::clamp(direction.y, -.99999f, .99999f));
    }
    void frame(vec3 center, float radius, bool top) {
        eye = center + (top ? vec3(0, 1.5f, .015f) : vec3(1, .68f, 1.2f)) * radius;
        aim(center);
    }
};

struct Document {
    Scene scene;
    int selected = -1;
    std::uint64_t revision = 0;
};

enum class Tool { Move, Rotate, Scale };

class Editor {
    GLFWwindow* window;
    fs::path executable, filename, sample;
    Renderer renderer;
    Game game;
    PreviewTarget preview;
    PreviewTarget homePreview;
    MediaCapture media;
    fs::path photoRequest, lastCapture;
    bool captureInterface = false;
    std::optional<Project> project;
    std::vector<fs::path> projectScenes, recents;
    fs::path projectParent, recentFile;
    bool hub = true, requestNewProject = false, workshopTemplate = false, orbit = false;
    char projectName[81]{};
    vec3 orbitPivot{};
    Document document;
    std::deque<Document> undoStack, redoStack;
    std::uint64_t revisionCounter = 0, savedRevision = 0;
    ImGuiID lastEdit = 0;
    EditorCamera camera;
    FixedStep clock;
    ImGuiTextFilter filter;
    RenderStats stats{};
    std::string status = "Crie uma cena ou abra um projeto .lxscene";
    bool errorStatus = false, previewDirty = true, playing = false;
    bool grid = true, colliders = false, snap = true, looking = false;
    bool focusViewport = false, requestArray = false;
    int arrayCount = 5, arrayAxis = 0;
    float arraySpacing = 3.f;
    std::optional<SceneObject> clipboard;
    std::array<std::optional<EditorCamera>,3> bookmarks;
    float gridStep = .5f, speed = 12.f;
    float angleStep = 15.f;
    Tool tool = Tool::Move;
    int dragAxis = -1;
    float dragStart = 0, dragValue = 0;
    vec3 dragOrigin{}, dragDirection{};
    bool dragRecorded = false;
    std::string sceneReport;

    Scene& scene() { return document.scene; }
    SceneObject* selected() {
        const auto index = document.selected;
        return index >= 0 && std::size_t(index) < scene().objects.size() ? &scene().objects[std::size_t(index)] : nullptr;
    }
    bool dirty() const { return savedRevision != document.revision; }
    void message(std::string text, bool error = false) { status = std::move(text); errorStatus = error; }
    void changed() { previewDirty = true; sceneReport.clear(); }
    void record() {
        if (undoStack.size() == 64) undoStack.pop_front();
        undoStack.push_back(document);
        redoStack.clear();
        document.revision = ++revisionCounter;
    }
    void restore(std::deque<Document>& from, std::deque<Document>& to) {
        if (from.empty()) return;
        to.push_back(std::move(document));
        document = std::move(from.back());
        from.pop_back();
        lastEdit = 0;
        changed();
    }
    template<class F> void edit(bool activeChange, F apply) {
        const auto id = ImGui::GetItemID();
        if (activeChange) {
            if (!ImGui::IsItemActive() || lastEdit != id) record();
            lastEdit = ImGui::IsItemActive() ? id : 0;
            apply();
            changed();
        }
        if (ImGui::IsItemDeactivated() && lastEdit == id) lastEdit = 0;
    }

    fs::path choosePath(bool save, bool projects = false) const {
        std::array<wchar_t,32768> buffer{};
        if (save) {
            const auto hint = filename.empty() ? std::wstring(L"Minha-Cena.lxscene") : filename.filename().wstring();
            std::copy_n(hint.begin(), std::min(hint.size(),buffer.size()-1), buffer.begin());
        }
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = glfwGetWin32Window(window);
        dialog.lpstrFilter = projects ? L"Projetos LukasX (*.lxproj)\0*.lxproj\0" : L"Cenas LukasX (*.lxscene)\0*.lxscene\0";
        dialog.lpstrFile = buffer.data();
        dialog.nMaxFile = static_cast<DWORD>(buffer.size());
        dialog.lpstrDefExt = projects ? L"lxproj" : L"lxscene";
        const auto initial = project ? (projects ? project->directory() : project->scenes()) : projectParent;
        dialog.lpstrInitialDir = initial.empty() ? nullptr : initial.c_str();
        dialog.Flags = OFN_EXPLORER | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR |
                       (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
        const BOOL success = save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog);
        return success ? fs::path(buffer.data()) : fs::path{};
    }

    bool save(bool as = false) {
        auto path = as || filename.empty() ? choosePath(true) : filename;
        if (path.empty()) return false;
        try {
            saveScene(scene(), path);
            filename = std::move(path);
            savedRevision = document.revision;
            lastEdit = 0;
            if (project && fs::absolute(filename).parent_path() != project->scenes()) project.reset();
            refreshProjectScenes();
            message("Cena salva em " + filename.u8string());
            return true;
        } catch (const std::exception& e) { message(e.what(),true); return false; }
    }
    bool confirmChanges() {
        if (!dirty()) return true;
        const auto answer = MessageBoxW(glfwGetWin32Window(window), L"Salvar as alterações da cena atual?",
                                        L"LukasX Studio", MB_ICONQUESTION | MB_YESNOCANCEL);
        return answer == IDNO || (answer == IDYES && save());
    }
    void replace(Scene next, fs::path path) {
        media.stopVideo();
        document = {std::move(next), -1, ++revisionCounter};
        savedRevision = document.revision;
        filename = std::move(path);
        undoStack.clear(); redoStack.clear(); lastEdit = 0;
        playing = false; looking = false; orbit = false; dragAxis = -1; clock.reset(); game.resetScenario(Scenario::City);
        hub = false;
        bookmarks = {};
        changed();
        const vec3 center = scene().objects.empty() ? vec3(2,0,-38) : scene().objects.front().position;
        camera.frame(center, 14.f, false);
    }
    void open() {
        const auto path = choosePath(false);
        if (!path.empty()) openFile(path);
    }
    void openProject() {
        const auto path = choosePath(false,true);
        if (!path.empty()) openFile(path);
    }
    void rememberProject(const fs::path& path) {
        recents.erase(std::remove(recents.begin(),recents.end(),path),recents.end());
        recents.insert(recents.begin(),path);
        if (recents.size()>8) recents.resize(8);
        if (recentFile.empty()) return;
        std::error_code error;
        fs::create_directories(recentFile.parent_path(),error);
        if (error) return;
        std::ofstream output(recentFile,std::ios::binary);
        for (const auto& recent : recents) output << std::quoted(recent.u8string()) << '\n';
    }
    void refreshProjectScenes() {
        projectScenes.clear();
        if (project) projectScenes=listProjectScenes(*project);
    }
    void enterProject(Project next) {
        auto scenes = listProjectScenes(next);
        auto starting = next.startingScene();
        if (!fs::is_regular_file(starting) && !scenes.empty()) starting = scenes.front();
        Scene initial = fs::is_regular_file(starting) ? loadScene(starting) : Scene{};
        replace(std::move(initial),starting);
        project = std::move(next);
        projectScenes = std::move(scenes);
        rememberProject(project->file);
        message("Projeto aberto: " + project->name);
    }
    void openFile(fs::path path) {
        if (!confirmChanges()) return;
        try {
            auto extension=path.extension().u8string();
            for (auto& ch:extension) ch=char(std::tolower(static_cast<unsigned char>(ch)));
            if (extension==".lxproj") enterProject(loadProject(path));
            else if (extension==".lxscene") {
                auto next=loadScene(path);
                if (project && fs::absolute(path).parent_path()!=project->scenes()) project.reset();
                replace(std::move(next),path);
                refreshProjectScenes();
                message("Cena aberta: " + path.filename().u8string());
            } else message("Escolha um arquivo .lxproj ou .lxscene",true);
        } catch (const std::exception& e) { message(e.what(),true); }
    }
    void loadWorkshop() {
        if (!fs::is_regular_file(sample)) { message("Cena de exemplo indisponivel",true); return; }
        openFile(sample);
    }
    void showHub() { hub = true; looking = false; if (!captureInterface) media.stopVideo(); }
    void clear() {
        if (confirmChanges()) { replace({},{}); message("Nova cena"); }
    }
    void runDistrict() {
        if ((filename.empty() || dirty()) && !save()) return;
        game.resetScenario(Scenario::City);
        if (!syncPreview()) return;
        if (!game.placePlayer(scene().playerSpawn.value_or(SceneSpawn{}))) {
            message("Inicio do jogador bloqueado. Ajuste o ponto inicial na aba Mundo.",true);
            return;
        }
        auto binary = executable.parent_path() / "Distrito07.exe";
        if (!fs::is_regular_file(binary)) binary = executable.parent_path() / "bin/Distrito07.exe";
        if (!fs::is_regular_file(binary)) { message("Distrito07.exe precisa estar ao lado do editor",true); return; }
        const std::wstring arguments = L"--windowed --width 1280 --height 720 --project \"" + fs::absolute(filename).wstring() + L"\"";
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(glfwGetWin32Window(window), L"open", binary.c_str(), arguments.c_str(),
                                                    binary.parent_path().c_str(), SW_SHOWNORMAL)) <= 32)
            message("Nao foi possivel abrir o Distrito 07", true);
        else message("Distrito 07 aberto com a cena salva");
    }

    bool syncPreview() {
        if (!previewDirty) return true;
        try { game.world.setScene(scene()); }
        catch (const std::exception& e) { message(e.what(),true); return false; }
        previewDirty = false;
        return true;
    }
    fs::path captureDirectory() const {
        if (project) return project->captures();
        return defaultCaptureDirectory("LukasX Studio");
    }
    void photo() {
        try { photoRequest = captureFilename(captureDirectory(),".png"); }
        catch (const std::exception& e) { message(e.what(),true); }
    }
    void video() {
        if (media.recording()) { media.stopVideo(); message("Finalizando MP4..."); return; }
        if (media.finishing()) return;
        try {
            media.startVideo(captureFilename(captureDirectory(),".mp4"));
            message(captureInterface?"Gravando a janela do Studio":"Gravando a vista 3D");
        }
        catch (const std::exception& e) { message(e.what(),true); }
    }
    void showCaptures() {
        try {
            const auto directory = captureDirectory();
            fs::create_directories(directory);
            if (reinterpret_cast<INT_PTR>(ShellExecuteW(glfwGetWin32Window(window),L"open",directory.c_str(),nullptr,
                                                        nullptr,SW_SHOWNORMAL))<=32)
                throw std::runtime_error("Nao foi possivel abrir a pasta de capturas");
        } catch (const std::exception& e) { message(e.what(),true); }
    }
    void captureFrame(unsigned framebuffer,int width,int height) {
        try {
            if (!photoRequest.empty()) {
                auto file=std::move(photoRequest);
                photoRequest.clear();
                media.photo(framebuffer,width,height,file);
                lastCapture=file;
                message("Foto salva em " + file.u8string());
            }
            media.recordFrame(framebuffer,width,height);
        } catch (const std::exception& e) { media.stopVideo(); message(e.what(),true); }
    }
    void pollMedia() {
        if (const auto result = media.takeResult()) {
            if (!result->error.empty()) message(result->error,true);
            else { lastCapture=result->file; message("Video salvo em " + result->file.u8string()); }
        }
    }
    void simulate() {
        game.resetScenario(Scenario::City);
        if (!syncPreview()) return;
        if (!playing && !game.placePlayer(scene().playerSpawn.value_or(SceneSpawn{}))) {
            message("Inicio do jogador bloqueado. Ajuste o ponto inicial na aba Mundo.",true);
            return;
        }
        playing = !playing;
        clock.reset();
        message(playing ? "Simulacao da cidade a 120 Hz" : "Simulacao pausada. Estado inicial restaurado.");
    }
    vec3 creationPosition() const {
        const vec3 direction = camera.direction();
        const float t = direction.y < -.05f ? glm::clamp(-camera.eye.y / direction.y, 2.f, 100.f) : 12.f;
        vec3 point = camera.eye + direction * t;
        point.x = glm::clamp(point.x,-HALF+1,HALF-1);
        point.z = glm::clamp(point.z,-HALF+1,HALF-1);
        if (snap) { point.x = std::round(point.x/gridStep)*gridStep; point.z = std::round(point.z/gridStep)*gridStep; }
        point.y = game.world.ground(point);
        return point;
    }
    void create(const char* name, vec3 size, vec3 color, SceneMaterial material) {
        if (scene().objects.size() >= Scene::maxObjects) { message("Limite de 1024 objetos",true); return; }
        record();
        vec3 position = creationPosition(); position.y += size.y * .5f;
        scene().objects.push_back({name,position,size,color,0.f,material});
        document.selected = int(scene().objects.size()) - 1;
        changed();
    }
    void createRoadworks() {
        const std::array<SceneObject,4> kit{{
            {"Obras / Barreira",{0,0,0},{3.5f,1.f,.55f},{.84f,.39f,.13f},0,SceneMaterial::Paint},
            {"Obras / Baliza A",{-1.35f,0,2.4f},{.22f,1.f,.22f},{.95f,.41f,.12f},0,SceneMaterial::Paint},
            {"Obras / Baliza B",{1.35f,0,2.4f},{.22f,1.f,.22f},{.95f,.41f,.12f},0,SceneMaterial::Paint},
            {"Obras / Faixa",{0,0,2.4f},{2.7f,.06f,.42f},{.76f,.54f,.16f},0,SceneMaterial::Paint,false},
        }};
        if (scene().objects.size()+kit.size()>Scene::maxObjects) { message("Limite de 1024 objetos",true); return; }
        record();
        document.selected=int(scene().objects.size());
        const vec3 center=creationPosition();
        for (auto object:kit) {
            object.position+=center;
            object.position.x=glm::clamp(object.position.x,-HALF+1,HALF-1);
            object.position.z=glm::clamp(object.position.z,-HALF+1,HALF-1);
            object.position.y=game.world.ground(object.position)+object.size.y*.5f;
            scene().objects.push_back(std::move(object));
        }
        changed();
    }
    void inspectScene() {
        if (!syncPreview()) return;
        game.resetScenario(Scenario::City);
        const bool spawnOk=game.placePlayer(scene().playerSpawn.value_or(SceneSpawn{}));
        const auto& instances=game.world.sceneInstances();
        std::size_t hidden=0, overlap=0;
        for (std::size_t a=0;a<instances.size();++a) {
            if (!instances[a].collision) continue;
            if (!instances[a].visible) ++hidden;
            for (std::size_t b=a+1;b<instances.size();++b) {
                if (!instances[b].collision) continue;
                const vec3 depth=glm::min(instances[a].bounds.hi,instances[b].bounds.hi)-
                                 glm::max(instances[a].bounds.lo,instances[b].bounds.lo);
                if (depth.x>.01f&&depth.y>.01f&&depth.z>.01f) ++overlap;
            }
        }
        sceneReport=std::string(spawnOk?"Inicio do jogador livre.":"Inicio do jogador bloqueado.")+
                    "\nColisores invisiveis: "+std::to_string(hidden)+
                    "\nPares de colisores sobrepostos: "+std::to_string(overlap);
        message(spawnOk?"Verificacao da cena concluida. Resultados na aba Mundo.":"Ajuste o inicio do jogador na aba Mundo.",!spawnOk);
    }
    void duplicate() {
        const auto* object = selected();
        if (!object || scene().objects.size() >= Scene::maxObjects) return;
        auto copy = *object;
        copy.name = "Copia de " + (copy.name.size() <= 87 ? copy.name : std::string("objeto"));
        copy.position.x = glm::clamp(copy.position.x + 1.f,-HALF+1,HALF-1);
        record();
        scene().objects.push_back(std::move(copy));
        document.selected = int(scene().objects.size()) - 1;
        changed();
    }
    void paste(bool surfaceOnly = false) {
        if (!clipboard) return;
        if (surfaceOnly) {
            auto* object = selected();
            if (!object) return;
            record();
            object->material = clipboard->material;
            object->color = clipboard->color;
        } else {
            if (scene().objects.size() == Scene::maxObjects) { message("Limite de 1024 objetos", true); return; }
            auto object = *clipboard;
            object.position = creationPosition();
            object.position.y += object.size.y * .5f;
            record();
            scene().objects.push_back(std::move(object));
            document.selected = int(scene().objects.size()) - 1;
        }
        changed();
        message(surfaceOnly ? "Material e cor aplicados" : "Objeto colado no ponto da vista");
    }
    void copyObject() {
        if (const auto* object = selected()) {
            clipboard = *object;
            message("Objeto copiado. Ctrl+V cola na cena. Ctrl+Shift+V aplica a superfície.");
        }
    }
    void mergeScene(const fs::path& path) {
        if (path.empty()) return;
        try {
            auto incoming = loadScene(path);
            const auto count = incoming.objects.size();
            if (!count) { message("A cena selecionada está vazia", true); return; }
            if (scene().objects.size() + count > Scene::maxObjects) {
                message("A importação excede o limite de 1024 objetos", true); return;
            }
            record();
            document.selected = int(scene().objects.size());
            for (auto& object : incoming.objects) scene().objects.push_back(std::move(object));
            changed();
            message(std::to_string(count) + " objetos importados nas coordenadas originais");
        } catch (const std::exception& error) { message(error.what(), true); }
    }
    bool duplicateArray() {
        const auto* object = selected();
        if (!object || arrayCount < 1 || scene().objects.size() + std::size_t(arrayCount) > Scene::maxObjects) {
            message("Selecione um objeto e respeite o limite de 1024 objetos", true); return false;
        }
        vec3 offset(0);
        if (std::abs(arraySpacing) < .01f) { message("Informe uma distância diferente de zero", true); return false; }
        offset[arrayAxis] = arraySpacing;
        const vec3 end = object->position + float(arrayCount) * offset;
        if (std::abs(end.x) > HALF - 1 || std::abs(end.z) > HALF - 1 || end.y < -40.f || end.y > 320.f) {
            message("A sequência sairia dos limites da cena", true); return false;
        }
        const auto original = *object;
        record();
        for (int i = 1; i <= arrayCount; ++i) {
            auto copy = original;
            copy.position += float(i) * offset;
            copy.name = (original.name.size() <= 90 ? original.name : std::string("Objeto")) + " / " + std::to_string(i);
            scene().objects.push_back(std::move(copy));
        }
        changed();
        message(std::to_string(arrayCount) + " cópias em sequência");
        return true;
    }
    void arrayDialog() {
        if (requestArray) {
            ImGui::OpenPopup("Duplicar em sequência"); requestArray = false;
            message("Configure a sequência de objetos");
        }
        if (!ImGui::BeginPopupModal("Duplicar em sequência", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
        ImGui::TextUnformatted("Crie cópias igualmente espaçadas em um eixo.");
        ImGui::SliderInt("Cópias", &arrayCount, 1, 64, "%d", ImGuiSliderFlags_AlwaysClamp);
        ImGui::Combo("Eixo", &arrayAxis, "X\0Y\0Z\0");
        ImGui::DragFloat("Distância (m)", &arraySpacing, .25f, -100.f, 100.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        if (primaryButton("Criar cópias") && duplicateArray()) ImGui::CloseCurrentPopup();
        ImGui::SameLine();
        if (ImGui::Button("Cancelar")) ImGui::CloseCurrentPopup();
        if (errorStatus) ImGui::TextWrapped("%s", status.c_str());
        ImGui::EndPopup();
    }
    void remove() {
        if (!selected()) return;
        record();
        scene().objects.erase(scene().objects.begin()+document.selected);
        document.selected = -1;
        changed();
    }
    void frameSelection(bool top = false) {
        orbit=false;
        if (auto* object = selected()) camera.frame(object->position, std::max(4.f,glm::length(object->size)*1.2f), top);
        else camera.frame(creationPosition(),18.f,top);
    }

    void commands() {
        const auto& io = ImGui::GetIO();
        if (io.WantTextInput || looking || dragAxis >= 0) return;
        if (io.KeyCtrl) {
            if (ImGui::IsKeyPressed(ImGuiKey_N,false)) { if (io.KeyShift) requestNewProject=true; else clear(); }
            if (ImGui::IsKeyPressed(ImGuiKey_O,false)) { if (io.KeyShift) openProject(); else open(); }
            if (!hub && ImGui::IsKeyPressed(ImGuiKey_S,false)) save(io.KeyShift);
            if (!playing) {
                if (ImGui::IsKeyPressed(ImGuiKey_Z,false)) restore(undoStack,redoStack);
                if (ImGui::IsKeyPressed(ImGuiKey_Y,false)) restore(redoStack,undoStack);
                if (ImGui::IsKeyPressed(ImGuiKey_D,false)) duplicate();
                if (!hub && ImGui::IsKeyPressed(ImGuiKey_C,false)) copyObject();
                if (!hub && ImGui::IsKeyPressed(ImGuiKey_V,false)) paste(io.KeyShift);
            }
        } else {
            if (hub&&!captureInterface) return;
            if (ImGui::IsKeyPressed(ImGuiKey_F2,false)) photo();
            if (ImGui::IsKeyPressed(ImGuiKey_F4,false)) video();
            if (hub) return;
            if (ImGui::IsKeyPressed(ImGuiKey_F11,false)) focusViewport=!focusViewport;
            if (ImGui::IsKeyPressed(ImGuiKey_F,false)) frameSelection();
            if (!playing && ImGui::IsKeyPressed(ImGuiKey_Delete,false)) remove();
            if (ImGui::IsKeyPressed(ImGuiKey_W,false)) tool=Tool::Move;
            if (ImGui::IsKeyPressed(ImGuiKey_E,false)) tool=Tool::Rotate;
            if (ImGui::IsKeyPressed(ImGuiKey_R,false)) tool=Tool::Scale;
        }
    }

    void menu() {
        if (!ImGui::BeginMenuBar()) return;
        if (ImGui::BeginMenu("Projeto")) {
            if (ImGui::MenuItem("Tela inicial")) showHub();
            if (ImGui::MenuItem("Novo projeto...", "Ctrl+Shift+N")) requestNewProject=true;
            if (ImGui::MenuItem("Abrir projeto...", "Ctrl+Shift+O")) openProject();
            ImGui::Separator();
            if (ImGui::MenuItem("Nova cena", "Ctrl+N")) clear();
            if (ImGui::MenuItem("Abrir cena...", "Ctrl+O")) open();
            if (ImGui::MenuItem("Importar objetos de outra cena...",nullptr,false,!hub&&!playing)) mergeScene(choosePath(false));
            if (ImGui::MenuItem("Salvar", "Ctrl+S",false,!hub)) save();
            if (ImGui::MenuItem("Salvar como...", "Ctrl+Shift+S",false,!hub)) save(true);
            if (ImGui::MenuItem("Verificar cena",nullptr,false,!playing)) inspectScene();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Captura")) {
            const bool available=!hub||captureInterface;
            if (ImGui::MenuItem("Tirar foto PNG", "F2", false, available)) photo();
            if (ImGui::MenuItem(media.recording()?"Parar gravação":"Gravar vídeo MP4", "F4", false, available&&!media.finishing())) video();
            ImGui::Separator();
            ImGui::MenuItem("Incluir a interface",nullptr,&captureInterface,!media.recording()&&!media.finishing()&&photoRequest.empty());
            if (ImGui::MenuItem("Abrir pasta de capturas")) showCaptures();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Editar")) {
            if (ImGui::MenuItem("Desfazer", "Ctrl+Z", false, !playing && !undoStack.empty())) restore(undoStack,redoStack);
            if (ImGui::MenuItem("Refazer", "Ctrl+Y", false, !playing && !redoStack.empty())) restore(redoStack,undoStack);
            if (ImGui::MenuItem("Duplicar", "Ctrl+D", false, !playing && selected())) duplicate();
            if (ImGui::MenuItem("Duplicar em sequência...",nullptr,false,!hub&&!playing&&selected())) requestArray=true;
            if (ImGui::MenuItem("Copiar objeto", "Ctrl+C", false, !hub&&!playing&&selected())) copyObject();
            if (ImGui::MenuItem("Colar objeto", "Ctrl+V", false, !hub&&!playing&&clipboard.has_value())) paste();
            if (ImGui::MenuItem("Colar superfície", "Ctrl+Shift+V", false, !hub&&!playing&&clipboard&&selected())) paste(true);
            if (ImGui::MenuItem("Excluir", "Del", false, !playing && selected())) remove();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Vista")) {
            if (ImGui::MenuItem("Focar selecao", "F")) frameSelection();
            if (ImGui::MenuItem("Vista superior")) frameSelection(true);
            ImGui::MenuItem("Grade", nullptr, &grid);
            ImGui::MenuItem("Colisores", nullptr, &colliders);
            ImGui::MenuItem("Expandir vista 3D", "F11", &focusViewport,!hub);
            if (ImGui::BeginMenu("Câmeras salvas",!hub)) {
                for (int i=0;i<int(bookmarks.size());++i) {
                    const auto slot=std::to_string(i+1);
                    if (ImGui::MenuItem(("Salvar câmera " + slot).c_str())) bookmarks[i]=camera;
                    if (ImGui::MenuItem(("Ir para câmera " + slot).c_str(),nullptr,false,bookmarks[i].has_value())) {
                        camera=*bookmarks[i]; orbit=false;
                    }
                }
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem("Recarregar shaders")) { renderer.reload(true); message(renderer.assetStatus()); }
            ImGui::EndMenu();
        }
        ImGui::EndMenuBar();
    }

    void hierarchy(ImVec2 size) {
        ImGui::BeginChild("Objetos", size, ImGuiChildFlags_Borders);
        if (project && ImGui::CollapsingHeader("CENAS DO PROJETO",ImGuiTreeNodeFlags_DefaultOpen)) {
            for (const auto& path:projectScenes) {
                const auto label=path.stem().u8string();
                ImGui::PushID(path.u8string().c_str());
                if (ImGui::Selectable(label.c_str(),filename==path) && filename!=path) {
                    openFile(path);
                    ImGui::PopID();
                    break;
                }
                ImGui::PopID();
            }
            if (ImGui::SmallButton("Nova cena")) clear();
            ImGui::Separator();
        }
        ImGui::TextColored(accent,"OBJETOS DA CENA");
        ImGui::SameLine(); ImGui::TextDisabled("%zu",scene().objects.size());
        ImGui::BeginDisabled(playing);
        if (ImGui::Button("Adicionar +", {-1,0})) ImGui::OpenPopup("Adicionar objeto");
        if (ImGui::BeginPopup("Adicionar objeto")) {
            if (ImGui::MenuItem("Bloco")) create("Bloco",{1,1,1},{.48f,.52f,.56f},SceneMaterial::Concrete);
            if (ImGui::MenuItem("Barreira")) create("Barreira",{3.4f,1,.6f},{.83f,.39f,.14f},SceneMaterial::Paint);
            if (ImGui::MenuItem("Plataforma")) create("Plataforma",{5,.3f,5},{.32f,.44f,.51f},SceneMaterial::Metal);
            if (ImGui::MenuItem("Painel de vidro")) create("Painel de vidro",{2,2.2f,.12f},{.27f,.59f,.74f},SceneMaterial::Glass);
            if (ImGui::MenuItem("Poste de metal")) create("Poste de metal",{.22f,4.2f,.22f},{.31f,.34f,.38f},SceneMaterial::Metal);
            if (ImGui::MenuItem("Faixa emissiva")) create("Faixa emissiva",{2.5f,.12f,.12f},{.35f,.79f,1.f},SceneMaterial::Emissive);
            if (ImGui::MenuItem("Contêiner")) create("Contêiner",{2.45f,2.6f,6.05f},{.61f,.25f,.16f},SceneMaterial::Paint);
            if (ImGui::MenuItem("Kit de obras (4 objetos)")) createRoadworks();
            ImGui::EndPopup();
        }
        ImGui::EndDisabled();
        ImGui::SetNextItemWidth(-1);
        if (ImGui::InputTextWithHint("##Filtro","Filtrar pelo nome",filter.InputBuf,IM_ARRAYSIZE(filter.InputBuf)))
            filter.Build();
        ImGui::Separator();
        for (std::size_t i = 0; i < scene().objects.size(); ++i) {
            const auto& object = scene().objects[i];
            if (!filter.PassFilter(object.name.c_str())) continue;
            ImGui::PushID(int(i));
            if (!object.visible) ImGui::PushStyleColor(ImGuiCol_Text,{.51f,.57f,.63f,1});
            const bool hit = ImGui::Selectable(object.name.c_str(), document.selected == int(i), ImGuiSelectableFlags_AllowDoubleClick);
            if (!object.visible) ImGui::PopStyleColor();
            if (hit) {
                document.selected = int(i);
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) frameSelection();
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
    }

    void inspectObject() {
        auto* object = selected();
        if (!object) { ImGui::TextWrapped("Selecione um objeto na lista ou na vista 3D."); return; }
        char name[97]{};
        std::copy(object->name.begin(),object->name.end(),name);
        ImGui::SetNextItemWidth(-1);
        edit(ImGui::InputText("##Nome", name, sizeof(name)) && name[0], [&]{object->name=name;});
        ImGui::SeparatorText("Transformacao");
        vec3 position = object->position, size = object->size, color = object->color;
        float yaw = object->yaw;
        ImGui::TextDisabled("Posicao X / Y / Z (m)"); ImGui::SetNextItemWidth(-1);
        edit(ImGui::DragFloat3("##Posicao",&position.x,.05f,-HALF+1,HALF-1,"%.2f",ImGuiSliderFlags_AlwaysClamp),[&]{
            position.y=glm::clamp(position.y,-40.f,320.f); object->position=position;
        });
        ImGui::TextDisabled("Dimensoes X / Y / Z (m)"); ImGui::SetNextItemWidth(-1);
        edit(ImGui::DragFloat3("##Dimensoes",&size.x,.05f,.05f,200.f,"%.2f",ImGuiSliderFlags_AlwaysClamp),[&]{object->size=size;});
        ImGui::TextDisabled("Rotacao Y (graus)"); ImGui::SetNextItemWidth(-1);
        edit(ImGui::DragFloat("##Rotacao",&yaw,1.f,-360.f,360.f,"%.1f",ImGuiSliderFlags_AlwaysClamp),[&]{object->yaw=yaw;});
        if (ImGui::Button("Apoiar no solo", {-1,0})) {
            record(); object->position.y=game.world.ground(object->position)+object->size.y*.5f; changed();
        }
        ImGui::SeparatorText("Superficie");
        int material = int(object->material);
        constexpr const char* materials[] = {"Concreto","Asfalto","Edificio","Pintura","Metal","Vidro","Emissivo"};
        ImGui::SetNextItemWidth(-1);
        edit(ImGui::Combo("##Material",&material,materials,IM_ARRAYSIZE(materials)),[&]{object->material=SceneMaterial(material);});
        ImGui::SetNextItemWidth(-1);
        edit(ImGui::ColorEdit3("##Cor",&color.x,ImGuiColorEditFlags_Float),[&]{object->color=glm::clamp(color,0.f,1.f);});
        bool visible=object->visible, collision=object->collision;
        edit(ImGui::Checkbox("Visivel",&visible),[&]{object->visible=visible;});
        edit(ImGui::Checkbox("Colisao (caixa alinhada)",&collision),[&]{object->collision=collision;});
        ImGui::SetItemTooltip("A colisao cobre a caixa girada no menor volume alinhado aos eixos do mundo.");
        ImGui::Separator();
        if (ImGui::Button("Duplicar")) duplicate();
        ImGui::SameLine();
        if (ImGui::Button("Excluir")) remove();
    }

    void inspectWorld() {
        if (ImGui::Button("Verificar cena",{-1,0})) inspectScene();
        if (!sceneReport.empty()) ImGui::TextWrapped("%s",sceneReport.c_str());
        ImGui::SeparatorText("Clima");
        float daylight=scene().daylight, rain=scene().rain;
        ImGui::TextDisabled("Ciclo de luz"); ImGui::SetNextItemWidth(-1);
        edit(ImGui::SliderFloat("##Luz",&daylight,0,1,"%.2f",ImGuiSliderFlags_AlwaysClamp),[&]{scene().daylight=daylight;});
        ImGui::TextDisabled("Intensidade da chuva"); ImGui::SetNextItemWidth(-1);
        edit(ImGui::SliderFloat("##Chuva",&rain,0,1,"%.2f",ImGuiSliderFlags_AlwaysClamp),[&]{scene().rain=rain;});
        ImGui::SeparatorText("Inicio do jogador");
        bool enabled=scene().playerSpawn.has_value();
        edit(ImGui::Checkbox("Usar posicao personalizada",&enabled),[&]{
            if (enabled) scene().playerSpawn.emplace(); else scene().playerSpawn.reset();
        });
        if (!scene().playerSpawn) return;
        if (ImGui::Button("Usar ponto da vista",{-1,0})) {
            record(); scene().playerSpawn=SceneSpawn{creationPosition(),glm::degrees(camera.yaw)}; changed();
        }
        auto spawn=*scene().playerSpawn;
        ImGui::SetNextItemWidth(-1);
        edit(ImGui::DragFloat3("##Inicio",&spawn.position.x,.1f,-HALF+1,HALF-1,"%.2f",ImGuiSliderFlags_AlwaysClamp),[&]{
            spawn.position.y=glm::clamp(spawn.position.y,-40.f,320.f); scene().playerSpawn=spawn;
        });
        ImGui::TextDisabled("Orientacao inicial"); ImGui::SetNextItemWidth(-1);
        edit(ImGui::DragFloat("##InicioYaw",&spawn.yaw,1.f,-360,360,"%.1f",ImGuiSliderFlags_AlwaysClamp),[&]{scene().playerSpawn=spawn;});
    }

    void inspector(ImVec2 size) {
        ImGui::BeginChild("Inspetor",size,ImGuiChildFlags_Borders);
        ImGui::TextColored(accent,"INSPETOR");
        if (ImGui::BeginTabBar("Propriedades")) {
            ImGui::BeginDisabled(playing);
            if (ImGui::BeginTabItem("Objeto")) { inspectObject(); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Mundo")) { inspectWorld(); ImGui::EndTabItem(); }
            ImGui::EndDisabled();
            ImGui::EndTabBar();
        }
        ImGui::SeparatorText("Vista 3D");
        ImGui::Checkbox("Grade",&grid); ImGui::SameLine(); ImGui::Checkbox("Colisores",&colliders);
        ImGui::Checkbox("Encaixar na grade",&snap);
        if (snap) {
            ImGui::TextDisabled("Intervalo (m)"); ImGui::SetNextItemWidth(-1);
            ImGui::DragFloat("##Intervalo",&gridStep,.05f,.1f,20.f,"%.2f",ImGuiSliderFlags_AlwaysClamp);
            ImGui::TextDisabled("Intervalo angular"); ImGui::SetNextItemWidth(-1);
            ImGui::DragFloat("##Angulo",&angleStep,1.f,1.f,90.f,"%.0f graus",ImGuiSliderFlags_AlwaysClamp);
        }
        ImGui::TextDisabled("Velocidade da camera"); ImGui::SetNextItemWidth(-1);
        ImGui::DragFloat("##Velocidade",&speed,.25f,1.f,100.f,"%.0f m/s",ImGuiSliderFlags_AlwaysClamp);
        ImGui::EndChild();
    }

    void moveCamera(bool hovered,float dt) {
        const auto& io=ImGui::GetIO();
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) looking=true;
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Right)) looking=false;
        if (looking) {
            orbit=false;
            camera.yaw=std::remainder(camera.yaw+io.MouseDelta.x*.004f,2*PI);
            camera.pitch=glm::clamp(camera.pitch-io.MouseDelta.y*.004f,-1.56f,1.56f);
            const auto front=camera.direction();
            const auto right=glm::normalize(glm::cross(front,vec3(0,1,0)));
            vec3 movement{};
            movement += front * float(ImGui::IsKeyDown(ImGuiKey_W)-ImGui::IsKeyDown(ImGuiKey_S));
            movement += right * float(ImGui::IsKeyDown(ImGuiKey_D)-ImGui::IsKeyDown(ImGuiKey_A));
            movement.y += float(ImGui::IsKeyDown(ImGuiKey_E)-ImGui::IsKeyDown(ImGuiKey_Q));
            if (glm::dot(movement,movement)>0) camera.eye+=glm::normalize(movement)*speed*dt*(io.KeyShift?3.f:1.f);
        }
        if (hovered && io.MouseWheel!=0) { orbit=false; camera.eye+=camera.direction()*io.MouseWheel*speed*.25f; }
    }

    static mat4 viewProjection(const Camera& view,float aspect) {
        return glm::perspective(view.fov,aspect,.16f,750.f)*glm::lookAt(view.eye,view.target,vec3(0,1,0));
    }
    static bool projectPoint(vec3 point,const mat4& vp,ImVec2 start,ImVec2 size,ImVec2& out) {
        const vec4 clip=vp*vec4(point,1);
        if (clip.w<=.05f) return false;
        out={start.x+(clip.x/clip.w*.5f+.5f)*size.x,start.y+(.5f-clip.y/clip.w*.5f)*size.y};
        return true;
    }
    static float axisValue(vec3 eye,vec3 ray,vec3 center,vec3 axis) {
        const float slope=glm::dot(axis,ray);
        const vec3 from=eye-center;
        return (glm::dot(axis,from)-slope*glm::dot(ray,from))/std::max(.001f,1.f-slope*slope);
    }
    static std::optional<float> polarAngle(vec3 eye,vec3 ray,vec3 center) {
        if (std::abs(ray.y)<.0001f) return std::nullopt;
        const float distance=(center.y-eye.y)/ray.y;
        const vec3 point=eye+ray*distance-center;
        if (distance<=0||point.x*point.x+point.z*point.z<.001f) return std::nullopt;
        return glm::degrees(std::atan2(-point.z,point.x));
    }
    static float distanceToSegment(vec2 mouse,vec2 start,vec2 end,float limit=0.f) {
        const vec2 delta=end-start;
        const float norm=glm::dot(delta,delta);
        if (norm<1.f) return glm::distance(mouse,start);
        return glm::distance(mouse,start+glm::clamp(glm::dot(mouse-start,delta)/norm,limit,1.f)*delta);
    }
    void beginDrag(int axis,float value,float start,vec3 origin,vec3 direction={}) {
        dragAxis=axis; dragStart=start; dragValue=value; dragOrigin=origin; dragDirection=direction; dragRecorded=false;
    }
    void updateDrag(SceneObject& object,vec3 eye,vec3 ray) {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) { dragAxis=-1; return; }
        float value=dragValue;
        float* field=nullptr;
        if (tool==Tool::Rotate) {
            const auto angle=polarAngle(eye,ray,dragOrigin);
            if (!angle) return;
            value=std::remainder(dragValue+std::remainder(*angle-dragStart,360.f),360.f);
            if (snap) value=std::round(value/angleStep)*angleStep;
            field=&object.yaw;
        } else {
            const float change=axisValue(eye,ray,dragOrigin,dragDirection)-dragStart;
            value+=tool==Tool::Scale?2.f*change:change;
            if (snap) value=std::round(value/gridStep)*gridStep;
            if (tool==Tool::Scale) { value=glm::clamp(value,.05f,200.f); field=&object.size[dragAxis]; }
            else {
                value=dragAxis==1?glm::clamp(value,-40.f,320.f):glm::clamp(value,-HALF+1,HALF-1);
                field=&object.position[dragAxis];
            }
        }
        if (*field!=value) {
            if (!dragRecorded) { record(); dragRecorded=true; }
            *field=value; changed();
        }
    }
    bool rotationGizmo(const SceneObject& object,const mat4& vp,ImVec2 start,ImVec2 size,vec2 mouse,float length) {
        auto* draw=ImGui::GetWindowDrawList();
        const auto color=dragAxis>=0?IM_COL32(255,236,131,255):IM_COL32(120,232,145,255);
        bool hovered=false;
        const float radius=std::max(length*.85f,glm::length(vec2(object.size.x,object.size.z))*.55f);
        ImVec2 previous;
        bool previousValid=false;
        for (int i=0;i<=48;++i) {
            const float angle=float(i)*2.f*PI/48.f;
            ImVec2 next;
            const bool visible=projectPoint(object.position+vec3(std::cos(angle)*radius,0,std::sin(angle)*radius),vp,start,size,next);
            if (visible&&previousValid) {
                draw->AddLine(previous,next,color,2.5f);
                hovered|=distanceToSegment(mouse,{previous.x,previous.y},{next.x,next.y})<9.f;
            }
            if (visible) previous=next;
            previousValid=visible;
        }
        return hovered;
    }
    void selectAt(vec3 eye,vec3 direction) {
        float closest=750.f; document.selected=-1;
        for (std::size_t i=0;i<scene().objects.size();++i) {
            const auto hit=pickSceneObject(scene().objects[i],eye,direction);
            if (hit&&*hit<closest) { closest=*hit; document.selected=int(i); }
        }
    }
    void gizmo(ImVec2 start,ImVec2 size,bool hovered,const Camera& view) {
        const auto vp=viewProjection(view,size.x/size.y);
        const auto& io=ImGui::GetIO();
        const vec2 mouse(io.MousePos.x,io.MousePos.y);
        const vec2 ndc((mouse.x-start.x)*2.f/size.x-1.f,1.f-(mouse.y-start.y)*2.f/size.y);
        const vec4 farPoint=glm::inverse(vp)*vec4(ndc,1,1);
        const vec3 ray=glm::normalize(vec3(farPoint)/farPoint.w-view.eye);
        const bool clicked=hovered&&!looking&&ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        auto* object=selected();
        if (object && !playing) {
            auto* draw=ImGui::GetWindowDrawList();
            const ImU32 colors[]={IM_COL32(247,95,96,255),IM_COL32(120,232,145,255),IM_COL32(97,166,254,255)};
            const float length=glm::clamp(glm::distance(view.eye,object->position)*.12f,1.f,25.f);
            if (tool==Tool::Rotate) {
                draw->PushClipRect(start,{start.x+size.x,start.y+size.y},true);
                const bool hit=rotationGizmo(*object,vp,start,size,mouse,length);
                draw->PopClipRect();
                if (dragAxis>=0) { updateDrag(*object,view.eye,ray); return; }
                if (clicked&&hit) {
                    if (const auto angle=polarAngle(view.eye,ray,object->position)) beginDrag(1,object->yaw,*angle,object->position);
                    return;
                }
                if (clicked) selectAt(view.eye,ray);
                return;
            }
            ImVec2 origin;
            int axisHit=-1; float closest=10.f;
            const mat4 axesMatrix=glm::rotate(mat4(1),glm::radians(tool==Tool::Scale?object->yaw:0.f),vec3(0,1,0));
            if (projectPoint(object->position,vp,start,size,origin)) {
                draw->PushClipRect(start,{start.x+size.x,start.y+size.y},true);
                for (int index=0;index<3;++index) {
                    const vec3 axis(axesMatrix[index]);
                    ImVec2 end;
                    if (!projectPoint(object->position+axis*length,vp,start,size,end)) continue;
                    const vec2 a(origin.x,origin.y),b(end.x,end.y);
                    if (glm::distance(a,b)<9.f) continue;
                    const float distance=distanceToSegment(mouse,a,b,.23f);
                    if (distance<closest) { closest=distance; axisHit=index; }
                    const auto color=dragAxis==index?IM_COL32(255,236,131,255):colors[index];
                    draw->AddLine(origin,end,color,3.f);
                    if (tool==Tool::Scale) draw->AddRectFilled({end.x-5,end.y-5},{end.x+5,end.y+5},color);
                    else draw->AddCircleFilled(end,5.f,color);
                    constexpr const char* axes[]={"X","Y","Z"};
                    draw->AddText({end.x+7,end.y-7},color,axes[index]);
                }
                draw->PopClipRect();
            }
            if (clicked&&axisHit>=0) {
                const vec3 axis(axesMatrix[axisHit]);
                const float value=tool==Tool::Scale?object->size[axisHit]:object->position[axisHit];
                beginDrag(axisHit,value,axisValue(view.eye,ray,object->position,axis),object->position,axis);
                return;
            }
            if (dragAxis>=0) {
                updateDrag(*object,view.eye,ray);
                return;
            }
        }
        if (clicked) selectAt(view.eye,ray);
    }

    static void outline(std::vector<DebugLine>& lines,const Bounds& b,vec4 color) {
        for (int mask=0;mask<8;++mask) {
            const vec3 from(mask&1?b.hi.x:b.lo.x,mask&2?b.hi.y:b.lo.y,mask&4?b.hi.z:b.lo.z);
            for (int axis=0;axis<3;++axis) if (!(mask&(1<<axis))) {
                vec3 to=from; to[axis]=b.hi[axis]; lines.push_back({from,to,color});
            }
        }
    }
    std::vector<DebugLine> guides() const {
        std::vector<DebugLine> lines;
        if (grid) {
            const vec3 center=creationPosition();
            const float x=std::round(center.x/5.f)*5.f,z=std::round(center.z/5.f)*5.f,y=center.y+.04f;
            const vec4 color(.37f,.64f,.60f,.33f);
            for (int i=-6;i<=6;++i) {
                const float n=float(i)*5.f;
                lines.push_back({{x+n,y,z-30},{x+n,y,z+30},color});
                lines.push_back({{x-30,y,z+n},{x+30,y,z+n},color});
            }
        }
        const auto& instances=game.world.sceneInstances();
        for (std::size_t i=0;i<instances.size();++i) {
            const bool active=int(i)==document.selected;
            if (active || (colliders&&instances[i].collision))
                outline(lines,instances[i].bounds,active?vec4(.46f,.96f,.81f,.92f):vec4(.99f,.60f,.20f,.58f));
        }
        if (document.scene.playerSpawn) {
            const auto& spawn=*document.scene.playerSpawn;
            const vec3 p=spawn.position+vec3(0,.1f,0), nose=p+forward(glm::radians(spawn.yaw))*1.6f;
            const vec4 color(.84f,.71f,1.f,1.f);
            lines.push_back({p-vec3(.4f,0,0),p+vec3(.4f,0,0),color});
            lines.push_back({p,p+vec3(0,1.6f,0),color});
            lines.push_back({p,nose,color});
        }
        return lines;
    }
    void viewport(ImVec2 size,float dt) {
        ImGui::BeginChild("Viewport",size,ImGuiChildFlags_Borders,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::TextColored(accent,"VISTA 3D"); ImGui::SameLine();
        ImGui::TextDisabled("RMB + WASD / Q E   |   F: foco");
        ImGui::SameLine(); if (ImGui::SmallButton("Superior")) frameSelection(true);
        ImGui::SameLine();
        if (ImGui::SmallButton(orbit?"Parar orbita":"Orbitar")) {
            if (orbit) orbit=false;
            else {
                orbitPivot=selected()?selected()->position:creationPosition();
                camera.aim(orbitPivot);
                orbit=true;
            }
        }
        ImGui::BeginDisabled(playing||dragAxis>=0);
        const auto toolButton=[&](const char* label,Tool next) {
            const bool active=tool==next;
            if (active) ImGui::PushStyleColor(ImGuiCol_Button,{.24f,.44f,.40f,1});
            if (ImGui::SmallButton(label)) tool=next;
            if (active) ImGui::PopStyleColor();
        };
        toolButton("Mover (W)",Tool::Move); ImGui::SameLine();
        toolButton("Girar (E)",Tool::Rotate); ImGui::SameLine();
        toolButton("Escalar (R)",Tool::Scale);
        ImGui::EndDisabled();
        const auto available=ImGui::GetContentRegionAvail();
        if (available.x>2 && available.y>2) {
            const auto scale=ImGui::GetIO().DisplayFramebufferScale;
            const float targetScale=std::min(scale.x,1920.f/available.x);
            preview.resize(std::max(2,int(available.x*targetScale)),std::max(2,int(available.y*targetScale)));
            const auto cameraView=camera.camera();
            syncPreview();
            const bool showGuides=captureInterface||(!media.recording()&&photoRequest.empty());
            const auto lines=showGuides?guides():std::vector<DebugLine>{};
            View view;
            view.w=preview.width; view.h=preview.height; view.dt=dt; view.alpha=playing?clock.alpha():1.f;
            view.clock=scene().daylight; view.rain=scene().rain; view.debug=showGuides; view.debugLines=&lines;
            view.hud=false; view.outputFramebuffer=preview.framebuffer;
            stats=renderer.draw(game,cameraView,view);
            if (!captureInterface) captureFrame(preview.framebuffer,preview.width,preview.height);
            const auto start=ImGui::GetCursorScreenPos();
            ImGui::Image(ImTextureRef(static_cast<ImTextureID>(preview.texture)),available,{0,1},{1,0});
            const bool hovered=ImGui::IsItemHovered();
            gizmo(start,available,hovered,cameraView);
            moveCamera(hovered,dt);
        }
        ImGui::EndChild();
    }

    void projectDialog() {
        if (requestNewProject) { ImGui::OpenPopup("Criar projeto"); requestNewProject=false; }
        const auto size=ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos({size.x*.5f,size.y*.5f},ImGuiCond_Appearing,{.5f,.5f});
        ImGui::SetNextWindowSize({560,0},ImGuiCond_Appearing);
        if (!ImGui::BeginPopupModal("Criar projeto",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) return;
        studioMark(32); ImGui::SameLine();
        ImGui::PushFont(nullptr,23.f);
        ImGui::TextUnformatted("Novo projeto");
        ImGui::PopFont();
        ImGui::Separator();
        ImGui::TextDisabled("NOME DO PROJETO");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##Projeto","Nome do projeto",projectName,IM_ARRAYSIZE(projectName));
        ImGui::TextDisabled("PASTA DE DESTINO");
        ImGui::TextWrapped("%s",projectParent.u8string().c_str());
        if (ImGui::Button("Escolher pasta...")) {
            const auto chosen=chooseFolder(glfwGetWin32Window(window));
            if (!chosen.empty()) projectParent=chosen;
        }
        ImGui::Checkbox("Começar com a Oficina do Distrito 07",&workshopTemplate);
        if (errorStatus) ImGui::TextColored({1,.46f,.43f,1},"%s",status.c_str());
        ImGui::Separator();
        if (primaryButton("Criar projeto",{160,36})) {
            try {
                validateProjectName(projectName);
                if (confirmChanges()) {
                    const auto initial=workshopTemplate?loadScene(sample):Scene{};
                    fs::create_directories(projectParent);
                    enterProject(createProject(projectParent/fs::u8path(projectName),projectName,initial));
                    projectName[0]=0;
                    ImGui::CloseCurrentPopup();
                }
            } catch (const std::exception& e) { message(e.what(),true); }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancelar",{100,36})) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    void drawHomePreview() {
        if (homePreview.texture) return;
        auto sampleGame=std::make_unique<Game>();
        View view;
        view.w=720; view.h=360; view.hud=false; view.clock=.674f; view.alpha=1.f;
        vec3 center{4,0,-41};
        try {
            const auto sampleScene=loadScene(sample);
            sampleGame->world.setScene(sampleScene);
            view.clock=sampleScene.daylight; view.rain=sampleScene.rain;
            if (!sampleScene.objects.empty()) center=sampleScene.objects.front().position;
        } catch (const std::exception&) {
            // Use the base city when the optional sample file is unavailable.
        }
        homePreview.resize(view.w,view.h);
        view.outputFramebuffer=homePreview.framebuffer;
        renderer.draw(*sampleGame,{center+vec3(19,12,26),center,glm::radians(54.f)},view);
    }

    void startScreen(ImVec2 size) {
        const float width=std::min(size.x-48.f,1190.f);
        const float inset=(size.x-width)*.5f;
        ImGui::SetCursorPos({inset,std::clamp(size.y*.09f,40.f,78.f)});
        const float height=std::clamp(size.y*.43f,245.f,366.f);
        const float left=width*.41f;
        ImGui::BeginChild("Inicio Studio",{left,height},ImGuiChildFlags_Borders);
        studioMark(49.f);
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::PushFont(nullptr,size.x<850?28.f:37.f);
        ImGui::TextUnformatted("LukasX Studio");
        ImGui::PopFont();
        ImGui::TextColored(accent,"Versão " LUKASX_VERSION);
        ImGui::EndGroup();
        ImGui::Spacing();
        ImGui::TextWrapped("Crie cenas 3D, organize seus projetos e teste tudo no Distrito 07.");
        ImGui::Spacing();
        if (primaryButton("+  Novo projeto",{-1,43})) { requestNewProject=true; errorStatus=false; }
        if (ImGui::Button("Abrir projeto...",{-1,37})) openProject();
        if ((project||!filename.empty()||dirty()) && ImGui::Button("Voltar ao editor",{-1,34})) hub=false;
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("Oficina em destaque",{width-left-ImGui::GetStyle().ItemSpacing.x,height},ImGuiChildFlags_Borders);
        drawHomePreview();
        const auto available=ImGui::GetContentRegionAvail();
        const float imageHeight=std::max(90.f,available.y-62.f);
        const float imageWidth=std::min(available.x,imageHeight*2.f);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX()+(available.x-imageWidth)*.5f);
        ImGui::Image(ImTextureRef(static_cast<ImTextureID>(homePreview.texture)),{imageWidth,imageWidth*.5f},{0,1},{1,0});
        ImGui::TextUnformatted("Oficina do Distrito 07");
        ImGui::SameLine();
        if (ImGui::Button("Abrir exemplo")) loadWorkshop();
        ImGui::EndChild();
        ImGui::SetCursorPosX(inset);
        const float recentWidth=width*.64f;
        const float panelHeight=std::clamp(ImGui::GetContentRegionAvail().y-18.f,130.f,250.f);
        ImGui::BeginChild("Projetos recentes",{recentWidth,panelHeight},ImGuiChildFlags_Borders);
        ImGui::TextColored(accent,"Projetos recentes");
        ImGui::Separator();
        if (recents.empty()) ImGui::TextDisabled("Os projetos que você abrir aparecem aqui.");
        for (const auto& path:recents) {
            ImGui::PushID(path.u8string().c_str());
            if (ImGui::Selectable(path.parent_path().filename().u8string().c_str())) {
                openFile(path);
                ImGui::PopID();
                break;
            }
            ImGui::TextDisabled("%s",path.u8string().c_str());
            ImGui::PopID();
        }
        if (errorStatus) ImGui::TextWrapped("%s",status.c_str());
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("Outras ações",{width-recentWidth-ImGui::GetStyle().ItemSpacing.x,panelHeight},ImGuiChildFlags_Borders);
        ImGui::TextColored(accent,"Arquivos e capturas");
        ImGui::Separator();
        if (ImGui::Button("Abrir cena .lxscene...",{-1,0})) open();
        if (ImGui::Button("Abrir pasta de capturas",{-1,0})) showCaptures();
        if (media.recording()) ImGui::TextColored({1,.42f,.41f,1},"REC  |  F4 para parar");
        ImGui::EndChild();
    }

    void workspaceHeader(float width) {
        studioMark(38.f);
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::TextColored(accent,"%s",project?project->name.c_str():"LukasX Studio");
        ImGui::PushFont(nullptr,21.f);
        ImGui::TextUnformatted(filename.empty()?"Cena sem título":filename.stem().u8string().c_str());
        ImGui::PopFont();
        ImGui::EndGroup();
        if (dirty()) { ImGui::SameLine(); ImGui::TextColored({1,.72f,.39f,1},"Alterações por salvar"); }
        ImGui::Separator();
        if (ImGui::Button("Início")) showHub(); ImGui::SameLine();
        if (ImGui::Button("Abrir cena")) open(); ImGui::SameLine();
        if (ImGui::Button("Salvar")) save(); ImGui::SameLine();
        if (ImGui::Button(playing?"Parar simulação":"Simular")) simulate(); ImGui::SameLine();
        ImGui::BeginDisabled(playing);
        if (primaryButton("Salvar e jogar")) runDistrict();
        ImGui::EndDisabled();
        if (width>790.f) ImGui::SameLine(width-305.f);
        if (ImGui::Button("Foto PNG")) photo();
        ImGui::SameLine();
        ImGui::BeginDisabled(media.finishing());
        if (primaryButton(media.recording()?"Parar REC":"Gravar MP4",{0,0},media.recording()?danger:primary)) video();
        ImGui::EndDisabled();
        if (media.recording()) { ImGui::SameLine(); ImGui::TextColored({1,.35f,.34f,1},"REC"); }
    }

public:
    Editor(GLFWwindow* handle,fs::path exe,const fs::path& assets,bool automation)
        : window(handle), executable(std::move(exe)), sample(assets.parent_path()/"projects/Oficina-Distrito-07.lxscene"),
          renderer(assets / "shaders", 768) {
        if (!fs::is_regular_file(sample)) sample=executable.parent_path().parent_path()/"projects/Oficina-Distrito-07.lxscene";
        const auto documents=knownFolder(FOLDERID_Documents);
        projectParent=(documents.empty()?fs::current_path():documents)/"LukasX Studio/Projetos";
        const auto local=knownFolder(FOLDERID_LocalAppData);
        if (!automation&&!local.empty()) recentFile=local/"LukasX Studio/recent.txt";
        std::ifstream input(recentFile,std::ios::binary);
        std::string path;
        while (recents.size()<8 && input>>std::quoted(path)) if (!path.empty()) recents.push_back(fs::u8path(path));
        camera.frame({2,0,-38},14,false);
    }
    bool load(const fs::path& path) {
        openFile(path);
        return !errorStatus;
    }
    void mediaSmoke(const fs::path& directory,bool includeInterface) {
        captureInterface=includeInterface;
        fs::create_directories(directory);
        photoRequest=directory/"Foto.png";
        media.startVideo(directory/"Gravacao.mp4");
        orbitPivot=selected()?selected()->position:creationPosition();
        orbit=true;
    }
    void stopMediaSmoke() { media.stopVideo(); }
    bool mediaDone() const { return !media.recording()&&!media.finishing(); }
    bool mediaOk() const { return !errorStatus&&!lastCapture.empty()&&lastCapture.extension()==L".mp4"; }
    const std::string& mediaStatus() const { return status; }
    void captureWindow(int width,int height) { if (captureInterface) captureFrame(0,width,height); }
    void selectFirst() { if (!scene().objects.empty()) document.selected=0; }
    void exerciseHistory() {
        const auto count=scene().objects.size();
        if (count>=Scene::maxObjects) return;
        const auto initial=document;
        create("Teste",{1,1,1},{.4f,.5f,.6f},SceneMaterial::Concrete);
        const auto check=[&](std::size_t expected) {
            if (scene().objects.size()!=expected) throw std::runtime_error("Falha no historico de edicao");
        };
        check(count+1);
        restore(undoStack,redoStack); check(count);
        restore(redoStack,undoStack); check(count+1);
        remove(); check(count);
        restore(undoStack,redoStack); check(count+1);
        document=initial;
        undoStack.clear(); redoStack.clear(); changed();
        if (count+4<=Scene::maxObjects) {
            createRoadworks(); check(count+4);
            if (!syncPreview()) throw std::runtime_error("Falha ao aplicar o kit de obras");
            restore(undoStack,redoStack); check(count);
            redoStack.clear();
        }
        if (count && count+6<=Scene::maxObjects) {
            document.selected=0;
            copyObject();
            paste(); check(count+1);
            if (!duplicateArray()) throw std::runtime_error("Falha na duplicacao em sequencia");
            check(count+6);
            if (std::abs(scene().objects.back().position.x-selected()->position.x-5.f*arraySpacing)>.01f)
                throw std::runtime_error("Espacamento incorreto na duplicacao");
            restore(undoStack,redoStack); check(count+1);
            restore(undoStack,redoStack); check(count);
            if (count*2<=Scene::maxObjects && fs::is_regular_file(sample)) {
                const auto imported=loadScene(sample).objects.size();
                if (count+imported<=Scene::maxObjects) {
                    mergeScene(sample); check(count+imported);
                    if (!syncPreview()) throw std::runtime_error("Falha ao sincronizar objetos importados");
                    restore(undoStack,redoStack); check(count);
                }
            }
            clipboard.reset();
        }
    }
    bool canClose() { return confirmChanges(); }
    void frame(float dt) {
        pollMedia();
        commands();
        if (playing) {
            game.wetness=scene().rain;
            clock.addFrame(dt);
            while (clock.nextTick()) game.tick({});
        }
        if (orbit&&!hub) {
            const mat4 rotation=glm::rotate(mat4(1),dt*.42f,vec3(0,1,0));
            camera.eye=orbitPivot+vec3(rotation*vec4(camera.eye-orbitPivot,0));
            camera.aim(orbitPivot);
        }
        const auto size=ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos({0,0}); ImGui::SetNextWindowSize(size);
        const auto flags=ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|
                         ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_MenuBar|ImGuiWindowFlags_NoScrollWithMouse;
        ImGui::Begin("LukasX Studio",nullptr,flags);
        menu();
        if (hub) {
            startScreen(size);
            projectDialog();
            ImGui::End();
            return;
        }
        workspaceHeader(size.x);
        const float height=std::max(120.f,ImGui::GetContentRegionAvail().y-38.f);
        const float left=glm::clamp(size.x*.16f,176.f,245.f),right=glm::clamp(size.x*.20f,225.f,310.f);
        if (focusViewport) viewport({ImGui::GetContentRegionAvail().x,height},dt);
        else {
            hierarchy({left,height}); ImGui::SameLine();
            viewport({std::max(120.f,ImGui::GetContentRegionAvail().x-right-ImGui::GetStyle().ItemSpacing.x),height},dt); ImGui::SameLine();
            inspector({right,height});
        }
        ImGui::TextDisabled("%zu objetos  |  %d instancias  |  %.0f FPS",scene().objects.size(),stats.instances,ImGui::GetIO().Framerate);
        ImGui::PushStyleColor(ImGuiCol_Text,errorStatus?ImVec4(1,.46f,.43f,1):ImVec4(.69f,.76f,.82f,1));
        ImGui::TextWrapped("%s",status.c_str());
        ImGui::PopStyleColor();
        projectDialog();
        arrayDialog();
        ImGui::End();
    }
};

void capture(const fs::path& path,int w,int h) {
    std::vector<unsigned char> pixels(std::size_t(w)*std::size_t(h)*3);
    glPixelStorei(GL_PACK_ALIGNMENT,1);
    glReadBuffer(GL_BACK);
    glReadPixels(0,0,w,h,GL_RGB,GL_UNSIGNED_BYTE,pixels.data());
    std::ofstream output(path,std::ios::binary);
    output<<"P6\n"<<w<<' '<<h<<"\n255\n";
    for (int row=h-1;row>=0;--row)
        output.write(reinterpret_cast<const char*>(pixels.data()+std::size_t(row)*std::size_t(w)*3),std::streamsize(w)*3);
    if (!output) throw std::runtime_error("Nao foi possivel gravar a captura do editor");
}

int run(int argc,wchar_t** argv) {
    const auto mode=argc>1?std::wstring_view(argv[1]):std::wstring_view{};
    const bool compact=mode==L"--smoke-small";
    const bool smoke=argc>=3&&(mode==L"--smoke"||compact);
    const bool mediaSmoke=argc==4&&(mode==L"--media-smoke"||mode==L"--media-smoke-ui");
    if (argc==2&&std::wstring_view(argv[1])==L"--version") { std::cout<<"LukasX Studio " LUKASX_VERSION "\n"; return 0; }
    if ((!smoke&&!mediaSmoke&&argc>2)||(smoke&&argc>4)) throw std::runtime_error("Uso: LukasXStudio [arquivo.lxproj ou .lxscene]");
    const fs::path exe=fs::absolute(argv[0]);
    const auto assets=findAssets(exe);
    Window window(smoke||mediaSmoke,compact);
    Gui gui(window.handle);
    Editor editor(window.handle,exe,assets,smoke||mediaSmoke);
    glfwSetWindowUserPointer(window.handle,&editor);
    glfwSetDropCallback(window.handle,[](GLFWwindow* handle,int count,const char** paths) {
        if (count>0) static_cast<Editor*>(glfwGetWindowUserPointer(handle))->load(fs::u8path(paths[0]));
    });
    if (argc>1 && (!smoke || argc==4)) {
        if (!editor.load(argv[smoke||mediaSmoke?3:1]) && (smoke||mediaSmoke))
            throw std::runtime_error("Nao foi possivel abrir cena de teste");
        if (smoke||mediaSmoke) editor.selectFirst();
    }
    if (smoke) editor.exerciseHistory();
    if (mediaSmoke) editor.mediaSmoke(argv[2],mode==L"--media-smoke-ui");
    const auto smokeStart=std::chrono::steady_clock::now();
    int frames=0;
    while (true) {
        glfwPollEvents();
        if (glfwWindowShouldClose(window.handle)) {
            if (editor.canClose()) break;
            glfwSetWindowShouldClose(window.handle,GLFW_FALSE);
        }
        int w=0,h=0;
        glfwGetFramebufferSize(window.handle,&w,&h);
        if (w<=0||h<=0) { glfwWaitEventsTimeout(.05); continue; }
        ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplGlfw_NewFrame(); ImGui::NewFrame();
        editor.frame(std::min(ImGui::GetIO().DeltaTime,.16f));
        ImGui::Render();
        glBindFramebuffer(GL_FRAMEBUFFER,0); glViewport(0,0,w,h);
        glClearColor(.065f,.076f,.095f,1); glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        editor.captureWindow(w,h);
        if (mediaSmoke) {
            const auto elapsed=std::chrono::steady_clock::now()-smokeStart;
            if (elapsed>std::chrono::seconds(2)) editor.stopMediaSmoke();
            if (editor.mediaDone()) {
                if (!editor.mediaOk()) throw std::runtime_error(editor.mediaStatus());
                return 0;
            }
            if (elapsed>std::chrono::seconds(15)) throw std::runtime_error("Tempo limite para a captura de teste");
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
        }
        if (smoke&&++frames==30) {
            capture(argv[2],w,h);
            const GLenum error=glGetError();
            if (error!=GL_NO_ERROR) throw std::runtime_error("OpenGL error " + std::to_string(error));
            std::cout<<"Editor renderizou 30 quadros e verificou o historico em "<<w<<" x "<<h<<'\n';
            break;
        }
        glfwSwapBuffers(window.handle);
    }
    return 0;
}
}

int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR,int) {
    ComApartment com;
    int argc=0;
    auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if (!argv) return 1;
    int code=1;
    try { code=run(argc,argv); }
    catch (const std::exception& error) {
        const bool automation=argc>1&&std::wstring_view(argv[1]).substr(0,2)==L"--";
        if (automation) {
            const auto path=argc>2?fs::path(argv[2]):fs::temp_directory_path()/"LukasXStudio-error.txt";
            auto log=fs::is_directory(path)?path/"LukasXStudio-error.txt":path;
            if (!fs::is_directory(path)&&argc>2) log+=L".error.txt";
            std::ofstream(log)<<error.what()<<'\n';
        } else MessageBoxW(nullptr,fs::u8path(error.what()).wstring().c_str(),L"LukasX Studio",MB_ICONERROR);
    }
    LocalFree(argv);
    return code;
}
