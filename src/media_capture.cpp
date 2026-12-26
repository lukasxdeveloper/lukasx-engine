#include "media_capture.hpp"

#include <glad/gl.h>
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <shlobj.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <deque>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <vector>

namespace ax {
namespace {
namespace fs = std::filesystem;
using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;
constexpr int fps = 30;
constexpr LONGLONG ticksPerSecond = 10000000;

void checked(HRESULT result, const char* operation) {
    if (SUCCEEDED(result)) return;
    std::ostringstream message;
    message << operation << " (0x" << std::hex << static_cast<unsigned long>(result) << ')';
    throw std::runtime_error(message.str());
}

struct ComScope {
    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ComScope() { if (result != RPC_E_CHANGED_MODE) checked(result, "Inicializar COM"); }
    ~ComScope() { if (SUCCEEDED(result)) CoUninitialize(); }
};
struct MfScope {
    MfScope() { checked(MFStartup(MF_VERSION), "Inicializar Media Foundation"); }
    ~MfScope() { MFShutdown(); }
};

struct Frame {
    std::vector<BYTE> bgra;
    int width = 0, height = 0;
    LONGLONG number = 0;
};

struct Dimensions { int width, height; };

Dimensions fit(int width, int height, int maxWidth, int maxHeight) {
    const double scale = std::min({1.0, double(maxWidth) / width, double(maxHeight) / height});
    return {std::max(2, int(width * scale) & ~1), std::max(2, int(height * scale) & ~1)};
}

struct Readback {
    GLuint framebuffer = 0, texture = 0;
    int width = 0, height = 0;
    ~Readback() {
        if (texture) glDeleteTextures(1, &texture);
        if (framebuffer) glDeleteFramebuffers(1, &framebuffer);
    }
    Frame read(GLuint source, int sourceWidth, int sourceHeight, Dimensions output) {
        GLint saved = 0;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &saved);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, source);
        glReadBuffer(source ? GL_COLOR_ATTACHMENT0 : GL_BACK);
        if (sourceWidth != output.width || sourceHeight != output.height) {
            if (!framebuffer) glCreateFramebuffers(1, &framebuffer);
            if (width != output.width || height != output.height) {
                width = output.width; height = output.height;
                glDeleteTextures(1, &texture);
                glCreateTextures(GL_TEXTURE_2D, 1, &texture);
                glTextureStorage2D(texture, 1, GL_RGBA8, width, height);
                glNamedFramebufferTexture(framebuffer, GL_COLOR_ATTACHMENT0, texture, 0);
            }
            const auto target = fit(sourceWidth, sourceHeight, width, height);
            const int x = (width - target.width) / 2, y = (height - target.height) / 2;
            const GLfloat black[] = {0,0,0,1};
            const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
            if (scissor) glDisable(GL_SCISSOR_TEST);
            glClearNamedFramebufferfv(framebuffer, GL_COLOR, 0, black);
            glBlitNamedFramebuffer(source, framebuffer, 0, 0, sourceWidth, sourceHeight,
                x, y, x + target.width, y + target.height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
            if (scissor) glEnable(GL_SCISSOR_TEST);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
        }
        Frame frame;
        frame.width = output.width; frame.height = output.height;
        frame.bgra.resize(std::size_t(frame.width) * frame.height * 4);
        glReadPixels(0, 0, frame.width, frame.height, GL_BGRA, GL_UNSIGNED_BYTE, frame.bgra.data());
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(saved));
        return frame;
    }
};

void encodePng(const fs::path& path, const Frame& frame) {
    ComScope com;
    ComPtr<IWICImagingFactory> factory;
    checked(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                            IID_PPV_ARGS(factory.GetAddressOf())), "Abrir encoder PNG");
    ComPtr<IWICStream> stream;
    checked(factory->CreateStream(&stream), "Criar arquivo PNG");
    checked(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE), "Abrir arquivo PNG");
    ComPtr<IWICBitmapEncoder> encoder;
    checked(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder), "Criar encoder PNG");
    checked(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "Inicializar PNG");
    ComPtr<IWICBitmapFrameEncode> image;
    checked(encoder->CreateNewFrame(&image, nullptr), "Criar imagem PNG");
    checked(image->Initialize(nullptr), "Inicializar imagem PNG");
    checked(image->SetSize(frame.width, frame.height), "Definir tamanho PNG");
    auto format = GUID_WICPixelFormat24bppBGR;
    checked(image->SetPixelFormat(&format), "Definir cor PNG");
    if (format != GUID_WICPixelFormat24bppBGR) throw std::runtime_error("Formato BGR indisponivel no encoder PNG");
    std::vector<BYTE> row(std::size_t(frame.width) * 3);
    for (int y = frame.height - 1; y >= 0; --y) {
        const auto* source = frame.bgra.data() + std::size_t(y) * frame.width * 4;
        for (int x = 0; x < frame.width; ++x) std::copy_n(source + x*4, 3, row.data() + x*3);
        checked(image->WritePixels(1, static_cast<UINT>(row.size()), static_cast<UINT>(row.size()), row.data()), "Gravar PNG");
    }
    checked(image->Commit(), "Concluir imagem PNG");
    checked(encoder->Commit(), "Concluir arquivo PNG");
}

