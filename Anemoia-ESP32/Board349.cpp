#include "Board349.h"

#include <Wire.h>
#include <driver/i2s_std.h>
#include <cmath>
#include <driver/spi_master.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <esp_lcd_io_spi.h>
#include "bus.h"
#include "Performance.h"
#include <atomic>
#include <algorithm>

namespace {
constexpr int Chunk = 64;
constexpr int GameWidth = NesPerf::GameWidth;
constexpr int GameLeft = NesPerf::GameLeft;
std::atomic<int> gameVolume{70};
constexpr uint8_t Expander = 0x20;
constexpr uint8_t Codec = 0x18;
constexpr int BootButtonPin = 0;
constexpr int PowerButtonPin = 16;

static_assert(NesPerf::sourcePixel(0) == 0 && NesPerf::sourcePixel(GameWidth - 1) < 256);
static_assert(Board349::Width % Chunk == 0);

bool writeRegister(uint8_t address, uint8_t reg, uint8_t value) {
    Wire.beginTransmission(address);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

bool readRegister(uint8_t address, uint8_t reg, uint8_t& value) {
    Wire.beginTransmission(address);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom(address, uint8_t{1}) != 1) return false;
    value = Wire.read();
    return true;
}

bool expanderOutput(uint8_t bit, bool high) {
    uint8_t output, direction;
    if (!readRegister(Expander, 1, output) || !readRegister(Expander, 3, direction)) return false;
    const uint8_t mask = 1 << bit;
    return writeRegister(Expander, 1, high ? output | mask : output & ~mask)
        && writeRegister(Expander, 3, direction & ~mask);
}

bool onTransfer(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t*, void* context) {
    BaseType_t woke = pdFALSE;
    xSemaphoreGiveFromISR(static_cast<SemaphoreHandle_t>(context), &woke);
    return woke == pdTRUE;
}

int paramCommand(uint8_t cmd) { return (0x02 << 24) | (cmd << 8); }
int pixelCommand(uint8_t cmd) { return (0x32 << 24) | (cmd << 8); }

bool wakePanel(esp_lcd_panel_io_handle_t panel) {
    const uint8_t pixelFormat = 0x55;
    const uint8_t zero = 0;
    if (esp_lcd_panel_io_tx_param(panel, paramCommand(0x11), nullptr, 0) != ESP_OK) return false;
    delay(120);
    return esp_lcd_panel_io_tx_param(panel, paramCommand(0x36), &zero, 1) == ESP_OK
        && esp_lcd_panel_io_tx_param(panel, paramCommand(0x3a), &pixelFormat, 1) == ESP_OK
        && esp_lcd_panel_io_tx_param(panel, paramCommand(0x29), nullptr, 0) == ESP_OK
        && esp_lcd_panel_io_tx_param(panel, paramCommand(0x35), &zero, 1) == ESP_OK;
}

uint8_t touchButton(int x, int y) {
    if (x < 155) {
        if (y < 49) return Bus::Up;
        if (y >= 123) return Bus::Down;
        if (x < 66) return Bus::Left;
        if (x >= 90) return Bus::Right;
    }
    if (x >= 485 && y >= 50) return x < 555 ? Bus::B : Bus::A;
    return 0;
}
}

