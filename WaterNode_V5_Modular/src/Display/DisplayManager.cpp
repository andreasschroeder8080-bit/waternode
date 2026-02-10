#include "DisplayManager.h"
#include "../Sensors/PHSensor.h"
#include "../Sensors/ECSensor.h"
#include "../Sensors/TempSensor.h"
#include "../Sensors/FloatSensors.h"
#include "../Pumps/PumpController.h"
#include "../Network/WiFiManager.h"

// ============================================================
// CONSTRUCTOR & DESTRUCTOR
// ============================================================

DisplayManager::DisplayManager()
    : display(nullptr)
    , phSensor(nullptr)
    , ecSensor(nullptr)
    , tempSensor(nullptr)
    , floatSensors(nullptr)
    , pumps(nullptr)
    , wifi(nullptr)
    , currentPage(DisplayPage::HOME)
    , currentMenuItem(MenuItem::BRIGHTNESS)
    , menuScroll(0)
    , inMenu(false)
    , btnUpPressed(false)
    , btnDownPressed(false)
    , btnSelectPressed(false)
    , lastBtnPress(0)
    , initialized(false)
    , displayOn(true)
    , brightness(255)
    , contrast(255)
    , lastUpdate(0)
    , lastActivity(0)
    , updateInterval(1000)  // 1 second default
    , screensaverTimeout(300)  // 5 minutes default
    , animFrame(0)
    , animDirection(true)
{
}

DisplayManager::~DisplayManager() {
    if (display) {
        delete display;
        display = nullptr;
    }
}

// ============================================================
// INITIALIZATION
// ============================================================

bool DisplayManager::begin() {
    Serial.println("\n╔═══════════════════════════════════════════════════════════╗");
    Serial.println("║           DISPLAY MANAGER INITIALIZATION                 ║");
    Serial.println("╚═══════════════════════════════════════════════════════════╝");
    
    // Initialize button pins
    pinMode(BTN_UP_PIN, INPUT_PULLUP);
    pinMode(BTN_DOWN_PIN, INPUT_PULLUP);
    pinMode(BTN_SELECT_PIN, INPUT_PULLUP);
    Serial.println("  ✅ Button pins configured (GPIO 14, 15, 16)");
    
    // V5.0.23: Use Software I2C to avoid conflicts with other I2C devices
    // This is more reliable on ESP32-S3 with custom pins
    // SDA=GPIO4, SCL=GPIO5
    display = new U8G2_SSD1306_128X64_NONAME_F_SW_I2C(
        U8G2_R0,           // Rotation
        /* SCL */ 5,       // Clock pin
        /* SDA */ 4,       // Data pin
        U8X8_PIN_NONE      // Reset pin (not used)
    );
    
    if (!display) {
        Serial.println("  ❌ Failed to create display object");
        return false;
    }
    
    // Begin display with explicit I2C address
    display->setI2CAddress(DISPLAY_I2C_ADDR * 2);  // U8g2 expects address shifted
    
    if (!display->begin()) {
        Serial.println("  ❌ Display begin() failed - check wiring!");
        delete display;
        display = nullptr;
        return false;
    }
    
    Serial.print("  ✅ Display initialized (128x64, I2C 0x");
    Serial.print(DISPLAY_I2C_ADDR, HEX);
    Serial.println(")");
    Serial.println("  📍 I2C pins: SDA=GPIO4, SCL=GPIO5 (Software I2C)");
    
    // Set initial display settings
    display->setContrast(contrast);
    display->enableUTF8Print();
    
    // Clear display
    display->clearBuffer();
    display->sendBuffer();
    
    initialized = true;
    lastActivity = millis();
    
    Serial.println("\n  🎨 Display Manager ready!");
    Serial.println("  📱 Pages: Home, Sensors, Pumps, System, Menu");
    Serial.println("  🎮 Navigation: UP(GPIO14), DOWN(GPIO15), SELECT(GPIO16)");
    
    return true;
}

// ============================================================
// ATTACH SYSTEM COMPONENTS
// ============================================================

void DisplayManager::attachSensors(PHSensor* ph, ECSensor* ec, TempSensor* temp, 
                                   FloatSensors* floats, PumpController* pumpCtrl, 
                                   WiFiManager* wifiMgr) {
    phSensor = ph;
    ecSensor = ec;
    tempSensor = temp;
    floatSensors = floats;
    pumps = pumpCtrl;
    wifi = wifiMgr;
    
    Serial.println("  ✅ System components attached to Display Manager");
}

