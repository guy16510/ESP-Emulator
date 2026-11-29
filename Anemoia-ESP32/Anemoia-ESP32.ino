#include <Arduino.h>
#include <LittleFS.h>
#include <algorithm>
#include <memory>
#include <strings.h>
#include <vector>

#include "Board349.h"
#include "bus.h"
#include "Performance.h"

namespace {
Board349 board;
std::vector<String> roms;
std::unique_ptr<Cartridge> cartridge;
bool audioReady;
constexpr uint16_t White = 0xffff;
constexpr uint16_t Accent = 0x07e0;
constexpr int Rows = 5;

void textAt(int x, int y, const char* text, int size = 2, uint16_t color = White) {
    auto& canvas = board.canvas();
    canvas.setTextSize(size);
    canvas.setTextColor(color);
    canvas.setCursor(x, y);
    canvas.print(text);
}

void showMessage(const char* message, const char* detail) {
    board.clear();
    textAt(20, 19, "Anemoia NES", 3, Accent);
    textAt(20, 70, message);
    textAt(20, 104, detail);
    board.present();
}

void showControls() {
    board.clear();
    const auto button = [&](int x, int y, int width, int height, const char* label) {
        auto& canvas = board.canvas();
        canvas.drawRoundRect(x, y, width, height, 7, 0x7bef);
        const int labelWidth = strlen(label) * 6;
        textAt(x + (width - labelWidth) / 2, y + (height - 8) / 2, label, 1);
    };
    button(59, 7, 52, 28, "UP");
    button(8, 63, 52, 42, "LEFT");
    button(98, 63, 52, 42, "RIGHT");
    button(59, 137, 52, 28, "DOWN");
    textAt(485, 9, "PWR / SELECT", 1, Accent);
    textAt(565, 9, "BOOT / START", 1, Accent);
    button(496, 62, 48, 48, "B");
    button(573, 62, 48, 48, "A");
    board.enableVolumeControls();
    board.present();
}

void readRomList() {
    roms.clear();
    auto root = LittleFS.open("/");
    for (auto file = root.openNextFile(); file; file = root.openNextFile()) {
        if (file.isDirectory()) continue;
        const char* name = file.name();
        const size_t length = strlen(name);
        if (length > 4 && strcasecmp(name + length - 4, ".nes") == 0) roms.emplace_back(name);
    }
    std::sort(roms.begin(), roms.end(), [](const String& a, const String& b) {
        return strcasecmp(a.c_str(), b.c_str()) < 0;
    });
}

void showMenu(size_t selected) {
    board.clear();
    textAt(18, 10, "Anemoia NES", 3, Accent);
    textAt(18, 148, "Touch UP / DOWN on the left and A on the right.", 1);
    textAt(443, 148, "PWR: SELECT   BOOT: START", 1, Accent);
    textAt(465, 10, "A / PLAY", 2, Accent);
    const size_t first = selected / Rows * Rows;
    for (size_t i = first; i < std::min(first + Rows, roms.size()); ++i) {
        const auto name = roms[i].substring(0, 34);
        textAt(18, 39 + (i - first) * 20, i == selected ? ">" : " ", 2, Accent);
        textAt(42, 39 + (i - first) * 20, name.c_str());
    }
    board.present();
}

bool loadRom(size_t index) {
    const String path = "/" + roms[index];
    auto candidate = std::make_unique<Cartridge>(LittleFS.open(path, FILE_READ));
    if (!candidate->valid()) return false;
    Serial.printf("Loading NES ROM from internal flash: %s\n", path.c_str());
    cartridge = std::move(candidate);
    return true;
}

void chooseRom() {
    if (!LittleFS.begin(false, "/roms", 5, "roms")) {
        Serial.println("Internal ROM storage could not be mounted");
        showMessage("Internal ROM storage unavailable", "Connect USB to flash the ROM storage image.");
        return;
    }
    readRomList();
    Serial.printf("Internal ROM storage ready (%u .nes files)\n", static_cast<unsigned>(roms.size()));
    if (roms.empty()) {
        showMessage("No games in internal flash", "Connect USB to load a .nes game.");
        return;
    }
    if (roms.size() == 1 && loadRom(0)) return;

    size_t selected = 0;
    uint8_t previous = 0;
    showMenu(selected);
    while (!cartridge) {
        const uint8_t buttons = board.readButtons();
        const uint8_t pressed = buttons & ~previous;
        previous = buttons;
        if (pressed & Bus::Up) {
            selected = (selected + roms.size() - 1) % roms.size();
            showMenu(selected);
        } else if (pressed & Bus::Down) {
            selected = (selected + 1) % roms.size();
            showMenu(selected);
        } else if (pressed & Bus::A && !loadRom(selected)) {
            showMessage("Unsupported or damaged ROM", roms[selected].c_str());
            delay(1500);
            showMenu(selected);
        }
        delay(15);
    }
}

}