ComPtr<IMFMediaType> videoType(const GUID& subtype, Dimensions size) {
    ComPtr<IMFMediaType> type;
    checked(MFCreateMediaType(&type), "Criar formato de video");
    checked(type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video), "Definir tipo de video");
    checked(type->SetGUID(MF_MT_SUBTYPE, subtype), "Definir codec");
    checked(type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive), "Definir video progressivo");
    checked(MFSetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, size.width, size.height), "Definir tamanho de video");
    checked(MFSetAttributeRatio(type.Get(), MF_MT_FRAME_RATE, fps, 1), "Definir taxa de quadros");
    checked(MFSetAttributeRatio(type.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1), "Definir proporcao");
    return type;
}

void convertNv12(const Frame& frame, BYTE* data) {
    const int w = frame.width, h = frame.height;
    auto* chroma = data + std::size_t(w) * h;
    for (int y = 0; y < h; y += 2) {
        for (int x = 0; x < w; x += 2) {
            int red = 0, green = 0, blue = 0;
            for (int row = 0; row < 2; ++row) {
                const auto* pixels = frame.bgra.data() + (std::size_t(h-1-y-row)*w+x)*4;
                auto* luma = data + std::size_t(y+row)*w + x;
                for (int col = 0; col < 2; ++col) {
                    const int b = pixels[col*4], g = pixels[col*4+1], r = pixels[col*4+2];
                    luma[col] = static_cast<BYTE>(16 + ((47*r + 157*g + 16*b + 128) >> 8));
                    red += r; green += g; blue += b;
                }
            }
            const auto index = std::size_t(y/2)*w+x;
            chroma[index] = static_cast<BYTE>(std::clamp(128 + ((-26*red-87*green+112*blue+512)>>10), 16, 240));
            chroma[index+1] = static_cast<BYTE>(std::clamp(128 + ((112*red-102*green-10*blue+512)>>10), 16, 240));
        }
    }
}

class Writer {
    ComPtr<IMFSinkWriter> writer;
    DWORD stream = 0;
public:
    Writer(const fs::path& path, Dimensions size) {
        checked(MFCreateSinkWriterFromURL(path.c_str(), nullptr, nullptr, &writer), "Criar arquivo MP4");
        const auto output = videoType(MFVideoFormat_H264, size);
        checked(output->SetUINT32(MF_MT_AVG_BITRATE, 6500000), "Definir qualidade do video");
        checked(writer->AddStream(output.Get(), &stream), "Abrir faixa H.264");
        const auto input = videoType(MFVideoFormat_NV12, size);
        checked(input->SetUINT32(MF_MT_DEFAULT_STRIDE, size.width), "Definir stride de video");
        checked(input->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709), "Definir cores do video");
        checked(writer->SetInputMediaType(stream, input.Get(), nullptr), "Configurar encoder de video");
        checked(writer->BeginWriting(), "Iniciar MP4");
    }
    void write(const Frame& frame) {
        const DWORD bytes = static_cast<DWORD>(frame.width * frame.height * 3 / 2);
        ComPtr<IMFMediaBuffer> buffer;
        checked(MFCreateMemoryBuffer(bytes, &buffer), "Criar buffer de video");
        BYTE* data = nullptr;
        checked(buffer->Lock(&data, nullptr, nullptr), "Abrir buffer de video");
        convertNv12(frame, data);
        checked(buffer->Unlock(), "Liberar buffer de video");
        checked(buffer->SetCurrentLength(bytes), "Definir tamanho do quadro");
        ComPtr<IMFSample> sample;
        checked(MFCreateSample(&sample), "Criar quadro de video");
        checked(sample->AddBuffer(buffer.Get()), "Adicionar quadro de video");
        const auto time = frame.number * ticksPerSecond / fps;
        checked(sample->SetSampleTime(time), "Definir tempo do quadro");
        checked(sample->SetSampleDuration(ticksPerSecond / fps), "Definir duracao do quadro");
        checked(writer->WriteSample(stream, sample.Get()), "Gravar quadro MP4");
    }
    void finish() { checked(writer->Finalize(), "Finalizar arquivo MP4"); }
};
}

