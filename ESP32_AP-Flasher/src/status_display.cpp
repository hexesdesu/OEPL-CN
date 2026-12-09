#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <time.h>
#include <algorithm>

#include <TFT_eSPI.h>

#include "status_display.h"
#include "tag_db.h"
#include "serialap.h"
#include "system.h"
#include "storage.h"

#ifdef HAS_STATUS_DISPLAY

#ifndef STATUS_I2C_SDA
#define STATUS_I2C_SDA 27
#endif
#ifndef STATUS_I2C_SCL
#define STATUS_I2C_SCL 26
#endif
#ifndef STATUS_IO_EXT_ADDR
#define STATUS_IO_EXT_ADDR 0x24
#endif
#ifndef STATUS_LCD_RST_IO
#define STATUS_LCD_RST_IO 0
#endif
#ifndef STATUS_SD_CS
#define STATUS_SD_CS 9
#endif
#ifndef STATUS_BTN_PREV
#define STATUS_BTN_PREV 2
#endif
#ifndef STATUS_BTN_NEXT
#define STATUS_BTN_NEXT 3
#endif
#ifndef STATUS_BTN_ENTER
#define STATUS_BTN_ENTER 28
#endif

#define STATUS_STR_IMPL(x) #x
#define STATUS_STR(x) STATUS_STR_IMPL(x)

#define IO_EXT_MODE_REG 0x02
#define IO_EXT_OUT_REG 0x03
#define IO_EXT_PWM_REG 0x05

static TFT_eSPI statusTft = TFT_eSPI();

static uint16_t ioExtShadow = 0xFFFF;
static uint8_t backlightPercent = 100;
static uint8_t currentPage = 0;

static bool sdReady = false;
static uint8_t sdCardType = CARD_NONE;
static uint32_t sdTotalMb = 0;
static uint32_t sdFreeMb = 0;

constexpr uint8_t PAGE_COUNT = 3;

struct DebouncedButton {
    uint8_t pin;
    bool pressed;
    uint32_t changed;
    uint32_t pressAt;
    bool longFired;
};

static DebouncedButton btnPrev = {STATUS_BTN_PREV, false, 0, 0, false};
static DebouncedButton btnNext = {STATUS_BTN_NEXT, false, 0, 0, false};
static DebouncedButton btnEnter = {STATUS_BTN_ENTER, false, 0, 0, false};

// ---------------------------------------------------------------------------
// CH32V003 IO expander: LCD reset is IO0, backlight is its PWM register.
// ---------------------------------------------------------------------------

static bool ioExtWrite(uint8_t reg, const uint8_t* data, size_t len) {
    Wire.beginTransmission(STATUS_IO_EXT_ADDR);
    Wire.write(reg);
    if (len) Wire.write(data, len);
    return Wire.endTransmission() == 0;
}

static bool ioExtWriteU16(uint8_t reg, uint16_t value) {
    const uint8_t data[2] = {(uint8_t)(value & 0xFF), (uint8_t)(value >> 8)};
    return ioExtWrite(reg, data, sizeof(data));
}

static bool ioExtInit() {
    Wire.begin(STATUS_I2C_SDA, STATUS_I2C_SCL);
    Wire.setClock(100000);
    if (!ioExtWriteU16(IO_EXT_MODE_REG, 0xFFF7)) return false;
    ioExtShadow = 0xFFFF;
    return ioExtWriteU16(IO_EXT_OUT_REG, ioExtShadow);
}

static void ioExtOutput(uint8_t pin, bool high) {
    if (high) ioExtShadow |= (1U << pin);
    else ioExtShadow &= ~(1U << pin);
    ioExtWriteU16(IO_EXT_OUT_REG, ioExtShadow);
}

static void ioExtPwm(uint8_t percent) {
    if (percent > 97) percent = 97;
    const uint8_t pwm = (uint8_t)(percent * 255 / 100);
    ioExtWrite(IO_EXT_PWM_REG, &pwm, 1);
}

static void lcdResetViaExpander() {
    ioExtOutput(STATUS_LCD_RST_IO, false);
    delay(20);
    ioExtOutput(STATUS_LCD_RST_IO, true);
    delay(150);
}

// ---------------------------------------------------------------------------
// TF card: connectivity and capacity only. The 32 MB internal flash remains
// the home for image resources; the card is kept ready for future offline
// assets / exports rather than being used as a log sink.
// ---------------------------------------------------------------------------

