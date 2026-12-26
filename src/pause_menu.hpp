#pragma once
#include <algorithm>

namespace ax {
enum class PausePage { Main, Locations, Settings };
enum class PauseAction { Resume, Photo, Video, Folder, Locations, Settings, Quit };
inline constexpr int pauseActionCount = 7;
inline constexpr int pauseRows(PausePage page) { return page==PausePage::Settings ? 10 : pauseActionCount; }

struct PauseMenuLayout {
    static constexpr float width = 620;
    static constexpr float inset = 24, firstRow = 136, rowStep = 70, rowHeight = 62;

    int rows;
    float height, scale, x, y;
    PauseMenuLayout(int w, int h, PausePage page)
        : rows(pauseRows(page)), height(716 + (rows-pauseActionCount)*rowStep),
          scale(std::min(float(w) / 1050.f, float(h) / 1080.f)),
          x((float(w) / scale - width) * .5f), y((float(h) / scale - height) * .5f) {}

    float rowY(int index) const { return y + firstRow + float(index) * rowStep; }
    int hit(double px, double py) const {
        px /= scale;
        py /= scale;
        if (px < x + inset || px >= x + width - inset) return -1;
        for (int i = 0; i < rows; ++i)
            if (py >= rowY(i) && py < rowY(i) + rowHeight) return i;
        return -1;
    }
};

struct PauseMenu {
    int selected = 0;
    PausePage page = PausePage::Main;
    bool recording = false, finishing = false;
    bool clean = true, vsync = true, sound = true, raining = false;
    bool fullscreen = false, alwaysDay = false;
    int sensitivity = 1;
    const char* notice = nullptr;
};
}