struct MediaCapture::Impl {
    enum class State { Idle, Recording, Finishing };
    Readback readback;
    fs::path file;
    State state = State::Idle;
    Dimensions videoSize{};
    Clock::time_point start;
    LONGLONG lastNumber = -1;
    std::thread worker;
    std::mutex mutex;
    std::condition_variable ready;
    std::deque<Frame> frames;
    bool stop = false;
    std::optional<CaptureResult> completion;

    void encode(fs::path output, Dimensions size) {
        auto temp = output;
        temp.replace_extension(L".part.mp4");
        CaptureResult result{output, {}};
        try {
            ComScope com;
            MfScope media;
            {
                Writer writer(temp, size);
                for (;;) {
                    Frame frame;
                    {
                        std::unique_lock<std::mutex> lock(mutex);
                        ready.wait(lock, [&] { return stop || !frames.empty(); });
                        if (frames.empty()) break;
                        frame = std::move(frames.front()); frames.pop_front();
                    }
                    writer.write(frame);
                }
                writer.finish();
            }
            fs::rename(temp, output);
        } catch (const std::exception& error) {
            result.error = error.what();
            std::error_code ignored;
            fs::remove(temp, ignored);
        }
        std::lock_guard<std::mutex> lock(mutex);
        completion = std::move(result);
    }
};

std::filesystem::path captureFilename(const fs::path& directory, const char* extension) {
    fs::create_directories(directory);
    const auto now = std::chrono::system_clock::now();
    const auto time = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
    localtime_s(&local, &time);
    static std::atomic<unsigned> serial{0};
    std::ostringstream name;
    name << "LukasX-" << std::put_time(&local, "%Y-%m-%d_%H-%M-%S") << '-' <<
        (std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000) <<
        '-' << serial++ << extension;
    return directory / name.str();
}

std::filesystem::path defaultCaptureDirectory(const char* application) {
    PWSTR value = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Documents,KF_FLAG_DEFAULT,nullptr,&value)))
        return fs::current_path() / "Capturas";
    const fs::path documents(value);
    CoTaskMemFree(value);
    return documents / application / "Capturas";
}

MediaCapture::MediaCapture() : impl(std::make_unique<Impl>()) {}
MediaCapture::~MediaCapture() {
    stopVideo();
    if (impl->worker.joinable()) impl->worker.join();
}

void MediaCapture::photo(unsigned framebuffer, int width, int height, const fs::path& file) {
    if (width < 2 || height < 2) throw std::runtime_error("A vista ainda nao tem imagem para capturar");
    auto temp = file;
    temp += L".tmp";
    try {
        encodePng(temp, impl->readback.read(framebuffer, width, height, fit(width,height,3840,2160)));
        fs::rename(temp, file);
    } catch (...) {
        std::error_code ignored;
        fs::remove(temp, ignored);
        throw;
    }
}

bool MediaCapture::recording() const { return impl->state == Impl::State::Recording; }
bool MediaCapture::finishing() const { return impl->state == Impl::State::Finishing; }

void MediaCapture::startVideo(fs::path file) {
    if (impl->state != Impl::State::Idle) return;
    impl->file = std::move(file);
    impl->state = Impl::State::Recording;
    impl->videoSize = {};
    impl->lastNumber = -1;
    impl->stop = false;
}

void MediaCapture::stopVideo() {
    if (!recording()) return;
    std::lock_guard<std::mutex> lock(impl->mutex);
    if (!impl->worker.joinable()) { impl->state = Impl::State::Idle; return; }
    impl->state = Impl::State::Finishing;
    impl->stop = true;
    impl->ready.notify_one();
}

void MediaCapture::recordFrame(unsigned framebuffer, int width, int height) {
    if (!recording() || width < 2 || height < 2) return;
    const auto now = Clock::now();
    if (!impl->worker.joinable()) {
        impl->videoSize = fit(width,height,1280,720);
        impl->start = now;
        impl->worker = std::thread([state=impl.get(),file=impl->file,size=impl->videoSize] { state->encode(file,size); });
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(now - impl->start).count();
    const auto number = static_cast<LONGLONG>(elapsed * fps / 1000000);
    if (number <= impl->lastNumber) return;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        if (impl->completion || impl->frames.size() >= 4) return;
    }
    auto frame = impl->readback.read(framebuffer,width,height,impl->videoSize);
    frame.number = number;
    impl->lastNumber = number;
    std::lock_guard<std::mutex> lock(impl->mutex);
    impl->frames.push_back(std::move(frame));
    impl->ready.notify_one();
}

std::optional<CaptureResult> MediaCapture::takeResult() {
    std::optional<CaptureResult> result;
    {
        std::lock_guard<std::mutex> lock(impl->mutex);
        if (!impl->completion) return std::nullopt;
        result = std::move(impl->completion);
        impl->completion.reset();
        impl->frames.clear();
    }
    if (impl->worker.joinable()) impl->worker.join();
    impl->state = Impl::State::Idle;
    return result;
}
}