static void sdInit() {
    SPI.begin(6, 5, 7);  // shared bus: LCD SCLK/MISO/MOSI, SD CS is separate
    sdReady = SD.begin(STATUS_SD_CS, SPI, 20000000);
    if (sdReady) {
        sdCardType = SD.cardType();
        const uint64_t total = SD.totalBytes();
        const uint64_t used = SD.usedBytes();
        sdTotalMb = (uint32_t)(total / (1024 * 1024));
        sdFreeMb = (uint32_t)((total > used ? total - used : 0) / (1024 * 1024));
    } else {
        sdCardType = CARD_NONE;
    }
    Serial.printf("status display: TF card %s (type=%u)\n", sdReady ? "OK" : "FAILED", (unsigned)sdCardType);
}

static const char* sdCardTypeName(uint8_t type) {
    switch (type) {
        case CARD_NONE: return "no card";
        case CARD_MMC: return "MMC";
        case CARD_SD: return "SD";
        case CARD_SDHC: return "SDHC";
        case CARD_UNKNOWN: return "unknown";
        default: return "?";
    }
}

// ---------------------------------------------------------------------------
// Buttons
// ---------------------------------------------------------------------------

static bool buttonEdge(DebouncedButton& button) {
    const bool now = digitalRead(button.pin) == LOW;  // INPUT_PULLUP, pressed = LOW
    bool edge = false;
    if (now != button.pressed) {
        if (now && millis() - button.changed > 40) edge = true;
        button.pressed = now;
        button.changed = millis();
    }
    return edge;
}

static void pollButtons(bool& forceDraw) {
    const bool enterWasPressed = btnEnter.pressed;

    if (buttonEdge(btnPrev)) {
        currentPage = (currentPage + PAGE_COUNT - 1) % PAGE_COUNT;
        forceDraw = true;
    }
    if (buttonEdge(btnNext)) {
        currentPage = (currentPage + 1) % PAGE_COUNT;
        forceDraw = true;
    }
    if (buttonEdge(btnEnter)) {
        btnEnter.pressAt = millis();
        btnEnter.longFired = false;
    }

    if (btnEnter.pressed && !btnEnter.longFired && millis() - btnEnter.pressAt >= 1000) {
        // Long press returns to the AP page.
        btnEnter.longFired = true;
        currentPage = 0;
        forceDraw = true;
    }
    if (enterWasPressed && !btnEnter.pressed && !btnEnter.longFired) {
        // Short press toggles the backlight.
        backlightPercent = (backlightPercent == 100) ? 40 : 100;
        ioExtPwm(backlightPercent);
        forceDraw = true;
    }
}

// ---------------------------------------------------------------------------
// Drawing helpers
// ---------------------------------------------------------------------------

static const char* apStateName(uint8_t state) {
    switch (state) {
        case AP_STATE_OFFLINE: return "OFFLINE";
        case AP_STATE_ONLINE: return "ONLINE";
        case AP_STATE_FLASHING: return "FLASHING";
        case AP_STATE_WAIT_RESET: return "WAIT_RESET";
        case AP_STATE_REQUIRED_POWER_CYCLE: return "POWER_CYCLE";
        case AP_STATE_FAILED: return "FAILED";
        case AP_STATE_COMING_ONLINE: return "COMING_ONLINE";
        case AP_STATE_NORADIO: return "NO_RADIO (BLE)";
        default: return "UNKNOWN";
    }
}

static const char* runStatusName(uint8_t status) {
    switch (status) {
        case RUNSTATUS_STOP: return "STOP";
        case RUNSTATUS_PAUSE: return "PAUSE";
        case RUNSTATUS_RUN: return "RUN";
        case RUNSTATUS_INIT: return "INIT";
        default: return "UNKNOWN";
    }
}

static String fmtDuration(uint32_t ms) {
    uint32_t seconds = ms / 1000;
    uint32_t days = seconds / 86400;
    seconds %= 86400;
    uint32_t hours = seconds / 3600;
    seconds %= 3600;
    uint32_t minutes = seconds / 60;
    char buffer[32];
    snprintf(buffer, sizeof(buffer), "%lud %02lu:%02lu:%02lu",
             (unsigned long)days, (unsigned long)hours,
             (unsigned long)minutes, (unsigned long)(seconds % 60));
    return String(buffer);
}

static String fmtClock(time_t stamp) {
    if (stamp == 0) return "--:--:--";
    struct tm* info = localtime(&stamp);
    if (info == nullptr) return "--:--:--";
    char buffer[16];
    strftime(buffer, sizeof(buffer), "%H:%M:%S", info);
    return String(buffer);
}