// ============================================================
// MAIN UPDATE LOOP
// ============================================================

void DisplayManager::update() {
    if (!initialized || !display) return;
    
    // V5.0.23: Safety check - skip if display might be disconnected
    static uint8_t failCount = 0;
    static unsigned long lastSuccessfulUpdate = 0;
    
    // Check buttons
    updateButtons();
    
    // Check for screensaver
    if (screensaverTimeout > 0) {
        if (isScreensaverActive() && !displayOn) {
            return;  // Display is off, don't update
        }
        
        if ((millis() - lastActivity) > (screensaverTimeout * 1000UL)) {
            activateScreensaver();
            return;
        }
    }
    
    // Update display at configured interval
    if ((millis() - lastUpdate) >= updateInterval) {
        refresh();
        lastUpdate = millis();
        lastSuccessfulUpdate = millis();
        failCount = 0;  // Reset fail counter on success
        
        // Update animation frame
        if (animDirection) {
            animFrame++;
            if (animFrame >= 100) animDirection = false;
        } else {
            animFrame--;
            if (animFrame == 0) animDirection = true;
        }
    }
}

void DisplayManager::refresh() {
    if (!initialized || !display) return;
    
    display->clearBuffer();
    
    // Render current page
    switch (currentPage) {
        case DisplayPage::HOME:
            renderHomePage();
            break;
        case DisplayPage::SENSORS:
            renderSensorsPage();
            break;
        case DisplayPage::PUMPS:
            renderPumpsPage();
            break;
        case DisplayPage::SYSTEM:
            renderSystemPage();
            break;
        case DisplayPage::MENU:
            renderMenuPage();
            break;
        default:
            renderHomePage();
            break;
    }
    
    display->sendBuffer();
}

// ============================================================
// BUTTON HANDLING
// ============================================================

void DisplayManager::updateButtons() {
    bool upNow = isButtonPressed(BTN_UP_PIN);
    bool downNow = isButtonPressed(BTN_DOWN_PIN);
    bool selectNow = isButtonPressed(BTN_SELECT_PIN);
    
    // Debounce (50ms)
    if ((millis() - lastBtnPress) < 50) return;
    
    // Detect button press (falling edge)
    if (upNow && !btnUpPressed) {
        handleButtonPress();
        previousPage();
        lastActivity = millis();
        deactivateScreensaver();
    }
    
    if (downNow && !btnDownPressed) {
        handleButtonPress();
        nextPage();
        lastActivity = millis();
        deactivateScreensaver();
    }
    
    if (selectNow && !btnSelectPressed) {
        handleButtonPress();
        // SELECT action depends on current page
        if (currentPage == DisplayPage::MENU) {
            // Handle menu item selection
            inMenu = !inMenu;
        }
        lastActivity = millis();
        deactivateScreensaver();
    }
    
    btnUpPressed = upNow;
    btnDownPressed = downNow;
    btnSelectPressed = selectNow;
}

bool DisplayManager::isButtonPressed(uint8_t pin) {
    return digitalRead(pin) == LOW;  // Active low (pull-up)
}

void DisplayManager::handleButtonPress() {
    lastBtnPress = millis();
}

// ============================================================
// PAGE NAVIGATION
// ============================================================

void DisplayManager::showPage(DisplayPage page) {
    currentPage = page;
    refresh();
}

void DisplayManager::nextPage() {
    uint8_t pageNum = static_cast<uint8_t>(currentPage);
    pageNum++;
    if (pageNum >= static_cast<uint8_t>(DisplayPage::COUNT)) {
        pageNum = 0;
    }
    currentPage = static_cast<DisplayPage>(pageNum);
    refresh();
}

void DisplayManager::previousPage() {
    uint8_t pageNum = static_cast<uint8_t>(currentPage);
    if (pageNum == 0) {
        pageNum = static_cast<uint8_t>(DisplayPage::COUNT) - 1;
    } else {
        pageNum--;
    }
    currentPage = static_cast<DisplayPage>(pageNum);
    refresh();
}

// ============================================================
// PAGE RENDERING - HOME PAGE
// ============================================================