void setup() {
    Serial.begin(115200);
    delay(300);
    Serial.println("Anemoia NES for Waveshare 3.49B");
    if (!board.begin()) {
        Serial.println("Board initialization failed");
        while (true) delay(1000);
    }

    audioReady = board.beginAudio();
    Serial.println(audioReady ? "ES8311 audio ready" : "ES8311 audio initialization failed");
    chooseRom();
}

void loop() {
    if (!cartridge) {
        delay(1000);
        return;
    }
    static Bus nes;
    nes.insertCartridge(cartridge.get());
    nes.connectScreen(&board);
    nes.reset();
    showControls();

    Serial.println(board.startDisplayOutput() ? "LCD async output ready" : "LCD synchronous fallback");
    if (audioReady) Serial.println(board.startAudioOutput() ? "PCM output task ready" : "PCM output task unavailable");

    int64_t nextFrame = esp_timer_get_time();
    unsigned frames = 0, late = 0, lastDisplayed = board.displayedFrames();
    unsigned lastBackpressure = board.displayBackpressureUs();
    int64_t started = nextFrame, inputUs = 0, emulationUs = 0, worstUs = 0;
    while (true) {
        const int64_t frameStart = esp_timer_get_time();
        nes.controller = board.readButtons();
        const int64_t inputEnd = esp_timer_get_time();
        nes.clock();
        const int64_t frameEnd = esp_timer_get_time();
        inputUs += inputEnd - frameStart;
        emulationUs += frameEnd - inputEnd;
        worstUs = std::max(worstUs, frameEnd - frameStart);
        late += (frameEnd - frameStart > NesPerf::FrameUs);
        if (++frames == 120) {
            const unsigned displayed = board.displayedFrames(), backpressure = board.displayBackpressureUs();
            const double seconds = (frameEnd - started) / 1000000.0;
            Serial.printf("NES perf: %.2f FPS emu=%.2f FPS input=%lld us core+queue=%lld us worst=%lld us over-budget=%u/120 displayWait=%u us/frame volume=%d%% audioDrops=%u audioStarves=%u\n",
                (displayed - lastDisplayed) / seconds, frames / seconds, (long long)(inputUs / frames),
                (long long)(emulationUs / frames), (long long)worstUs, late,
                (backpressure - lastBackpressure) / frames, board.volumePercent(), board.audioDrops(), board.audioStarves());
            lastDisplayed = displayed;
            lastBackpressure = backpressure;
            started = frameEnd;
            frames = late = 0;
            inputUs = emulationUs = worstUs = 0;
        }

        nextFrame += NesPerf::FrameUs;
        int64_t remaining = nextFrame - esp_timer_get_time();
        if (remaining > 2000) delay((remaining - 1000) / 1000);
        remaining = nextFrame - esp_timer_get_time();
        if (remaining > 0) delayMicroseconds(static_cast<uint32_t>(remaining));
        else if (remaining < -NesPerf::FrameUs) {
            nextFrame = esp_timer_get_time();
            delay(1); // give the idle task time even under sustained overload
        }
    }
}