bool Board349::begin() {
    if (!surface.begin() || !Wire.begin(47, 48, 300000) || !Wire1.begin(17, 18, 300000)) return false;
    Wire1.setTimeOut(10);
    if (!expanderOutput(6, true) || !expanderOutput(7, false)) return false;

    dmaDone = xSemaphoreCreateBinary();
    for (auto& buffer : dmaBuffers) buffer = static_cast<uint16_t*>(heap_caps_malloc(Height * Chunk * sizeof(uint16_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    if (!dmaDone || !dmaBuffers[0] || !dmaBuffers[1]) return false;

    pinMode(21, INPUT_PULLUP);
    pinMode(BootButtonPin, INPUT_PULLUP);
    pinMode(PowerButtonPin, INPUT_PULLUP);
    spi_bus_config_t bus{};
    bus.data0_io_num = 11;
    bus.data1_io_num = 12;
    bus.sclk_io_num = 10;
    bus.data2_io_num = 13;
    bus.data3_io_num = 14;
    bus.max_transfer_sz = Height * Chunk * sizeof(uint16_t);
    if (spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;

    esp_lcd_panel_io_spi_config_t config{};
    config.cs_gpio_num = 9;
    config.dc_gpio_num = -1;
    config.spi_mode = 3;
    config.pclk_hz = 40000000;
    config.trans_queue_depth = 1;
    config.on_color_trans_done = onTransfer;
    config.user_ctx = dmaDone;
    config.lcd_cmd_bits = 32;
    config.lcd_param_bits = 8;
    config.flags.quad_mode = true;
    if (esp_lcd_new_panel_io_spi(SPI3_HOST, &config, &panel) != ESP_OK || !wakePanel(panel)) return false;

    // GPIO21 carries the panel's tearing-effect signal on V2 and reset on V1.
    unsigned edges = 0;
    int previous = digitalRead(21);
    const uint32_t start = millis();
    while (millis() - start < 150) {
        int level = digitalRead(21);
        edges += level != previous;
        previous = level;
    }
    const bool v2 = edges >= 6 && edges <= 80;
    if (v2) {
        if (!expanderOutput(1, true)) return false;
    } else {
        digitalWrite(21, HIGH);
        pinMode(21, OUTPUT);
        delay(30);
        digitalWrite(21, LOW);
        delay(250);
        digitalWrite(21, HIGH);
        delay(30);
        pinMode(21, INPUT_PULLUP);
        if (!wakePanel(panel)) return false;
    }
    const int backlight = v2 ? 42 : 8;
    pinMode(backlight, OUTPUT);
    digitalWrite(backlight, LOW);
    Serial.printf("Waveshare 3.49 panel ready (V%d, TE edges %u)\n", v2 ? 2 : 1, edges);
    return true;
}

void Board349::clear() { surface.fillScreen(0); }

void Board349::present() { presentRegion(0, Width); }

void Board349::waitDisplay() {
    if (!dmaPending) return;
    if (xSemaphoreTake(dmaDone, pdMS_TO_TICKS(100)) != pdTRUE) {
        Serial.println("LCD DMA timeout");
        ESP.restart();
    }
    dmaPending = false;
}

void Board349::presentRegion(int left, int width) {
    sendRegion(left, width, surface.getBuffer() + left, Width);
}

void Board349::sendRegion(int left, int width, const uint16_t* pixels, int stride) {
    if (displayLock) xSemaphoreTake(displayLock, portMAX_DELAY);
    waitDisplay();
    const uint8_t columns[] = {0, 0, 0, Height - 1};
    const auto pages = NesPerf::pageAddress(left, width);
    if (esp_lcd_panel_io_tx_param(panel, paramCommand(0x2a), columns, sizeof(columns)) != ESP_OK ||
        esp_lcd_panel_io_tx_param(panel, paramCommand(0x2b), pages.data(), pages.size()) != ESP_OK) {
        Serial.println("LCD address setup failed");
        ESP.restart();
        return;
    }
    for (int x = left; x < left + width; x += Chunk) {
        const int span = std::min(Chunk, left + width - x);
        auto* dmaBuffer = dmaBuffers[dmaIndex];
        for (int y = 0; y < Height; ++y) {
            const auto* row = pixels + y * stride + x - left;
            for (int i = 0; i < span; ++i)
                dmaBuffer[i * Height + Height - 1 - y] = __builtin_bswap16(row[i]);
        }
        // Pack the next buffer while the preceding DMA transfer is active.
        waitDisplay();
        if (esp_lcd_panel_io_tx_color(panel, pixelCommand(x == left ? 0x2c : 0x3c), dmaBuffer,
                                     Height * span * sizeof(uint16_t)) != ESP_OK) {
            Serial.println("LCD transfer failed");
            ESP.restart();
            return;
        }
        dmaPending = true;
        dmaIndex ^= 1;
    }
    waitDisplay();
    if (displayLock) xSemaphoreGive(displayLock);
}

bool Board349::startDisplayOutput() {
    for (auto& buffer : gameBuffers) buffer = static_cast<uint16_t*>(ps_malloc(GameWidth * Height * sizeof(uint16_t)));
    readyFrames = xQueueCreate(2, sizeof(unsigned));
    freeFrames = xQueueCreate(2, sizeof(unsigned));
    displayLock = xSemaphoreCreateMutex();
    if (!gameBuffers[0] || !gameBuffers[1] || !readyFrames || !freeFrames || !displayLock) {
        stopDisplaySetup();
        return false;
    }
    for (unsigned slot = 0; slot < 2; ++slot) xQueueSend(freeFrames, &slot, 0);
    if (xTaskCreatePinnedToCore(displayTask, "NES LCD", 4096, this, 2, nullptr, 0) != pdPASS) {
        stopDisplaySetup();
        return false;
    }
    asyncDisplay = true;
    return true;
}

void Board349::stopDisplaySetup() {
    if (readyFrames) vQueueDelete(readyFrames);
    if (freeFrames) vQueueDelete(freeFrames);
    if (displayLock) vSemaphoreDelete(displayLock);
    readyFrames = freeFrames = nullptr;
    displayLock = nullptr;
    for (auto& buffer : gameBuffers) { free(buffer); buffer = nullptr; }
}

void Board349::displayTask(void* context) {
    auto& board = *static_cast<Board349*>(context);
    unsigned slot = 0;
    while (true) {
        if (xQueueReceive(board.readyFrames, &slot, portMAX_DELAY) != pdTRUE) continue;
        board.sendRegion(GameLeft, GameWidth, board.gameBuffers[slot], GameWidth);
        ++board.completedFrames;
        // Return ownership only after the final DMA completion.
        xQueueSend(board.freeFrames, &slot, portMAX_DELAY);
    }
}

void Board349::drawScanlines(int first, int count, const uint16_t* pixels) {
    // Each frame slot is exclusively owned by the producer or display worker.
    if (asyncDisplay && first == 0) {
        const int64_t start = esp_timer_get_time();
        if (xQueueReceive(freeFrames, &gameSlot, pdMS_TO_TICKS(100)) != pdTRUE) {
            Serial.println("LCD frame queue stalled");
            ESP.restart();
            return;
        }
        backpressureUs.fetch_add(unsigned(esp_timer_get_time() - start), std::memory_order_relaxed);
    }
    const int stride = asyncDisplay ? GameWidth : Width;
    auto* frame = asyncDisplay ? gameBuffers[gameSlot] : surface.getBuffer() + GameLeft;
    static constexpr auto xMap = NesPerf::makeXMap();
    for (int y = (first * Height + 239) / 240; y < ((first + count) * Height + 239) / 240; ++y) {
        const auto* line = pixels + (y * 240 / Height - first) * 256;
        auto* target = frame + y * stride;
        for (int x = 0; x < GameWidth; ++x) target[x] = line[xMap[x]];
    }
    if (first + count == 240) {
        if (asyncDisplay) {
            if (xQueueSend(readyFrames, &gameSlot, 0) != pdTRUE) {
                Serial.println("LCD frame queue overflow");
                ESP.restart();
            }
        } else {
            presentRegion(GameLeft, GameWidth);
            ++completedFrames;
        }
    }
}

int Board349::volumePercent() { return gameVolume.load(std::memory_order_relaxed); }

void Board349::drawVolumeControls() {
    surface.fillRect(485, 23, 155, 25, 0);
    surface.drawRoundRect(486, 24, 70, 23, 4, 0x7bef);
    surface.drawRoundRect(568, 24, 70, 23, 4, 0x7bef);
    surface.setTextSize(1);
    surface.setTextColor(0xffff);
    surface.setCursor(492, 32);
    surface.printf("- %d%%", volumePercent());
    surface.setCursor(580, 32);
    surface.print("VOL +");
}

void Board349::enableVolumeControls() {
    volumeControls = true;
    drawVolumeControls();
}

uint8_t Board349::readButtons() {
    constexpr uint8_t command[] = {0xb5, 0xab, 0xa5, 0x5a, 0, 0, 0, 14, 0, 0, 0};
    uint8_t buttons = 0;
    if (digitalRead(BootButtonPin) == LOW) buttons |= Bus::Start;
    if (digitalRead(PowerButtonPin) == LOW) buttons |= Bus::Select;
    int volumeTouch = 0;
    Wire1.beginTransmission(0x3b);
    Wire1.write(command, sizeof(command));
    if (Wire1.endTransmission(false) != 0 || Wire1.requestFrom(uint8_t{0x3b}, uint8_t{14}) != 14) return buttons;
    uint8_t data[14];
    Wire1.readBytes(data, sizeof(data));
    if (data[1] > 2) return buttons;
    for (unsigned point = 0; point < data[1]; ++point) {
        const uint8_t* record = data + 2 + point * 6;
        const int x = Width - 1 - (((record[0] & 15) << 8) | record[1]);
        const int y = Height - 1 - (((record[2] & 15) << 8) | record[3]);
        if ((record[0] >> 6) != 1 && x >= 0 && y >= 0) {
            const int change = volumeControls ? NesPerf::volumeTouch(x, y) : 0;
            if (change) volumeTouch = change;
            else buttons |= touchButton(x, y);
        }
    }
    if (volumeTouch && !previousVolumeTouch) {
        const int next = NesPerf::clampVolume(volumePercent() + volumeTouch * 10);
        if (next != volumePercent()) {
            gameVolume.store(next, std::memory_order_relaxed);
            drawVolumeControls();
            presentRegion(485, 155);
        }
    }
    previousVolumeTouch = volumeTouch;
    return buttons;
}

namespace {
i2s_chan_handle_t audioTx = nullptr;
QueueHandle_t audioQueue = nullptr;
std::atomic<unsigned> droppedAudio{0}, starvedAudio{0};
struct AudioBlock { uint16_t samples[AUDIO_BUFFER_SIZE * 2]; };
void audioOutput(void*) {
    AudioBlock block{};
    while (true) {
        if (xQueueReceive(audioQueue, &block, pdMS_TO_TICKS(20)) != pdTRUE) {
            ++starvedAudio;
            continue;
        }
        if (!Board349::writeAudio(block.samples, sizeof(block.samples))) ++droppedAudio;
    }
}
}

bool Board349::beginAudio() {
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    channel.dma_desc_num = 4;
    channel.dma_frame_num = AUDIO_BUFFER_SIZE;
    channel.auto_clear = true;
    if (i2s_new_channel(&channel, &audioTx, nullptr) != ESP_OK) return false;

    i2s_std_config_t config{};
    config.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE);
    config.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
    config.slot_cfg.slot_bit_width = I2S_SLOT_BIT_WIDTH_32BIT;
    config.gpio_cfg = {GPIO_NUM_7, GPIO_NUM_15, GPIO_NUM_46, GPIO_NUM_45, I2S_GPIO_UNUSED, {}};
    if (i2s_channel_init_std_mode(audioTx, &config) != ESP_OK ||
        i2s_channel_enable(audioTx) != ESP_OK) {
        i2s_del_channel(audioTx);
        audioTx = nullptr;
        return false;
    }

    if (!writeRegister(Codec, 0x00, 0x1f)) return false;
    delay(20);
    // ES8311 slave, standard 16-bit I2S, 256fs MCLK, DAC output at moderate volume.
    constexpr uint8_t registers[][2] = {
        {0x00, 0x00}, {0x00, 0x80}, {0x01, 0x3f}, {0x02, 0x00},
        {0x03, 0x10}, {0x04, 0x10}, {0x05, 0x00}, {0x06, 0x03},
        {0x07, 0x00}, {0x08, 0xff}, {0x09, 0x0c}, {0x0a, 0x0c},
        {0x0d, 0x01}, {0x0e, 0x02}, {0x12, 0x00}, {0x13, 0x10},
        {0x1c, 0x6a}, {0x37, 0x08}, {0x32, 0xcc},
    };
    for (const auto& reg : registers) {
        if (!writeRegister(Codec, reg[0], reg[1])) return false;
    }
    if (!expanderOutput(7, true)) return false;
    delay(30);

    // A short power-on tone checks the speaker path before a game starts.
    uint16_t stereo[128 * 2];
    constexpr int ToneFrames = SAMPLE_RATE / 8;
    for (int start = 0; start < ToneFrames; start += 128) {
        const int frames = min(128, ToneFrames - start);
        for (int i = 0; i < frames; ++i) {
            const int frame = start + i;
            const int envelope = min(240, min(frame, ToneFrames - frame));
            const auto sample = static_cast<int16_t>(
                2400.0f * envelope / 240 * sinf(6.2831853f * 660 * frame / SAMPLE_RATE));
            stereo[2 * i] = stereo[2 * i + 1] = sample;
        }
        if (!writeAudio(stereo, frames * 2 * sizeof(uint16_t))) return false;
    }
    Serial.println("I2S sent startup tone");
    return true;
}

bool Board349::writeAudio(const uint16_t* stereo, size_t bytes) {
    size_t written = 0;
    return audioTx && i2s_channel_write(audioTx, stereo, bytes, &written, 100) == ESP_OK
        && written == bytes;
}


bool Board349::startAudioOutput() {
    if (!audioTx) return false;
    audioQueue = xQueueCreate(4, sizeof(AudioBlock));
    if (!audioQueue) return false;
    if (xTaskCreatePinnedToCore(audioOutput, "NES PCM", 4096, nullptr, 3, nullptr, 0) != pdPASS) {
        vQueueDelete(audioQueue);
        audioQueue = nullptr;
        return false;
    }
    return true;
}
void Board349::enqueueAudio(const uint16_t* stereo) {
    if (audioQueue && xQueueSend(audioQueue, stereo, 0) != pdTRUE) ++droppedAudio;
}
unsigned Board349::audioDrops() { return droppedAudio.load(std::memory_order_relaxed); }
unsigned Board349::audioStarves() { return starvedAudio.load(std::memory_order_relaxed); }