void DisplayManager::renderHomePage() {
    drawHeader("WaterNode V5");
    
    // Get sensor values
    float pH = phSensor ? phSensor->read(25.0f) : 0.0f;
    float ec = ecSensor ? ecSensor->read(25.0f) : 0.0f;
    float temp = tempSensor ? tempSensor->read() : 25.0f;
    
    // Draw sensor values in grid layout
    display->setFont(u8g2_font_6x10_tf);
    
    // pH (top left)
    display->drawStr(2, 24, "pH");
    display->setFont(u8g2_font_logisoso16_tf);
    if (pH > 0 && pH < 14) {
        char buf[8];
        snprintf(buf, sizeof(buf), "%.1f", pH);
        display->drawStr(2, 40, buf);
    } else {
        display->drawStr(2, 40, "-.--");
    }
    
    // EC (top right)
    display->setFont(u8g2_font_6x10_tf);
    display->drawStr(66, 24, "EC");
    display->setFont(u8g2_font_logisoso16_tf);
    char ecBuf[8];
    snprintf(ecBuf, sizeof(ecBuf), "%d", (int)ec);
    display->drawStr(66, 40, ecBuf);
    display->setFont(u8g2_font_6x10_tf);
    display->drawStr(100, 40, "uS");
    
    // Temperature (bottom center)
    display->drawStr(40, 52, "Temp:");
    char tempBuf[8];
    snprintf(tempBuf, sizeof(tempBuf), "%.1fC", temp);
    display->drawStr(70, 52, tempBuf);
    
    drawFooter();
}

// ============================================================
// PAGE RENDERING - SENSORS PAGE
// ============================================================

void DisplayManager::renderSensorsPage() {
    drawHeader("Sensors");
    
    float pH = phSensor ? phSensor->read(25.0f) : 0.0f;
    float ec = ecSensor ? ecSensor->read(25.0f) : 0.0f;
    float temp = tempSensor ? tempSensor->read() : 25.0f;
    
    display->setFont(u8g2_font_6x10_tf);
    
    // pH Sensor
    display->drawStr(2, 24, "pH:");
    if (pH > 0 && pH < 14) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%.2f", pH);
        display->drawStr(30, 24, buf);
        
        // pH bar (0-14)
        drawProgressBar(2, 26, 60, 6, pH, 14.0f);
        
        // Calibration status
        bool calibrated = phSensor ? phSensor->getIsCalibrated() : false;
        display->drawStr(65, 24, calibrated ? "[CAL]" : "[---]");
    } else {
        display->drawStr(30, 24, "Not Calibrated");
    }
    
    // EC Sensor
    display->drawStr(2, 40, "EC:");
    char ecBuf[16];
    snprintf(ecBuf, sizeof(ecBuf), "%d uS/cm", (int)ec);
    display->drawStr(30, 40, ecBuf);
    
    // EC bar (0-3000)
    drawProgressBar(2, 42, 60, 6, ec, 3000.0f);
    
    // Calibration status
    bool ecCalibrated = ecSensor ? ecSensor->getIsCalibrated() : false;
    display->drawStr(65, 40, ecCalibrated ? "[CAL]" : "[---]");
    
    // Temperature
    display->drawStr(2, 56, "Temp:");
    char tempBuf[16];
    snprintf(tempBuf, sizeof(tempBuf), "%.1f C", temp);
    display->drawStr(30, 56, tempBuf);
    
    drawFooter();
}

// ============================================================
// PAGE RENDERING - PUMPS PAGE
// ============================================================

void DisplayManager::renderPumpsPage() {
    drawHeader("Pumps");
    
    display->setFont(u8g2_font_6x10_tf);
    
    // Show pump status in 2 columns
    for (uint8_t i = 0; i < 8; i++) {
        uint8_t x = (i % 2) * 64 + 2;
        uint8_t y = 24 + (i / 2) * 10;
        
        // Pump number
        char label[4];
        snprintf(label, sizeof(label), "P%d:", i);
        display->drawStr(x, y, label);
        
        // Pump status
        bool isRunning = pumps ? pumps->isRunning(i) : false;
        if (isRunning) {
            display->drawStr(x + 20, y, "[ON]");
            // Draw small animated indicator
            if (animFrame % 20 < 10) {
                display->drawBox(x + 45, y - 7, 3, 7);
            }
        } else {
            display->drawStr(x + 20, y, "OFF");
        }
    }
    
    drawFooter();
}

// ============================================================
// PAGE RENDERING - SYSTEM PAGE
// ============================================================

