#pragma once

#include <Adafruit_GFX.h>
#include <esp_lcd_panel_io.h>
#include <atomic>

class Board349 {
public:
    static constexpr int Width = 640;
    static constexpr int Height = 172;

    bool begin();
    bool beginAudio();
    void enableVolumeControls();
    static int volumePercent();
    static bool writeAudio(const uint16_t* stereo, size_t bytes);
    void clear();
    void present();
    bool startDisplayOutput();
    unsigned displayedFrames() const { return completedFrames.load(std::memory_order_relaxed); }
    unsigned displayBackpressureUs() const { return backpressureUs.load(std::memory_order_relaxed); }
    static bool startAudioOutput();
    static void enqueueAudio(const uint16_t* stereo);
    static unsigned audioDrops();
    static unsigned audioStarves();
    void drawScanlines(int first, int count, const uint16_t* pixels);
    uint8_t readButtons();
    GFXcanvas16& canvas() { return surface; }

private:
    void presentRegion(int left, int width);
    void sendRegion(int left, int width, const uint16_t* pixels, int stride);
    void waitDisplay();
    static void displayTask(void* context);
    void stopDisplaySetup();
    uint16_t* gameBuffers[2] = {};
    QueueHandle_t readyFrames = nullptr, freeFrames = nullptr;
    SemaphoreHandle_t displayLock = nullptr;
    unsigned gameSlot = 0;
    bool asyncDisplay = false;
    std::atomic<unsigned> completedFrames{0}, backpressureUs{0};
    void drawVolumeControls();
    bool volumeControls = false;
    int previousVolumeTouch = 0;
    class Canvas : public GFXcanvas16 {
    public:
        Canvas() : GFXcanvas16(Width, Height, false) {}
        bool begin() {
            buffer = static_cast<uint16_t*>(ps_calloc(Width * Height, sizeof(uint16_t)));
            buffer_owned = buffer != nullptr;
            return buffer_owned;
        }
    };
    Canvas surface;
    esp_lcd_panel_io_handle_t panel = nullptr;
    SemaphoreHandle_t dmaDone = nullptr;
    uint16_t* dmaBuffers[2] = {};
    unsigned dmaIndex = 0;
    bool dmaPending = false;
};