static String macToString(const uint8_t mac[8]) {
    char buffer[24];
    snprintf(buffer, sizeof(buffer), "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return String(buffer);
}

// The panel used to call fillScreen() on every refresh. With a 2 s period that
// produced a very visible black flash. Instead, every line owns a fixed row and
// is redrawn only when its text (or colour) actually changes.
constexpr uint8_t STATUS_MAX_LINES = 18;
constexpr int STATUS_LINE_TOP = 36;
constexpr int STATUS_LINE_HEIGHT = 11;

static String pageLines[STATUS_MAX_LINES];
static uint16_t pageColors[STATUS_MAX_LINES];
static uint8_t pageLineCount = 0;

static String drawnLines[STATUS_MAX_LINES];
static uint16_t drawnColors[STATUS_MAX_LINES];
static bool drawnValid[STATUS_MAX_LINES] = {false};
static uint8_t drawnLineCount = 0;
static bool titleDirty = true;

static void beginPage(const char* title) {
    (void)title;  // the title band is only redrawn when the page changes
    pageLineCount = 0;
}

static void panelLine(const String& text, uint16_t color = TFT_WHITE) {
    if (pageLineCount >= STATUS_MAX_LINES) return;
    pageLines[pageLineCount] = text;
    pageColors[pageLineCount] = color;
    pageLineCount++;
}

static void commitPage(bool force, const char* title) {
    if (force || titleDirty) {
        statusTft.fillRect(0, 0, statusTft.width(), STATUS_LINE_TOP, TFT_BLACK);
        statusTft.setCursor(6, 6);
        statusTft.setTextSize(2);
        statusTft.setTextColor(TFT_CYAN, TFT_BLACK);
        statusTft.println(title);
        statusTft.drawFastHLine(0, 28, statusTft.width(), TFT_DARKGREY);
        statusTft.setTextSize(1);
        titleDirty = false;
        for (uint8_t i = 0; i < STATUS_MAX_LINES; i++) drawnValid[i] = false;
    }

    for (uint8_t i = 0; i < pageLineCount; i++) {
        if (force || !drawnValid[i] || drawnLines[i] != pageLines[i] ||
            drawnColors[i] != pageColors[i]) {
            const int y = STATUS_LINE_TOP + i * STATUS_LINE_HEIGHT;
            statusTft.fillRect(0, y, statusTft.width(), STATUS_LINE_HEIGHT, TFT_BLACK);
            statusTft.setCursor(6, y);
            statusTft.setTextColor(pageColors[i], TFT_BLACK);
            statusTft.println(pageLines[i]);
            drawnLines[i] = pageLines[i];
            drawnColors[i] = pageColors[i];
            drawnValid[i] = true;
        }
    }

    // Clear rows that the previous page used but the current one does not.
    for (uint8_t i = pageLineCount; i < drawnLineCount; i++) {
        statusTft.fillRect(0, STATUS_LINE_TOP + i * STATUS_LINE_HEIGHT,
                           statusTft.width(), STATUS_LINE_HEIGHT, TFT_BLACK);
        drawnValid[i] = false;
    }
    drawnLineCount = pageLineCount;
}

static void drawApPage() {
    beginPage("AP status");
    panelLine("alias  : " + String(config.alias));
    panelLine("state  : " + String(apStateName(apInfo.state)));
    panelLine("run    : " + String(runStatusName(config.runStatus)));
    panelLine("radio  : " + String(apTypeName(apInfo.type)) + " v" + String(apInfo.version));
    panelLine("channel: " + String(apInfo.channel));
    panelLine("wifi   : " + String(WiFi.status() == WL_CONNECTED ? "STA" : "setup") + " " + WiFi.localIP().toString());
    panelLine("rssi   : " + String(WiFi.RSSI()) + " dBm");
    panelLine("clock  : " + fmtClock(time(nullptr)) + (lastTimeSync() ? " (NTP)" : " (syncing)"));
    panelLine("uptime : " + fmtDuration(millis()));
    panelLine("heap   : " + String(ESP.getFreeHeap()) + " / " + String(ESP.getHeapSize()));
    panelLine("psram  : " + String(ESP.getFreePsram() / 1024) + " / " + String(ESP.getPsramSize() / 1024) + " KiB");
    panelLine("");
    panelLine("PREV/NEXT: page   ENTER: light");
    panelLine("HOLD ENTER: home");
}

static void drawTagsPage() {
    beginPage("Tags");
    std::vector<tagRecord*> tags = tagDBSnapshot();
    std::sort(tags.begin(), tags.end(), [](const tagRecord* a, const tagRecord* b) {
        return a->lastseen > b->lastseen;
    });

    const uint32_t now = (uint32_t)time(nullptr);
    uint32_t pending = 0;
    uint32_t recent = 0;
    for (const tagRecord* tag : tags) {
        pending += tag->pendingCount;
        if (now - tag->lastseen < 300) recent++;
    }

    panelLine("total  : " + String(tags.size()) + "   active(5m): " + String(recent));
    panelLine("pending: " + String(pending) + " blocks");
    panelLine("");
    panelLine("MAC              AGE  PEND RSSI", TFT_SILVER);
    size_t shown = 0;
    for (const tagRecord* tag : tags) {
        if (shown++ >= 12) break;
        uint32_t age = (now > tag->lastseen) ? (now - tag->lastseen) : 0;
        String line = macToString(tag->mac) + " ";
        line += String(age > 999 ? 999 : age) + "s ";
        line += String(tag->pendingCount) + "  ";
        line += String(tag->RSSI);
        panelLine(line, TFT_SILVER);
    }
    if (tags.empty()) panelLine("(no tags seen yet)");
}

static void drawSystemPage() {
    beginPage("System");
    panelLine("env    : " + String(STATUS_STR(BUILD_ENV_NAME)));
    panelLine("build  : " + String(STATUS_STR(BUILD_TIME)));
    panelLine("flash  : " + String(ESP.getFlashChipSize() / (1024 * 1024)) + " MB");
    panelLine("psram  : " + String(ESP.getPsramSize() / (1024 * 1024)) + " MB");
    panelLine("littlefs: " + String(Storage.totalSpace() / 1024) + " KiB");
    panelLine("TF     : " + String(sdReady ? sdCardTypeName(sdCardType) : "not ready"));
    if (sdReady) {
        panelLine("  total: " + String(sdTotalMb) + " MB");
        panelLine("  free : " + String(sdFreeMb) + " MB");
    }
    panelLine("backlight: " + String(backlightPercent) + "%");
    panelLine("");
    panelLine("AP IP: " + WiFi.localIP().toString());
    panelLine("Images live in internal flash;");
    panelLine("TF is kept ready, not logged to.");
}

static void drawPage(bool force) {
    switch (currentPage) {
        case 0: drawApPage(); commitPage(force, "AP status"); break;
        case 1: drawTagsPage(); commitPage(force, "Tags"); break;
        default: drawSystemPage(); commitPage(force, "System"); break;
    }
}

// ---------------------------------------------------------------------------
// Task / entry point
// ---------------------------------------------------------------------------

static void statusDisplayTask(void* parameter) {
    bool forceDraw = true;
    uint32_t lastDraw = 0;
    const uint32_t taskStart = millis();
    bool bootReinitDone = false;

    for (;;) {
        // esptool's RTS reset does not always fully reset the LCD and the
        // CH32V003 IO expander: after flashing the panel can stay lit but
        // blank until USB is unplugged and replugged. Re-assert LCD_RST and
        // re-init once, shortly after boot, so a plain flash is enough.
        if (!bootReinitDone && millis() - taskStart >= 3000) {
            bootReinitDone = true;
            lcdResetViaExpander();
            statusTft.init();
            statusTft.setRotation(0);
            // init() leaves the ILI9488 GRAM undefined. The differential
            // refresh only repaints the rows that carry text, so without a
            // full clear the area below the last text line shows random
            // pixels / residue from the previous frame.
            statusTft.fillScreen(TFT_BLACK);
            titleDirty = true;
            forceDraw = true;
        }
        pollButtons(forceDraw);
        if (forceDraw || millis() - lastDraw >= 2000) {
            // A page switch must repaint the title band even if the text matches.
            if (forceDraw) titleDirty = true;
            drawPage(forceDraw);
            lastDraw = millis();
            forceDraw = false;
        }
        vTaskDelay(20 / portTICK_PERIOD_MS);
    }
}

void statusDisplayBegin() {
    pinMode(STATUS_BTN_PREV, INPUT_PULLUP);
    pinMode(STATUS_BTN_NEXT, INPUT_PULLUP);
    pinMode(STATUS_BTN_ENTER, INPUT_PULLUP);

    if (!ioExtInit()) {
        Serial.println("status display: CH32V003 IO expander not responding");
    }
    lcdResetViaExpander();

    statusTft.init();
    statusTft.setRotation(0);
    statusTft.fillScreen(TFT_BLACK);
    statusTft.setCursor(6, 6);
    statusTft.setTextSize(2);
    statusTft.setTextColor(TFT_CYAN, TFT_BLACK);
    statusTft.println("OEPL status");
    statusTft.setTextSize(1);
    statusTft.setTextColor(TFT_WHITE, TFT_BLACK);
    statusTft.println("starting...");
    ioExtPwm(backlightPercent);

    sdInit();
    xTaskCreate(statusDisplayTask, "status panel", 8192, NULL, 1, NULL);
}

#endif