void DisplayManager::renderSystemPage() {
    drawHeader("System");
    
    display->setFont(u8g2_font_6x10_tf);
    
    // WiFi Status
    if (wifi && wifi->isConnected()) {
        display->drawStr(2, 24, "WiFi: Connected");
        
        // SSID
        String ssid = wifi->getSSID();
        if (ssid.length() > 18) ssid = ssid.substring(0, 18);
        display->drawStr(2, 34, ssid.c_str());
        
        // RSSI
        int8_t rssi = wifi->getRSSI();
        char rssiBuf[16];
        snprintf(rssiBuf, sizeof(rssiBuf), "RSSI: %d dBm", rssi);
        display->drawStr(2, 44, rssiBuf);
    } else {
        display->drawStr(2, 24, "WiFi: Disconnected");
    }
    
    // Memory
    uint32_t freeHeap = ESP.getFreeHeap();
    char memBuf[20];
    snprintf(memBuf, sizeof(memBuf), "Heap: %d KB", freeHeap / 1024);
    display->drawStr(2, 54, memBuf);
    
    drawFooter();
}

// ============================================================
// PAGE RENDERING - MENU PAGE
// ============================================================

void DisplayManager::renderMenuPage() {
    drawHeader("Menu");
    
    display->setFont(u8g2_font_6x10_tf);
    
    const char* menuItems[] = {
        "Brightness",
        "Contrast",
        "Screensaver",
        "Calibrate",
        "Reset",
        "Back"
    };
    
    // Show 4 menu items at a time
    for (uint8_t i = 0; i < 4; i++) {
        uint8_t itemIndex = menuScroll + i;
        if (itemIndex >= static_cast<uint8_t>(MenuItem::COUNT)) break;
        
        uint8_t y = 24 + i * 10;
        
        // Highlight selected item
        if (itemIndex == static_cast<uint8_t>(currentMenuItem)) {
            display->drawBox(0, y - 8, 128, 10);
            display->setDrawColor(0);  // Invert text
        }
        
        display->drawStr(4, y, menuItems[itemIndex]);
        
        if (itemIndex == static_cast<uint8_t>(currentMenuItem)) {
            display->setDrawColor(1);  // Normal text
        }
    }
    
    // Scroll indicator
    if (static_cast<uint8_t>(MenuItem::COUNT) > 4) {
        drawScrollIndicator(static_cast<uint8_t>(MenuItem::COUNT), 
                          static_cast<uint8_t>(currentMenuItem));
    }
    
    drawFooter();
}

// ============================================================
// UI ELEMENTS
// ============================================================

void DisplayManager::drawHeader(const char* title) {
    // Header bar
    display->drawBox(0, 0, 128, 14);
    display->setDrawColor(0);  // Invert for white text
    
    // Title
    display->setFont(u8g2_font_7x13B_tf);
    uint8_t titleWidth = display->getStrWidth(title);
    uint8_t titleX = (128 - titleWidth) / 2;
    display->drawStr(titleX, 11, title);
    
    display->setDrawColor(1);  // Back to normal
    
    // Divider line
    display->drawHLine(0, 14, 128);
}

void DisplayManager::drawFooter() {
    // Page indicator
    display->setFont(u8g2_font_5x7_tf);
    
    uint8_t currentPageNum = static_cast<uint8_t>(currentPage) + 1;
    uint8_t totalPages = static_cast<uint8_t>(DisplayPage::COUNT);
    
    char pageBuf[8];
    snprintf(pageBuf, sizeof(pageBuf), "%d/%d", currentPageNum, totalPages);
    
    uint8_t pageWidth = display->getStrWidth(pageBuf);
    display->drawStr(128 - pageWidth - 2, 62, pageBuf);
    
    // Navigation hints
    display->drawStr(2, 62, "UP");
    display->drawStr(20, 62, "DN");
    display->drawStr(38, 62, "OK");
}

void DisplayManager::drawProgressBar(uint8_t x, uint8_t y, uint8_t width, 
                                     uint8_t height, float value, float max) {
    // Outline
    display->drawFrame(x, y, width, height);
    
    // Fill
    if (max > 0) {
        float percent = value / max;
        if (percent > 1.0f) percent = 1.0f;
        if (percent < 0.0f) percent = 0.0f;
        
        uint8_t fillWidth = (width - 2) * percent;
        if (fillWidth > 0) {
            display->drawBox(x + 1, y + 1, fillWidth, height - 2);
        }
    }
}

