#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace ax {

struct CaptureResult {
    std::filesystem::path file;
    std::string error;
};

std::filesystem::path captureFilename(const std::filesystem::path& directory, const char* extension);
std::filesystem::path defaultCaptureDirectory(const char* application);

class MediaCapture {
    struct Impl;
    std::unique_ptr<Impl> impl;
public:
    MediaCapture();
    ~MediaCapture();
    void photo(unsigned framebuffer, int width, int height, const std::filesystem::path& file);
    void startVideo(std::filesystem::path file);
    void stopVideo();
    void recordFrame(unsigned framebuffer, int width, int height);
    bool recording() const;
    bool finishing() const;
    std::optional<CaptureResult> takeResult();
};

}
