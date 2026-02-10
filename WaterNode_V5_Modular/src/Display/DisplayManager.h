#ifndef DISPLAY_MANAGER_H
#define DISPLAY_MANAGER_H

#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>
#include "../Config/Config.h"
#include "../Config/Types.h"  // For DisplayPage and MenuItem enums

// Forward declarations
class PHSensor;
class ECSensor;
class TempSensor;
class FloatSensors;
class PumpController;
class WiFiManager;

/**
 * DisplayManager - OLED Display Controller with Multi-Page Views
 * 
 * Features:
 * - SSD1306/SH1106 128x64 OLED support
 * - 5 Display pages (Home, Sensors, Pumps, System, Menu)
 * - 3-button navigation (UP, DOWN, SELECT)
 * - Real-time sensor updates
 * - Status indicators
 * - Icons and graphics
 * - Auto-refresh with configurable interval
 * - Screensaver mode
 * 
 * Hardware:
 * - OLED Display: 128x64 (SSD1306 or SH1106)
 * - I2C Bus 1: SDA=GPIO4, SCL=GPIO5
 * - I2C Address: 0x3C (default)
 * - Button UP: GPIO 14 (pull-up)
 * - Button DOWN: GPIO 15 (pull-up)
 * - Button SELECT: GPIO 16 (pull-up)
 */

// Button GPIO pins
#define BTN_UP_PIN      14
#define BTN_DOWN_PIN    15
#define BTN_SELECT_PIN  16

// Display settings
#define DISPLAY_WIDTH   128
#define DISPLAY_HEIGHT  64
#define DISPLAY_I2C_ADDR 0x3C

class DisplayManager {
private:
    // Display instance (U8g2 with software I2C for custom pins)
    U8G2_SSD1306_128X64_NONAME_F_SW_I2C* display;
    
    // System component pointers
    PHSensor* phSensor;
    ECSensor* ecSensor;
    TempSensor* tempSensor;
    FloatSensors* floatSensors;
    PumpController* pumps;
    WiFiManager* wifi;
    
    // Navigation state
    DisplayPage currentPage;
    MenuItem currentMenuItem;
    uint8_t menuScroll;
    bool inMenu;
    
    // Button state
    bool btnUpPressed;
    bool btnDownPressed;
    bool btnSelectPressed;
    unsigned long lastBtnPress;
    
    // Display state
    bool initialized;
    bool displayOn;
    uint8_t brightness;
    uint8_t contrast;
    unsigned long lastUpdate;
    unsigned long lastActivity;
    uint16_t updateInterval;
    uint16_t screensaverTimeout;
    
    // Animation
    uint8_t animFrame;
    bool animDirection;
    
    // ========== PRIVATE METHODS ==========
    
    // Button handling
    void updateButtons();
    bool isButtonPressed(uint8_t pin);
    void handleButtonPress();
    
    // Page rendering
    void renderHomePage();
    void renderSensorsPage();
    void renderPumpsPage();
    void renderSystemPage();
    void renderMenuPage();
    
    // UI Elements
    void drawHeader(const char* title);
    void drawFooter();
    void drawStatusBar();
    void drawProgressBar(uint8_t x, uint8_t y, uint8_t width, uint8_t height, float value, float max);
    void drawIcon(uint8_t x, uint8_t y, const char* iconName);
    void drawWiFiIcon(int8_t rssi);
    void drawBatteryIcon(float voltage);
    void drawPumpIcon(uint8_t pumpNum, bool isRunning);
    void drawScrollIndicator(uint8_t totalItems, uint8_t currentItem);
    
    // Helpers
    void centerText(uint8_t y, const char* text);
    void drawValue(uint8_t x, uint8_t y, const char* label, float value, const char* unit);
    void drawTrend(uint8_t x, uint8_t y, float current, float previous);
    String formatUptime(unsigned long seconds);
    
    // Screensaver
    void activateScreensaver();
    void deactivateScreensaver();
    bool isScreensaverActive();
    
public:
    /**
     * Constructor
     */
    DisplayManager();
    
    /**
     * Destructor
     */
    ~DisplayManager();
    
    /**
     * Initialize display and buttons
     * @return true if successful
     */
    bool begin();
    
    /**
     * Attach system components (call in setup)
     * @param ph Pointer to PHSensor
     * @param ec Pointer to ECSensor
     * @param temp Pointer to TempSensor
     * @param floats Pointer to FloatSensors
     * @param pumpCtrl Pointer to PumpController
     * @param wifiMgr Pointer to WiFiManager
     */
    void attachSensors(PHSensor* ph, ECSensor* ec, TempSensor* temp, 
                       FloatSensors* floats, PumpController* pumpCtrl, 
                       WiFiManager* wifiMgr);
    
    /**
     * Update display (call in loop)
     * Updates display content based on refresh interval
     */
    void update();
    
    /**
     * Force immediate display refresh
     */
    void refresh();
    
    /**
     * Navigate to specific page
     * @param page Page to display
     */
    void showPage(DisplayPage page);
    
    /**
     * Navigate to next page
     */
    void nextPage();
    
    /**
     * Navigate to previous page
     */
    void previousPage();
    
    /**
     * Show boot splash screen
     * @param version System version string
     */
    void showSplashScreen(const char* version);
    
    /**
     * Show message overlay
     * @param title Message title
     * @param message Message text
     * @param duration Duration in milliseconds (0 = wait for button)
     */
    void showMessage(const char* title, const char* message, uint16_t duration = 0);
    
    /**
     * Show alert
     * @param level Alert level (INFO, WARNING, ERROR)
     * @param message Alert message
     */
    void showAlert(const char* level, const char* message);
    
    /**
     * Clear display
     */
    void clear();
    
    /**
     * Turn display on/off
     * @param on true = on, false = off
     */
    void setDisplayPower(bool on);
    
    /**
     * Set display brightness
     * @param level Brightness level (0-255)
     */
    void setBrightness(uint8_t level);
    
    /**
     * Set display contrast
     * @param level Contrast level (0-255)
     */
    void setContrast(uint8_t level);
    
    /**
     * Set update interval
     * @param intervalMs Interval in milliseconds (default: 1000)
     */
    void setUpdateInterval(uint16_t intervalMs);
    
    /**
     * Set screensaver timeout
     * @param timeoutSeconds Timeout in seconds (0 = disabled)
     */
    void setScreensaverTimeout(uint16_t timeoutSeconds);
    
    /**
     * Check if display is initialized
     * @return true if initialized
     */
    bool isInitialized() const { return initialized; }
    
    /**
     * Get current page
     * @return Current DisplayPage
     */
    DisplayPage getCurrentPage() const { return currentPage; }
};

#endif // DISPLAY_MANAGER_H