void DisplayManager::drawScrollIndicator(uint8_t totalItems, uint8_t currentItem) {
    // Scrollbar on right edge
    uint8_t barHeight = 40;  // Scrollable area height
    uint8_t barY = 20;
    
    // Background
    display->drawFrame(126, barY, 2, barHeight);
    
    // Thumb
    float itemHeight = (float)barHeight / totalItems;
    uint8_t thumbY = barY + (currentItem * itemHeight);
    uint8_t thumbHeight = itemHeight;
    if (thumbHeight < 4) thumbHeight = 4;
    
    display->drawBox(126, thumbY, 2, thumbHeight);
}

void DisplayManager::centerText(uint8_t y, const char* text) {
    uint8_t width = display->getStrWidth(text);
    uint8_t x = (128 - width) / 2;
    display->drawStr(x, y, text);
}

// ============================================================
// SPECIAL DISPLAYS
// ============================================================

void DisplayManager::showSplashScreen(const char* version) {
    if (!initialized) return;
    
    display->clearBuffer();
    
    // Logo/Title
    display->setFont(u8g2_font_10x20_tf);
    centerText(25, "WaterNode");
    
    // Version
    display->setFont(u8g2_font_7x13_tf);
    centerText(45, version);
    
    // Loading bar animation
    drawProgressBar(20, 50, 88, 8, animFrame, 100);
    
    display->sendBuffer();
}

void DisplayManager::showMessage(const char* title, const char* message, uint16_t duration) {
    if (!initialized) return;
    
    display->clearBuffer();
    
    // Title
    display->setFont(u8g2_font_7x13B_tf);
    centerText(20, title);
    
    // Message
    display->setFont(u8g2_font_6x10_tf);
    
    // Word wrap message
    // Simple version: just center it
    centerText(35, message);
    
    // OK prompt if duration is 0
    if (duration == 0) {
        display->setFont(u8g2_font_5x7_tf);
        centerText(55, "Press OK");
    }
    
    display->sendBuffer();
    
    // Wait if duration specified
    if (duration > 0) {
        delay(duration);
        refresh();
    }
}

void DisplayManager::showAlert(const char* level, const char* message) {
    showMessage(level, message, 2000);
}

// ============================================================
// DISPLAY CONTROL
// ============================================================

void DisplayManager::clear() {
    if (!initialized) return;
    display->clearBuffer();
    display->sendBuffer();
}

void DisplayManager::setDisplayPower(bool on) {
    if (!initialized) return;
    
    if (on) {
        display->setPowerSave(0);
        displayOn = true;
    } else {
        display->setPowerSave(1);
        displayOn = false;
    }
}

void DisplayManager::setBrightness(uint8_t level) {
    brightness = level;
    if (initialized) {
        display->setContrast(level);
    }
}

void DisplayManager::setContrast(uint8_t level) {
    contrast = level;
    if (initialized) {
        display->setContrast(level);
    }
}

void DisplayManager::setUpdateInterval(uint16_t intervalMs) {
    updateInterval = intervalMs;
}

void DisplayManager::setScreensaverTimeout(uint16_t timeoutSeconds) {
    screensaverTimeout = timeoutSeconds;
}

// ============================================================
// SCREENSAVER
// ============================================================

void DisplayManager::activateScreensaver() {
    if (!displayOn) return;  // Already off
    
    setDisplayPower(false);
    Serial.println("[Display] Screensaver activated");
}

void DisplayManager::deactivateScreensaver() {
    if (displayOn) return;  // Already on
    
    setDisplayPower(true);
    refresh();
    Serial.println("[Display] Screensaver deactivated");
}

bool DisplayManager::isScreensaverActive() {
    return !displayOn;
}

// ============================================================
// HELPERS
// ============================================================

String DisplayManager::formatUptime(unsigned long seconds) {
    unsigned long days = seconds / 86400;
    seconds %= 86400;
    unsigned long hours = seconds / 3600;
    seconds %= 3600;
    unsigned long minutes = seconds / 60;
    
    char buf[32];
    if (days > 0) {
        snprintf(buf, sizeof(buf), "%lud %luh", days, hours);
    } else if (hours > 0) {
        snprintf(buf, sizeof(buf), "%luh %lum", hours, minutes);
    } else {
        snprintf(buf, sizeof(buf), "%lum", minutes);
    }
    
    return String(buf);
}