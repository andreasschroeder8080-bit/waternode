#include <Arduino.h>
#include <Preferences.h>  // For NVS calibration storage
/*
 * WaterNode V5.0.25 - ESPNOW
 * ESP32-S3 FIXED VERSION - USB CDC Boot Fix Applied
 * 
 * NEW IN V5.0.25-ESPNOW:
 * - ESP-NOW integration for UmweltNode
 * - Receives environmental data: VPD, CO2, PPFD, Leaf Temp
 * - Real-time environmental monitoring in dashboard
 * - Automatic node discovery and pairing
 * 
 * NEW IN V5.0.21-AUTODOSE:
 * - Automatic pH and EC dosing controller
 * - Configurable check intervals (1-60 min)
 * - Independent pH/EC cooldowns
 * - Night mode (pause during dark hours)
 * - Daily statistics tracking
 * - NVS persistence for settings
 * - WebSocket log callback for dashboard
 * 
 * CRITICAL FIX V5.0.18:
 * - Fixed pH sensor "stuck at 5.99" bug
 * - Centralized sensor data structure (no duplicate reads)
 * - WebSocket and API now use cached sensor values
 * - Increased ADS1115 oversampling: 8 → 16 samples
 * - All modules read from same data source
 * 
 * FEATURES INTEGRATED:
 * - All original fixes from FIXES edition
 * - Storage module for persistent settings
 * - Reservoir management with float sensors  
 * - AutoFill controller
 * - Ratio-based nutrient dosing system
 * - WiFi Manager (Multi-network, Auto-reconnect, mDNS, AP fallback)
 * - WiFi Configuration Portal (Web-based network setup)
 * - ESP32-S3 USB CDC Boot Fix (CRITICAL!)
 * - Sensor Calibration with NVS Persistence (FIXED!)
 * - OLED Display with 5 pages (HOME, SENSORS, PUMPS, SYSTEM, MENU)
 * - 3-Button Navigation (UP, DOWN, SELECT)
 * - AutoDosing Controller (V5.0.21-AUTODOSE)
 * - ESP-NOW UmweltNode Integration (V5.0.25) ← NEW!
 * 
 * Date: 2025-12-06
 * Version: V5.0.25-ESPNOW
 */

#include <Wire.h>
#include <Adafruit_ADS1X15.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <LittleFS.h>

#include "Config/Config.h"
#include "Config/Pins.h"
#include "Config/Types.h"
#include "Sensors/PHSensor.h"
#include "Sensors/ECSensor.h"
#include "Sensors/TempSensor.h"
#include "Sensors/FloatSensors.h"
#include "Pumps/PumpController.h"
#include "Controllers/DosingController.h"
#include "Recipes/RecipeEngine.h"
#include "Controllers/PIDController.h"
#include "AutoDosing/AutoDosing.h"

// Storage & Management modules (if available)
#ifdef STORAGE_ENABLED
#include "Storage/StorageManager.h"
#include "Storage/SensorHistory.h"  // V5.0.22-HISTORY
#include "Storage/DosingHistory.h"  // V5.0.24-EXPORT
#include "Reservoir/ReservoirManager.h"
#include "AutoFill/AutoFillController.h"
#endif

// NEW: Ratio-Based Dosing
#include "RatioDosing/RatioBasedDosing.h"

// NEW: WiFi Manager
#include "Network/WiFiManager.h"
#include "Network/ConfigWebServer.h"
#include "Network/WebServerPWA.h"

// NEW: Display Manager (OLED 128x64)
#include "Display/DisplayManager.h"

// NEW: ESP-NOW Handler for UmweltNode (V5.0.25)
#include "Network/ESPNowHandler.h"

// NEW: Sinric Pro (Alexa/Google Integration) V5.0.22
#define SINRICPRO_ENABLED
#ifdef SINRICPRO_ENABLED
#include <SinricPro.h>
#include <SinricProTemperaturesensor.h>
#define SINRIC_APP_KEY    "f0ff5733-28a9-4f99-b6e8-8d53c86492fa"
#define SINRIC_APP_SECRET "ec0016b1-fbc3-4574-93d9-88a325eb167e-cb395085-a8ec-4344-acf0-9c57752da3cc"
#define SINRIC_TEMP_ID    "692e1f91729a4887d7dac945"
#define SINRIC_PH_ID      "692eee1f729a4887d7db24d3"
#define SINRIC_EC_ID      "692eee91729a4887d7db2554"
#endif

// Hardware instances
Adafruit_ADS1115 ads;
OneWire oneWire(TEMP_SENSOR_PIN);
DallasTemperature tempSensors(&oneWire);

// System modules
PHSensor phSensor(&ads);
ECSensor ecSensor(&ads);
TempSensor tempSensor;
FloatSensors floatSensors;
PumpController pumps;
DosingController dosing(&pumps);
RecipeEngine recipes;
PIDController pidPH;
PIDController pidEC;

// Storage & Management (if available)
#ifdef STORAGE_ENABLED
StorageManager storage;
ReservoirManager reservoir;
AutoFillController autoFill;
SensorHistory sensorHistory;  // V5.0.22-HISTORY
DosingHistory dosingHistory;  // V5.0.24-EXPORT
#endif

// NEW: Ratio-Based Dosing
RatioBasedDosing ratioDosing;

// NEW: AutoDosing (V5.0.21-AUTODOSE)
AutoDosing autoDosing;

// NEW: WiFi Manager
WiFiManager wifiManager;
ConfigWebServer configServer(&wifiManager);
WebServerPWA webServer;

// NEW: Display Manager (OLED 128x64)
DisplayManager displayMgr;

// NEW: Sinric Pro (Alexa/Google) V5.0.22
#ifdef SINRICPRO_ENABLED
uint32_t sinricLastUpdate = 0;
float sinricLastPh = 0, sinricLastEc = 0, sinricLastTemp = 0;

void setupSinricPro() {
    Serial.println("[SinricPro] Setting up Alexa/Google integration...");
    webServer.logInfo("[SinricPro] Setting up Alexa/Google integration...");
    
    // Register all 3 temperature sensors
    Serial.println("[SinricPro] Registering Temp sensor...");
    SinricProTemperaturesensor& tempSensor = SinricPro[SINRIC_TEMP_ID];
    
    Serial.println("[SinricPro] Registering pH sensor...");
    SinricProTemperaturesensor& phSensor = SinricPro[SINRIC_PH_ID];
    
    Serial.println("[SinricPro] Registering EC sensor...");
    SinricProTemperaturesensor& ecSensor = SinricPro[SINRIC_EC_ID];
    
    // Setup callbacks
    SinricPro.onConnected([]() {
        Serial.println("[SinricPro] ✅ Connected to Sinric Pro cloud!");
        webServer.logSuccess("[SinricPro] ✅ Connected to Sinric Pro cloud!");
        
        // Send initial values to bring sensors online (with delays)
        SinricProTemperaturesensor& ts = SinricPro[SINRIC_TEMP_ID];
        ts.sendTemperatureEvent(25.0, 0);
        delay(200);
        
        SinricProTemperaturesensor& phs = SinricPro[SINRIC_PH_ID];
        phs.sendTemperatureEvent(7.0, 0);
        delay(200);
        
        SinricProTemperaturesensor& ecs = SinricPro[SINRIC_EC_ID];
        ecs.sendTemperatureEvent(1.0, 0);  // 1.0 = 1000 µS/cm
        delay(200);
        
        Serial.println("[SinricPro] All sensors online!");
        webServer.logSuccess("[SinricPro] ✅ Alle Sensoren online!");
    });
    
    SinricPro.onDisconnected([]() {
        Serial.println("[SinricPro] ⚠️ Disconnected from Sinric Pro cloud");
        webServer.logWarning("[SinricPro] ⚠️ Disconnected from Sinric Pro cloud");
    });
    
    // Begin connection
    Serial.println("[SinricPro] Connecting to cloud...");
    webServer.logInfo("[SinricPro] Connecting to cloud...");
    SinricPro.begin(SINRIC_APP_KEY, SINRIC_APP_SECRET);
    Serial.println("[SinricPro] ✅ Initialization complete");
    webServer.logSuccess("[SinricPro] ✅ Ready!");
}

void updateSinricProSensors(float ph, float ec, float temp) {
    uint32_t now = millis();
    
    // Only update every 60 seconds
    if (now - sinricLastUpdate < 60000 && sinricLastUpdate != 0) {
        return;
    }
    
    // Check if values changed significantly
    bool changed = abs(ph - sinricLastPh) > 0.05 || 
                   abs(ec - sinricLastEc) > 20 || 
                   abs(temp - sinricLastTemp) > 0.3;
    
    if (changed || sinricLastUpdate == 0) {
        // Send Temperature
        SinricProTemperaturesensor& tempSensor = SinricPro[SINRIC_TEMP_ID];
        tempSensor.sendTemperatureEvent(temp, 0);
        delay(100);  // Small delay between events
        
        // Send pH (as "temperature")
        SinricProTemperaturesensor& phSensor = SinricPro[SINRIC_PH_ID];
        phSensor.sendTemperatureEvent(ph, 0);
        delay(100);  // Small delay between events
        
        // Send EC (as "temperature") - divide by 1000 so 1400µS = 1.4°
        SinricProTemperaturesensor& ecSensor = SinricPro[SINRIC_EC_ID];
        float ecToSend = (ec > 0) ? (ec / 1000.0f) : 0.001f;  // 1400 µS/cm → 1.4
        ecSensor.sendTemperatureEvent(ecToSend, 0);
        
        Serial.printf("[SinricPro] Sent: Temp=%.1f°C, pH=%.2f, EC=%.0f (as %.2f°)\n", temp, ph, ec, ecToSend);
        
        char buf[100];
        snprintf(buf, sizeof(buf), "[SinricPro] → Cloud: T=%.1f, pH=%.2f, EC=%.0f (%.2f)", temp, ph, ec, ecToSend);
        webServer.logDebug(buf);
        
        sinricLastPh = ph;
        sinricLastEc = ec;
        sinricLastTemp = temp;
        sinricLastUpdate = now;
    }
}
#endif

// Timing
unsigned long lastSensorRead = 0;
unsigned long lastPumpUpdate = 0;
unsigned long lastPIDUpdate = 0;
unsigned long lastDosingCheck = 0;
unsigned long lastStatusPrint = 0;
unsigned long lastHeapCheck = 0;       // V5.0.23: Memory monitoring
unsigned long lastGrowDayCheck = 0;    // V5.0.23: Daily grow day update

// NTP Time (V5.0.23)
#include <time.h>
const char* ntpServer = "pool.ntp.org";
const long gmtOffset_sec = 3600;       // Germany: UTC+1
const int daylightOffset_sec = 3600;   // Summer time: +1h
bool ntpSynced = false;

// ✅ V5.0.22: Sensor warmup - ignore first 3 readings (ADS1115 stabilization)
uint8_t sensorWarmupCount = 0;
const uint8_t SENSOR_WARMUP_READINGS = 3;  // 3 × 5s = 15 seconds warmup
uint32_t growStartTimestamp = 0;       // Unix timestamp when grow started

// Sensor data
SensorData data;

// System settings
bool useRatioDosing = true;
uint16_t currentDayOfGrow = 1;
RecipeBrand currentBrand = RecipeBrand::BIOBIZZ;

// Terminal welcome messages flag
bool terminalWelcomeSent = false;

// ============================================================
// FUNCTION FORWARD DECLARATIONS
// ============================================================
void checkAndExecuteDosing();
void printDashboard();
void handleSerialCommands();
void printHelp();
void setupWiFi();

// ============================================================
// CALIBRATION HELPER FUNCTIONS - FIXED!
// ============================================================
// These functions are called by WebServerPWA.cpp
// They now properly use StorageManager instead of separate Preferences

void savePHCalibration() {
    #ifdef STORAGE_ENABLED
    if (&storage) {
        // Speicher-Layout liegt im Sensor – hier nur Trigger
        phSensor.saveToStorage(&storage);
        phSensor.loadFromStorage(&storage);  // Verify / re-sync
        
        float cal7V = phSensor.getCal7V();
        float cal4V = phSensor.getCal4V();

        // ✅ FIXED: Logging nur noch, keine direkte NVS-Manipulation
        Serial.print("[pH] ✅ Calibration saved to NVS: 7.00=");
        Serial.print(cal7V, 3);
        Serial.print("V, 4.01=");
        Serial.print(cal4V, 3);
        Serial.println("V");
        
        // Also update Terminal Tab
        webServer.logSuccess("✅ pH calibration saved to NVS");
    }
    #endif
}

void saveECCalibration() {
    #ifdef STORAGE_ENABLED
    if (&storage) {
        // Speicher-Layout liegt im Sensor – hier nur Trigger
        ecSensor.saveToStorage(&storage);
        ecSensor.loadFromStorage(&storage);  // Verify / re-sync
        
        float cal1413V = ecSensor.getCal1413V();
        
        // ✅ FIXED: Logging nur noch, keine direkte NVS-Manipulation
        Serial.print("[EC] ✅ Calibration saved to NVS: 1413=");
        Serial.print(cal1413V, 3);
        Serial.println("V");
        
        // Also update Terminal Tab
        webServer.logSuccess("✅ EC calibration saved to NVS");
    }
    #endif
}

void saveTempOffset() {
    #ifdef STORAGE_ENABLED
    if(&storage) {
        float offset = tempSensor.getOffset();
        
        // Save to StorageManager
        storage.setTempOffset(offset);
        
        // ✅ FIXED: Use println to avoid crash
        Serial.print("[Temp] ✅ Offset saved to NVS: ");
        Serial.print(offset, 2);
        Serial.println("°C");
        
        // Also update Terminal Tab
        webServer.logSuccess("✅ Temperature offset saved to NVS");
    }
    #endif
}

// ============================================================
// COMPREHENSIVE CALIBRATION LOADING (Called at startup)
// ============================================================
void loadAllCalibrations() {
    #ifdef STORAGE_ENABLED
    if(&storage) {
        Serial.println("\n╔════════════════════════════════════════════════════════════╗");
        Serial.println("║           LOADING ALL CALIBRATIONS FROM NVS               ║");
        Serial.println("╠════════════════════════════════════════════════════════════╣");
        
        // Load pH calibration
        phSensor.loadFromStorage(&storage);
        if(phSensor.getIsCalibrated()) {
            Serial.printf("║ ✅ pH:   CALIBRATED (4.01=%.3fV, 7.00=%.3fV)         ║\n", 
                         phSensor.getCal4V(), phSensor.getCal7V());
            Serial.printf("║          Slope: %.1f%% of ideal                           ║\n", 
                         phSensor.calculateSlope());
        } else {
            Serial.println("║ ⚠️  pH:   NOT CALIBRATED - Using default values            ║");
        }
        
        // Load EC calibration
        ecSensor.loadFromStorage(&storage);
        if(ecSensor.getIsCalibrated()) {
            Serial.printf("║ ✅ EC:   CALIBRATED (1413µS=%.3fV, Factor=%.2f)      ║\n", 
                         ecSensor.getCal1413V(), ecSensor.calculateCalibrationFactor());
        } else {
            Serial.println("║ ⚠️  EC:   NOT CALIBRATED - Using default values            ║");
        }
        
        // Load temperature offset
        float tempOffset = storage.getTempOffset();
        tempSensor.setOffset(tempOffset);
        if(tempOffset != 0.0f) {
            Serial.printf("║ ✅ Temp: OFFSET %.2f°C                                   ║\n", tempOffset);
        } else {
            Serial.println("║ ℹ️  Temp: NO OFFSET                                         ║");
        }
        
        Serial.println("╚════════════════════════════════════════════════════════════╝\n");
    }
    #endif
}

void setup() {
    // ============================================================
    // USB CDC BOOT FIX - CRITICAL FOR ESP32-S3!
    // ============================================================
    // ESP32-S3 uses USB CDC for Serial by default
    // Without this delay, Serial output is lost during boot!
    // This ensures computer/IDE has time to establish CDC connection
    delay(2000);  // ✅ CRITICAL: DO NOT REMOVE!
    
    Serial.begin(115200);
    delay(500);   // ✅ Additional settling time for CDC
    
    // Wait for Serial CDC to be ready (max 3 seconds)
    unsigned long serialStart = millis();
    while (!Serial && (millis() - serialStart < 3000)) {
        delay(10);
    }
    
    Serial.println("\n\n");
    Serial.println("╔════════════════════════════════════════════════════════════╗");
    Serial.println("║                                                            ║");
    Serial.println("║             🌊 WATERNODE V5.0.25-ESPNOW 🌊                     ║");
    Serial.println("║                                                            ║");
    Serial.println("║              ESP32-S3 Hydroponic Controller                ║");
    Serial.println("║              + Automatic pH/EC Dosing System               ║");
    Serial.println("║                                                            ║");
    Serial.println("╚════════════════════════════════════════════════════════════╝");
    Serial.println();
    Serial.println("✅ USB CDC Boot Fix Applied - Serial Ready!");
    Serial.println("✅ Sensor Read Fix Applied - No duplicate reads!");
    Serial.println("✅ AutoDosing System Integrated - V5.0.21!");
    Serial.println();
    
    // Initialize I2C
    Serial.println("[I2C] Initializing I2C bus...");
    Wire.begin(I2C_SDA, I2C_SCL);
    Wire.setClock(100000);  // 100 kHz for reliable ADS1115 communication
    Serial.println("[I2C] I2C initialized at 100 kHz");
    
    // Initialize ADS1115
    Serial.println("[ADS1115] Initializing ADC...");
    if (!ads.begin()) {
        Serial.println("[ADS1115] ❌ FAILED to initialize! Check wiring.");
        Serial.println("[ADS1115] System will continue but sensors won't work!");
    } else {
        Serial.println("[ADS1115] ✅ ADC initialized successfully");
    }
    
    // Initialize DS18B20 temperature sensor
    Serial.println("[DS18B20] Initializing temperature sensor...");
    tempSensors.begin();
    
    int deviceCount = tempSensors.getDeviceCount();
    if (deviceCount == 0) {
        Serial.println("[DS18B20] ⚠️  WARNING: No DS18B20 sensors found!");
        Serial.println("[DS18B20] System will use 25°C fallback temperature");
    } else {
        Serial.printf("[DS18B20] ✅ Found %d sensor(s)\n", deviceCount);
        tempSensors.setResolution(12);  // 12-bit resolution (0.0625°C)
        Serial.println("[DS18B20] Resolution set to 12-bit (0.0625°C)");
    }
    
    // Initialize sensors
    Serial.println("\n[Sensors] Initializing sensor modules...");
    phSensor.begin();
    ecSensor.begin();
    tempSensor.begin();  // ✅ No parameter needed
    floatSensors.begin();
    Serial.println("[Sensors] ✅ All sensor modules initialized");
    
    // Initialize pumps
    Serial.println("\n[Pumps] Initializing pump controller...");
    pumps.begin();
    Serial.println("[Pumps] ✅ 8-channel pump controller ready");
    
    // Initialize controllers
    Serial.println("\n[Controllers] Initializing control systems...");
    // Note: DosingController and PIDController don't have begin() methods
    Serial.println("[Controllers] ✅ Dosing and PID controllers ready");
    
    // ============================================================
    // STORAGE INITIALIZATION (if enabled)
    // ============================================================
    #ifdef STORAGE_ENABLED
    Serial.println("\n[Storage] Initializing persistent storage...");
    if (storage.begin()) {
        Serial.println("[Storage] ✅ NVS storage initialized");
        
        // Load calibrations from NVS
        loadAllCalibrations();
        
        // V5.0.22: Load grow data from storage
        Serial.println("[Storage] Loading grow data...");
        currentDayOfGrow = storage.getDayOfGrow();
        currentBrand = storage.getRecipeBrand();
        Serial.printf("[Storage] ✅ Grow data loaded: Day %d, Brand %d\n", 
                      currentDayOfGrow, static_cast<int>(currentBrand));
        
        // V5.0.23: Load grow start timestamp
        growStartTimestamp = storage.getGrowStartTimestamp();
        if (growStartTimestamp > 0) {
            Serial.printf("[Storage] ✅ Grow start timestamp: %u\n", growStartTimestamp);
        } else {
            Serial.println("[Storage] ℹ️ No grow start timestamp - using manual day count");
        }
        
        // V5.0.22: Load pump flow rates from storage
        Serial.println("[Storage] Loading pump flow rates...");
        for (uint8_t i = 0; i < NUM_PUMPS; i++) {
            float flowRate = storage.getPumpFlowRate(i);
            if (flowRate > 0) {
                pumps.setFlowRate(i, flowRate);
            }
        }
        Serial.println("[Storage] ✅ Pump calibrations loaded");
        
        // Initialize reservoir manager
        Serial.println("\n[Reservoir] Initializing reservoir manager...");
        if (reservoir.begin()) {  // ✅ No parameters needed
            Serial.println("[Reservoir] ✅ Reservoir manager ready");
            Serial.printf("[Reservoir] Max volume: %.1f L\n", reservoir.getMaxVolume());
        } else {
            Serial.println("[Reservoir] ❌ Failed to initialize!");
        }
        
        // Initialize auto-fill controller
        Serial.println("\n[AutoFill] Initializing auto-fill controller...");
        autoFill.begin();  // ✅ No parameters needed
        Serial.println("[AutoFill] ✅ Auto-fill controller ready");
    } else {
        Serial.println("[Storage] ❌ Failed to initialize NVS!");
        Serial.println("[Storage] Calibrations will not persist!");
    }
    #else
    Serial.println("\n[Storage] ⚠️  Storage module DISABLED");
    Serial.println("[Storage] Calibrations will not persist across reboots!");
    #endif
    
    // ============================================================
    // RATIO-BASED DOSING INITIALIZATION
    // ============================================================
    Serial.println("\n[RatioDosing] Initializing ratio-based dosing system...");
    ratioDosing.begin(&reservoir, &pumps, &storage);  // ✅ Correct signature
    ratioDosing.setDayOfGrow(currentDayOfGrow);
    ratioDosing.setBrand(currentBrand);  // ✅ setBrand not selectBrand
    Serial.println("[RatioDosing] ✅ Ratio dosing system ready");
    Serial.printf("[RatioDosing] Brand: %s, Day: %d\n", 
                 currentBrand == RecipeBrand::BIOBIZZ ? "BioBizz" : 
                 currentBrand == RecipeBrand::CANNA ? "CANNA" : "Advanced Nutrients",
                 currentDayOfGrow);
    
    // ============================================================
    // AUTO-DOSING INITIALIZATION (V5.0.21-AUTODOSE)
    // ============================================================
    Serial.println("\n[AutoDosing] Initializing auto-dosing controller...");
    autoDosing.begin(&phSensor, &ecSensor, &tempSensor, &pumps, &ratioDosing);
    Serial.println("[AutoDosing] ✅ Auto-dosing controller ready");
    Serial.println("[AutoDosing] Features: pH/EC correction, Night mode, NVS persistence");
    
    // ============================================================
    // DISPLAY INITIALIZATION (OLED 128x64)
    // ============================================================
    Serial.println("\n[Display] Initializing OLED display...");
    if (displayMgr.begin()) {  // ✅ No parameters needed
        Serial.println("[Display] ✅ OLED display initialized");
        Serial.println("[Display] Pages: HOME | SENSORS | PUMPS | SYSTEM | MENU");
        Serial.println("[Display] Navigation: UP / DOWN / SELECT buttons");
        
        // V5.0.23: Attach sensors to display
        displayMgr.attachSensors(&phSensor, &ecSensor, &tempSensor, 
                                 &floatSensors, &pumps, &wifiManager);
        Serial.println("[Display] ✅ Sensors attached to display");
        
        // Show splash screen
        displayMgr.showSplashScreen(FIRMWARE_VERSION);
        delay(1500);
    } else {
        Serial.println("[Display] ⚠️  Display initialization failed");
        Serial.println("[Display] System will continue without display");
    }
    
    // ============================================================
    // LittleFS INITIALIZATION
    // ============================================================
    Serial.println("\n[LittleFS] Mounting filesystem...");
    if (!LittleFS.begin(true)) {  // format on fail
        Serial.println("[LittleFS] ❌ Failed to mount!");
        Serial.println("[LittleFS] Web dashboard will not work!");
    } else {
        Serial.println("[LittleFS] ✅ Filesystem mounted");
        
        // List files
        File root = LittleFS.open("/");
        if (root) {
            File file = root.openNextFile();
            int count = 0;
            while (file && count < 10) {
                Serial.printf("[LittleFS]   - %s (%d bytes)\n", file.name(), file.size());
                file.close();
                file = root.openNextFile();
                count++;
            }
            root.close();
        }
    }
    
    // ============================================================
    // V5.0.22-HISTORY: SENSOR HISTORY INITIALIZATION
    // ============================================================
    #ifdef STORAGE_ENABLED
    Serial.println("\n[SensorHistory] Initializing...");
    if (sensorHistory.begin()) {
        Serial.printf("[SensorHistory] ✅ Ready - %u entries stored\n", sensorHistory.getEntryCount());
    } else {
        Serial.println("[SensorHistory] ⚠️ Init failed - history disabled");
    }
    
    // V5.0.24: Initialize DosingHistory
    Serial.println("\n[DosingHistory] Initializing...");
    if (dosingHistory.begin()) {
        Serial.printf("[DosingHistory] ✅ Ready - %u entries stored\n", dosingHistory.getEntryCount());
    } else {
        Serial.println("[DosingHistory] ⚠️ Init failed");
    }
    #endif
    
    // ============================================================
    // WIFI & WEB SERVER INITIALIZATION
    // ============================================================
    setupWiFi();
    
    // ============================================================
    // SYSTEM READY
    // ============================================================
    Serial.println("\n╔════════════════════════════════════════════════════════════╗");
    Serial.println("║                    🚀 SYSTEM READY 🚀                      ║");
    Serial.println("╚════════════════════════════════════════════════════════════╝");
    Serial.println();
    Serial.println("Type 'help' for available commands");
    Serial.println();
    
    // Initial sensor read
    Serial.println("[Sensors] Performing initial sensor read...");
    tempSensors.requestTemperatures();
    delay(750);
    data.temperature = tempSensors.getTempCByIndex(0);
    
    if (data.temperature < -100.0 || data.temperature > 80.0) {
        data.temperature = 25.0;
        Serial.println("[Sensors] ⚠️  Temperature sensor not ready, using 25°C");
    } else {
        Serial.printf("[Sensors] ✅ Temperature: %.1f°C\n", data.temperature);
    }
    
    data.phValue = phSensor.read(data.temperature);
    delay(100);
    data.ecValue = ecSensor.read(data.temperature);
    data.tdsValue = data.ecValue * 0.5;
    
    Serial.printf("[Sensors] ✅ pH: %.2f, EC: %.0f µS/cm, TDS: %.0f ppm\n", 
                 data.phValue, data.ecValue, data.tdsValue);
    
    Serial.println("\n✅ WaterNode V5.0.21-AUTODOSE initialization complete!");
    Serial.println("✅ AutoDosing system ready - configure via Dashboard!");
    Serial.println();
}

void loop() {
    unsigned long now = millis();
    
    // ============================================================
    // UPDATE DISPLAY (V5.0.23: FIXED - Software I2C)
    // ============================================================
    // Handles button input, page refresh, and screensaver
    displayMgr.update();
    
    // Update WiFi connection monitoring
    wifiManager.update();
    
    // Handle PWA Dashboard WebServer (if WiFi connected)
    if (wifiManager.isConnected()) {
        webServer.handleClient();
        
        // Send welcome messages once when first client connects
        if (!terminalWelcomeSent && webServer.getClientCount() > 0) {
            webServer.logSuccess(String("🚀 WaterNode " + String(FIRMWARE_VERSION) + " initialized!").c_str());
            webServer.logInfo("System ready for operation");
            webServer.logInfo(String("Firmware: " + String(FIRMWARE_VERSION)).c_str());
            webServer.logDebug(String("Free heap: " + String(ESP.getFreeHeap()) + " bytes").c_str());
            webServer.logInfo(String("Dashboard: http://" + wifiManager.getIP().toString()).c_str());
            webServer.logSuccess("💻 Terminal tab ready for live debugging!");
            webServer.logInfo("✅ AutoDosing + NTP Time Sync active!");
            if (ntpSynced) {
                struct tm timeinfo;
                if (getLocalTime(&timeinfo)) {
                    char timeBuf[32];
                    strftime(timeBuf, sizeof(timeBuf), "%d.%m.%Y %H:%M", &timeinfo);
                    webServer.logSuccess(String("🕐 NTP synced: " + String(timeBuf)).c_str());
                }
            }
            terminalWelcomeSent = true;
        }
        
        // Broadcast sensor data to all WebSocket clients (every 2 seconds)
        static unsigned long lastWSBroadcast = 0;
        if (now - lastWSBroadcast >= 2000) {
            webServer.broadcastSensorData();
            lastWSBroadcast = now;
        }
    }
    
    // Handle config web server (if running in AP mode)
    if (configServer.isRunning()) {
        configServer.handleClient();
    }
    
    // Update pump controller
    if (now - lastPumpUpdate >= PUMP_UPDATE_INTERVAL) {
        pumps.update();
        lastPumpUpdate = now;
    }
    
    // Update ratio dosing state machine
    ratioDosing.update();
    
    // Update auto-dosing controller (V5.0.21-AUTODOSE)
    autoDosing.update();
    
    // V5.0.25: Process ESP-NOW (UmweltNode environmental data)
    espNowHandler.loop();
    
    // ============================================================
    // ✅ SENSOR READING - CENTRALIZED (V5.0.18 FIX)
    // ============================================================
    // ALL modules (WebSocket, API, Display) now read from this
    // cached data structure. No duplicate sensor.read() calls!
    // This fixes the "pH stuck at 5.99" bug.
    // ============================================================
    if (now - lastSensorRead >= SENSOR_READ_INTERVAL) {
        // Read temperature first (needed for EC compensation)
        tempSensors.requestTemperatures();
        delay(750);  // ✅ Wait for DS18B20 conversion (12-bit = 750ms max)
        data.temperature = tempSensors.getTempCByIndex(0);
        
        // ============================================================
        // TEMPERATURE FALLBACK - CRITICAL FIX!
        // ============================================================
        // DS18B20 returns -127.0 when disconnected
        // DS18B20 returns 85.0 when conversion not ready (power-on default)
        // Use fallback temperature for EC compensation
        if (data.temperature < -100.0 || data.temperature > 80.0) {
            data.temperature = 25.0;  // Room temperature fallback
            // Only log error once per minute to avoid spam
            static unsigned long lastTempError = 0;
            if (now - lastTempError >= 60000) {
                if (data.temperature > 80.0) {
                    Serial.printf("[TempSensor] WARNING: Invalid reading %.1f°C (sensor error) - using 25°C fallback\n", data.temperature);
                    webServer.logWarning("⚠️ Temperature sensor error (85°C = not ready) - using 25°C fallback");
                } else {
                    Serial.println("[TempSensor] WARNING: Sensor disconnected - using 25°C fallback");
                    webServer.logWarning("⚠️ Temperature sensor disconnected - using 25°C fallback");
                }
                lastTempError = now;
            }
        }
        // ============================================================
        
        // ✅ ANTI-INTERFERENCE: Sequential sensor reading with delays
        
        // Read pH first (most sensitive to interference)
        data.phValue = phSensor.read(data.temperature);
        data.phVoltage = 0.0;
        
        // ✅ CRITICAL: Wait 100ms for pH measurement to settle
        delay(100);
        
        // Read EC/TDS (temperature compensated with valid temp)
        data.ecValue = ecSensor.read(data.temperature);
        data.ecVoltage = 0.0;
        data.tdsValue = data.ecValue * 0.5;
        
        // ✅ CRITICAL: Wait 100ms for EC measurement to settle
        delay(100);
        
        floatSensors.update();
        
        // ✅ V5.0.22: Sensor Warmup - ALWAYS use safe defaults during first readings
        // ADS1115 needs time to stabilize, first readings are often garbage
        if (sensorWarmupCount < SENSOR_WARMUP_READINGS) {
            sensorWarmupCount++;
            
            // During warmup: ALWAYS use safe defaults, ignore actual readings
            // This prevents pH 1.14, pH 3.44, etc. from being displayed/logged
            data.phValue = 7.0;      // Neutral pH
            data.ecValue = 500.0;    // Safe EC
            data.tdsValue = 250.0;   // Safe TDS
            
            Serial.printf("[Sensors] 🔄 Warmup %d/%d - Using safe defaults (pH=7.0, EC=500)\n", 
                          sensorWarmupCount, SENSOR_WARMUP_READINGS);
            
            if (sensorWarmupCount == SENSOR_WARMUP_READINGS) {
                Serial.println("[Sensors] ✅ Warmup complete - Real readings now active");
                webServer.logSuccess("✅ Sensor warmup complete - Readings valid");
            }
        }
        
        data.timestamp = millis();
        lastSensorRead = now;
    }
    
    #ifdef STORAGE_ENABLED
    // Update reservoir
    reservoir.update(floatSensors.getLevel());
    
    // Update auto-fill
    autoFill.update();
    
    // V5.0.22-HISTORY: Record sensor values to history
    if (sensorHistory.isInitialized()) {
        sensorHistory.recordIfDue(data.phValue, data.ecValue, data.temperature);
    }
    #endif
    
    // V5.0.22: Update SinricPro (Alexa/Google)
    #ifdef SINRICPRO_ENABLED
    SinricPro.handle();
    updateSinricProSensors(data.phValue, data.ecValue, data.temperature);
    #endif
    
    // Periodic dosing check
    if (now - lastDosingCheck >= 300000) {  // Every 5 minutes
        checkAndExecuteDosing();
        lastDosingCheck = now;
    }
    
    // ============================================================
    // V5.0.23: MEMORY MONITORING - PREVENT CRASH
    // ============================================================
    if (now - lastHeapCheck >= 60000) {  // Every minute
        uint32_t freeHeap = ESP.getFreeHeap();
        uint32_t minFreeHeap = ESP.getMinFreeHeap();
        
        // Log to terminal every 5 minutes
        static uint8_t heapLogCounter = 0;
        heapLogCounter++;
        if (heapLogCounter >= 5) {
            char buf[80];
            snprintf(buf, sizeof(buf), "[Memory] Free: %u KB, Min: %u KB", freeHeap/1024, minFreeHeap/1024);
            webServer.logDebug(buf);
            heapLogCounter = 0;
        }
        
        // WARNING at 50KB
        if (freeHeap < 50000) {
            Serial.printf("[Memory] ⚠️ WARNING: Low heap: %u bytes\n", freeHeap);
            webServer.logWarning("⚠️ Low memory! Consider reboot.");
        }
        
        // CRITICAL at 30KB - auto restart
        if (freeHeap < 30000) {
            Serial.println("[Memory] 🚨 CRITICAL: Heap exhausted - RESTARTING!");
            webServer.logError("🚨 Memory critical - Auto-restart in 5s...");
            delay(5000);
            ESP.restart();
        }
        
        lastHeapCheck = now;
    }
    
    // ============================================================
    // ✅ V5.0.22: WIFI WATCHDOG - PREVENT FROZEN WEBIF
    // ============================================================
    // Auto-reboot if WiFi disconnected for too long (5 minutes)
    static unsigned long lastWiFiCheck = 0;
    static uint8_t wifiFailCount = 0;
    
    if (now - lastWiFiCheck >= 30000) {  // Check every 30 seconds
        lastWiFiCheck = now;
        
        if (wifiManager.isConnected()) {
            wifiFailCount = 0;  // Reset counter on success
        } else {
            wifiFailCount++;
            Serial.printf("[WiFi] ⚠️ Disconnected! Fail count: %d/10\n", wifiFailCount);
            webServer.logWarning(String("WiFi disconnected - attempt " + String(wifiFailCount) + "/10").c_str());
            
            if (wifiFailCount <= 5) {
                // Try to reconnect
                Serial.println("[WiFi] 🔄 Attempting reconnect...");
                wifiManager.reconnect();
            } else if (wifiFailCount >= 10) {
                // 5 minutes without WiFi - reboot
                Serial.println("[WiFi] ❌ Too many failures - REBOOTING!");
                webServer.logError("🚨 WiFi failed for 5 minutes - Auto-restart!");
                delay(2000);
                ESP.restart();
            }
        }
    }
    
    // ============================================================
    // V5.0.23: AUTOMATIC GROW DAY UPDATE (ONCE PER HOUR)
    // ============================================================
    if (now - lastGrowDayCheck >= 3600000) {  // Every hour
        if (ntpSynced && growStartTimestamp > 0) {
            time_t nowTime = time(nullptr);
            uint32_t daysSinceStart = (nowTime - growStartTimestamp) / 86400;
            uint16_t newDay = daysSinceStart + 1;
            
            if (newDay != currentDayOfGrow) {
                currentDayOfGrow = newDay;
                #ifdef STORAGE_ENABLED
                storage.setDayOfGrow(currentDayOfGrow);
                #endif
                
                char buf[64];
                snprintf(buf, sizeof(buf), "🌱 Grow Day updated: Day %d", currentDayOfGrow);
                Serial.println(buf);
                webServer.logSuccess(buf);
            }
        }
        lastGrowDayCheck = now;
    }
    
    // ============================================================
    // V5.0.23: SCHEDULED REBOOT (EVERY 7 DAYS AT 3:00 AM)
    // ============================================================
    static bool rebootScheduled = false;
    if (ntpSynced && !rebootScheduled) {
        struct tm timeinfo;
        if (getLocalTime(&timeinfo)) {
            // Check if it's 3:00 AM and uptime > 6 days
            if (timeinfo.tm_hour == 3 && timeinfo.tm_min == 0 && 
                (millis() > 518400000)) {  // 6 days in ms
                rebootScheduled = true;
                Serial.println("[System] 🔄 Scheduled weekly maintenance reboot...");
                webServer.logInfo("🔄 Weekly maintenance reboot in 60 seconds...");
                delay(60000);
                ESP.restart();
            }
        }
    }
    
    // Periodic status print
    if (now - lastStatusPrint >= 30000) {  // Every 30 seconds
        printDashboard();
        lastStatusPrint = now;
    }
    
    // Handle serial commands
    handleSerialCommands();
}

void checkAndExecuteDosing() {
    if (ratioDosing.isDosingActive()) {
        Serial.println("[Dosing] Already active, skipping check");
        return;
    }
    
    if (useRatioDosing) {
        // Calculate doses based on current EC
        float currentEC = data.ecValue / 1000.0;  // Convert µS to mS
        float currentPH = data.phValue;
        
        ratioDosing.calculateDoses(currentEC, currentPH);
        
        // Check if dosing is needed
        float targetEC = ratioDosing.getTargetEC();
        if (currentEC < targetEC - 0.1) {  // 0.1 mS/cm threshold
            Serial.println("[Dosing] EC below target, executing ratio dosing...");
            
            // NEW: Log to Terminal Tab! 🖥️
            char buffer[128];
            snprintf(buffer, sizeof(buffer), 
                "🧪 Starting dosing cycle (EC: %.2f → %.2f)", 
                currentEC, targetEC);
            webServer.logInfo(buffer);
            
            ratioDosing.executeDosing();
        } else {
            Serial.println("[Dosing] EC at target, no dosing needed");
            
            // NEW: Log to Terminal Tab! 🖥️
            char buffer[128];
            snprintf(buffer, sizeof(buffer), 
                "✅ EC optimal: %.2f mS/cm (target: %.2f)", 
                currentEC, targetEC);
            webServer.logInfo(buffer);
        }
    } else {
        // Traditional dosing (if implemented)
        Serial.println("[Dosing] Traditional mode - not implemented");
    }
}

void printDashboard() {
    Serial.println("\n╔═════════════════════════════════════════╗");
    Serial.println("║        🌊 WATERNODE STATUS 🌊          ║");
    Serial.println("╠═════════════════════════════════════════╣");
    
    // Sensor readings
    Serial.printf("│ pH:   %.2f                            │\n", data.phValue);
    Serial.printf("│ EC:   %.0f µS/cm (%.0f ppm)          │\n", 
        data.ecValue, data.tdsValue);
    Serial.printf("│ Temp: %.1f°C                         │\n", data.temperature);
    
    Serial.println("├─────────────────────────────────────────┤");
    
    // Float sensors
    Serial.print("│ Level: ");
    FloatState level = floatSensors.getLevel();
    switch(level) {
        case FLOAT_EMPTY:
            Serial.print("EMPTY  ");
            break;
        case FLOAT_LOW:
            Serial.print("LOW    ");
            break;
        case FLOAT_MEDIUM:
            Serial.print("MEDIUM ");
            break;
        case FLOAT_HIGH:
            Serial.print("HIGH   ");
            break;
    }
    
    #ifdef STORAGE_ENABLED
    Serial.printf("(%.1fL / %.1fL)", 
        reservoir.getCurrentVolume(), 
        reservoir.getMaxVolume());
    #endif
    
    // Pad to fit box width
    int padding = 24;
    #ifdef STORAGE_ENABLED
    padding = 10;
    #endif
    
    for(int i = 0; i < padding; i++) {
        Serial.print(" ");
    }
    Serial.println("│");
    
    Serial.println("├─────────────────────────────────────────┤");
    
    // Pump status
    Serial.print("│ Pumps: ");
    int activePumps = 0;
    for (int i = 0; i < 8; i++) {
        if (pumps.isPumpRunning(i)) {
            activePumps++;
        }
    }
    
    if (activePumps > 0) {
        Serial.printf("%d ACTIVE                        │\n", activePumps);
    } else {
        Serial.println("IDLE                            │");
    }
    Serial.println("                 │");
    
    Serial.printf("│ Day %d - ", currentDayOfGrow);
    switch(ratioDosing.getPhase()) {
        case RecipePhase::SEEDLING:
            Serial.print("Seedling  ");
            break;
        case RecipePhase::VEGETATIVE:
            Serial.print("Vegetative");
            break;
        case RecipePhase::EARLY_BLOOM:
            Serial.print("Early Bloom");
            break;
        case RecipePhase::MID_BLOOM:
            Serial.print("Mid Bloom ");
            break;
        case RecipePhase::LATE_BLOOM:
            Serial.print("Late Bloom");
            break;
    }
    Serial.println("                   │");
    
    Serial.printf("│ Target EC: %.2f                       │\n", ratioDosing.getTargetEC());
    Serial.print("│ Dosing: ");
    Serial.print(ratioDosing.isDosingActive() ? "ACTIVE " : "IDLE   ");
    Serial.println("                        │");
    
    Serial.println("├─────────────────────────────────────────┤");
    Serial.printf("│ Targets:                                │\n");
    Serial.printf("│   pH:  %.1f ±%.1f                      │\n", 
        recipes.getPHTarget(), PH_TOLERANCE_DEFAULT);
    Serial.printf("│   EC:  %.1f ±%.1f mS/cm              │\n", 
        ratioDosing.getTargetEC(), 0.1);
    Serial.println("├─────────────────────────────────────────┤");
    
    // WiFi status
    Serial.print("│ WiFi: ");
    if (wifiManager.isConnected()) {
        Serial.printf("%-34s│\n", wifiManager.getSSID());
        Serial.printf("│   IP: %-34s│\n", wifiManager.getIP().toString().c_str());
        Serial.printf("│   RSSI: %d dBm (%-20s) │\n", 
            wifiManager.getRSSI(), wifiManager.getSignalQuality());
    } else if (wifiManager.isAPMode()) {
        Serial.println("AP Mode (WaterNode_Config)       │");
        Serial.printf("│   IP: %-34s│\n", "192.168.4.1");
    } else {
        Serial.println("Disconnected                     │");
    }
    
    Serial.println("└─────────────────────────────────────────┘");
    Serial.printf("Uptime: %lu s | Free Heap: %d KB\n\n", 
        millis()/1000, ESP.getFreeHeap()/1024);
}

void handleSerialCommands() {
    if (!Serial.available()) return;
    
    String command = Serial.readStringUntil('\n');
    command.trim();
    command.toLowerCase();
    
    if (command == "help") {
        printHelp();
    }
    else if (command == "status") {
        printDashboard();
    }
    else if (command == "cal status") {
        // NEW: Show calibration status
        Serial.println("\n===== CALIBRATION STATUS =====");
        
        if(phSensor.getIsCalibrated()) {
            Serial.printf("pH:   ✅ CAL (4.01=%.3fV, 7.00=%.3fV, Slope=%.1f%%)\n", 
                         phSensor.getCal4V(), phSensor.getCal7V(), 
                         phSensor.calculateSlope());
        } else {
            Serial.println("pH:   ❌ NOT CALIBRATED");
        }
        
        if(ecSensor.getIsCalibrated()) {
            Serial.printf("EC:   ✅ CAL (1413=%.3fV, Factor=%.2f)\n", 
                         ecSensor.getCal1413V(), 
                         ecSensor.calculateCalibrationFactor());
        } else {
            Serial.println("EC:   ❌ NOT CALIBRATED");
        }
        
        float offset = tempSensor.getOffset();
        if(offset != 0.0f) {
            Serial.printf("Temp: ✅ OFFSET %.2f°C\n", offset);
        } else {
            Serial.println("Temp: ℹ️  NO OFFSET");
        }
        
        Serial.println("==============================\n");
    }
    else if (command == "ec debug") {
        Serial.println("\n========== EC STORAGE DEBUG TEST ==========");
        
        // 1. Zeige aktuellen Status
        Serial.println("1. CURRENT STATUS:");
        Serial.printf("   EC Calibrated: %s\n", ecSensor.getIsCalibrated() ? "YES" : "NO");
        Serial.printf("   EC Cal1413V: %.3f V\n", ecSensor.getCal1413V());
        
        // 2. Teste direkten NVS Zugriff
        Serial.println("\n2. DIRECT NVS TEST:");
        Preferences testPrefs;
        
        // Schreibe Test-Wert
        testPrefs.begin("waternode", false);
        testPrefs.putFloat("test_ec", 1.234f);
        testPrefs.end();
        Serial.println("   Written test_ec = 1.234");
        
        // Lese Test-Wert zurück
        testPrefs.begin("waternode", true);
        float testVal = testPrefs.getFloat("test_ec", 0.0f);
        testPrefs.end();
        Serial.printf("   Read back test_ec = %.3f\n", testVal);
        
        // 3. Manuell EC kalibrieren und speichern
        Serial.println("\n3. MANUAL CALIBRATION:");
        float currentVoltage = ecSensor.getRawVoltage();  // Aktueller Sensor-Wert
        Serial.printf("   Current sensor voltage: %.3f V\n", currentVoltage);
        
        // Setze Kalibrierung im Sensor
        ecSensor.calibrateSinglePoint(currentVoltage, 25.0f);
        Serial.printf("   Set calibration: %.3f V\n", ecSensor.getCal1413V());
        
        // Speichere direkt mit Preferences
        testPrefs.begin("waternode", false);
        testPrefs.putFloat("ec_lowPt", currentVoltage);
        testPrefs.putFloat("ec_lowVal", 1413.0f);
        testPrefs.putFloat("ec_highPt", currentVoltage);
        testPrefs.putFloat("ec_highVal", 1413.0f);
        testPrefs.putBool("ec_cal", true);
        testPrefs.end();
        Serial.println("   Saved to NVS directly");
        
        // 4. Lese zurück
        Serial.println("\n4. READ BACK FROM NVS:");
        testPrefs.begin("waternode", true);
        float readLowPt = testPrefs.getFloat("ec_lowPt", 0.0f);
        float readLowVal = testPrefs.getFloat("ec_lowVal", 0.0f);
        bool readCal = testPrefs.getBool("ec_cal", false);
        testPrefs.end();
        
        Serial.printf("   ec_lowPt: %.3f V\n", readLowPt);
        Serial.printf("   ec_lowVal: %.1f µS/cm\n", readLowVal);
        Serial.printf("   ec_cal: %s\n", readCal ? "TRUE" : "FALSE");
        
        // 5. Lade in Sensor
        Serial.println("\n5. RELOAD INTO SENSOR:");
        ecSensor.loadFromStorage(&storage);
        Serial.printf("   After reload - Calibrated: %s\n", 
                     ecSensor.getIsCalibrated() ? "YES" : "NO");
        Serial.printf("   After reload - Cal1413V: %.3f V\n", 
                     ecSensor.getCal1413V());
        
        // 6. Test EC Messung
        Serial.println("\n6. TEST EC MEASUREMENT:");
        float ec = ecSensor.read(25.0f);
        Serial.printf("   EC Reading: %.0f µS/cm\n", ec);
        
        Serial.println("==========================================\n");
    }
    else if (command == "ec reset") {
        Serial.println("\n========== EC CALIBRATION RESET ==========");
        
        // Reset im Storage
        #ifdef STORAGE_ENABLED
        storage.resetECCalibration();
        #endif
        
        // Reset im Sensor (setze auf unkalibriert)
        ecSensor.calibrate(0.0f, 0.0f);  // 0V = unkalibriert
        
        Serial.println("EC calibration reset complete!");
        Serial.printf("Calibrated: %s\n", ecSensor.getIsCalibrated() ? "YES" : "NO");
        Serial.println("==========================================\n");
    }
    else if (command == "ratio") {
        ratioDosing.printStatus();
    }
    else if (command == "sensors") {
        Serial.println("\n========== SENSOR DEBUG ==========");
        
        // Raw ADC readings
        int16_t phRaw = ads.readADC_SingleEnded(0);  // pH Channel
        int16_t ecRaw = ads.readADC_SingleEnded(1);  // EC Channel
        
        float phVoltage = ads.computeVolts(phRaw);
        float ecVoltage = ads.computeVolts(ecRaw);
        
        // ✅ FIXED: Read temperature first for pH calculation
        float temp = tempSensor.read();
        
        Serial.printf("pH Sensor:\n");
        Serial.printf("  Raw ADC:  %d\n", phRaw);
        Serial.printf("  Voltage:  %.3f V (%.1f mV)\n", phVoltage, phVoltage * 1000.0f);
        Serial.printf("  pH:       %.2f (with compensation)\n", phSensor.read(temp));
        Serial.printf("  Calibrated: %s\n", phSensor.getIsCalibrated() ? "YES" : "NO");
        
        Serial.printf("\nEC Sensor:\n");
        Serial.printf("  Raw ADC:  %d\n", ecRaw);
        Serial.printf("  Voltage:  %.3f V (%.1f mV)\n", ecVoltage, ecVoltage * 1000.0f);
        Serial.printf("  EC:       %.0f µS/cm\n", ecSensor.read(temp));
        Serial.printf("  TDS:      %.0f ppm\n", ecSensor.read(temp) * 0.5);
        Serial.printf("  Calibrated: %s\n", ecSensor.getIsCalibrated() ? "YES" : "NO");
        
        Serial.printf("\nTemperature:\n");
        Serial.printf("  Value:    %.1f°C\n", temp);
        Serial.printf("  Offset:   %.2f°C\n", tempSensor.getOffset());
        
        Serial.println("==================================\n");
    }
    else if (command == "doses") {
        float currentEC = data.ecValue / 1000.0;
        float currentPH = data.phValue;
        
        ratioDosing.calculateDoses(currentEC, currentPH);
        ratioDosing.printDoses();
    }
    else if (command == "dose now") {
        Serial.println("Executing dosing cycle NOW...");
        checkAndExecuteDosing();
    }
    else if (command.startsWith("day ")) {
        int day = command.substring(4).toInt();
        if (day >= 1 && day <= 100) {
            currentDayOfGrow = day;
            ratioDosing.setDayOfGrow(day);
            Serial.printf("Day of grow set to: %d\n", day);
            Serial.printf("Phase: ");
            switch(ratioDosing.getPhase()) {
                case RecipePhase::SEEDLING:
                    Serial.println("Seedling");
                    break;
                case RecipePhase::VEGETATIVE:
                    Serial.println("Vegetative");
                    break;
                case RecipePhase::EARLY_BLOOM:
                    Serial.println("Early Bloom");
                    break;
                case RecipePhase::MID_BLOOM:
                    Serial.println("Mid Bloom");
                    break;
                case RecipePhase::LATE_BLOOM:
                    Serial.println("Late Bloom");
                    break;
            }
        } else {
            Serial.println("Invalid day (must be 1-100)");
        }
    }
    else if (command.startsWith("brand ")) {
        String brand = command.substring(6);
        if (brand == "biobizz") {
            currentBrand = RecipeBrand::BIOBIZZ;
            ratioDosing.setBrand(currentBrand);  // ✅ Fixed
            Serial.println("Brand set to: BioBizz");
        } else if (brand == "advanced") {
            currentBrand = RecipeBrand::ADVANCED_NUTRIENTS;
            ratioDosing.setBrand(currentBrand);  // ✅ Fixed
            Serial.println("Brand set to: Advanced Nutrients");
        } else if (brand == "canna") {
            currentBrand = RecipeBrand::CANNA;
            ratioDosing.setBrand(currentBrand);  // ✅ Fixed
            Serial.println("Brand set to: CANNA");
        } else {
            Serial.println("Unknown brand (biobizz/advanced/canna)");
        }
    }
    else if (command.startsWith("strength ")) {
        // ⚠️  RatioBasedDosing doesn't have setStrength() method
        Serial.println("⚠️  Strength adjustment not available in current version");
        Serial.println("Use 'brand' command to select nutrient brand instead");
    }
    else if (command == "mode") {
        useRatioDosing = !useRatioDosing;
        Serial.printf("Dosing mode: %s\n", useRatioDosing ? "RATIO" : "TRADITIONAL");
    }
    else if (command == "stop") {
        Serial.println("EMERGENCY STOP - Stopping all pumps!");
        pumps.stopAll();  // ✅ Fixed: stopAll() not emergencyStop()
    }
    
    #ifdef STORAGE_ENABLED
    else if (command == "reservoir") {
        Serial.println("\n========== RESERVOIR STATUS ==========");
        Serial.printf("Current Volume: %.1f L\n", reservoir.getCurrentVolume());
        Serial.printf("Max Volume:     %.1f L\n", reservoir.getMaxVolume());
        Serial.printf("Level:          ");
        // ✅ Use float sensors directly instead of ReservoirLevel
        FloatState level = floatSensors.getLevel();
        switch(level) {
            case FLOAT_EMPTY:
                Serial.println("EMPTY");
                break;
            case FLOAT_LOW:
                Serial.println("LOW");
                break;
            case FLOAT_MEDIUM:
                Serial.println("MEDIUM");
                break;
            case FLOAT_HIGH:
                Serial.println("HIGH/FULL");
                break;
        }
        Serial.printf("Consumption:    %.2f L/day\n", reservoir.getConsumptionRate());
        Serial.println("======================================\n");
    }
    else if (command == "fill") {
        Serial.println("Starting manual fill...");
        autoFill.startRefill();  // ✅ Fixed: startRefill() not startManualFill()
    }
    else if (command.startsWith("volume ")) {
        float vol = command.substring(7).toFloat();
        if (vol >= 10.0 && vol <= 500.0) {
            reservoir.setMaxVolume(vol);
            storage.setReservoirVolume(vol);  // ✅ Fixed: setReservoirVolume() not setReservoirMaxVolume()
            Serial.printf("Reservoir max volume set to: %.1f L\n", vol);
        } else {
            Serial.println("Invalid volume (must be 10-500 L)");
        }
    }
    #endif
    
    // WiFi commands
    else if (command == "wifi") {
        wifiManager.printStatus();
    }
    else if (command == "wifi list") {
        wifiManager.printNetworkList();
    }
    else if (command == "wifi scan") {
        Serial.println("Scanning for WiFi networks...");
        int n = WiFi.scanNetworks();
        Serial.printf("Found %d networks:\n", n);
        for (int i = 0; i < n; i++) {
            Serial.printf("  %d: %s (%d dBm) %s\n", 
                i + 1, 
                WiFi.SSID(i).c_str(), 
                WiFi.RSSI(i),
                WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "Open" : "Encrypted");
        }
    }
    else if (command == "wifi reconnect") {
        Serial.println("Reconnecting to WiFi...");
        wifiManager.reconnect();
    }
    else if (command == "wifi ap") {
        Serial.println("Starting AP mode with config portal...");
        
        // Stop WebServerPWA if running
        if (webServer.isRunning()) {
            Serial.println("Stopping PWA Dashboard...");
            webServer.stop();
            delay(100);
        }
        
        // Start AP mode
        if (wifiManager.startAPMode()) {
            Serial.println("✅ AP Mode started!");
            Serial.println("SSID: WaterNode_Config");
            Serial.println("Password: waternode123");
            Serial.println("IP: 192.168.4.1");
            
            // Start config portal
            if (!configServer.isRunning()) {
                configServer.begin(8080);  // ✅ Port 8080 instead of 80!
                Serial.println("Configuration portal started at http://192.168.4.1:8080");
            }
        } else {
            Serial.println("❌ Failed to start AP mode!");
        }
    }
    else {
        Serial.println("Unknown command. Type 'help' for commands");
    }
}

void printHelp() {
    Serial.println("\n========== Command Help ==========");
    Serial.println("status      - Show system status");
    Serial.println("cal status  - Show calibration status");
    Serial.println("sensors     - Show raw sensor readings (DEBUG)");
    Serial.println("ratio       - Show ratio dosing status");
    Serial.println("doses       - Calculate current doses");
    Serial.println("dose now    - Force dosing check");
    Serial.println("day [n]     - Set day of grow (1-100)");
    Serial.println("brand [x]   - Set brand (biobizz/advanced/canna)");
    Serial.println("strength [x]- Set strength (light/normal/aggressive)");
    Serial.println("mode        - Toggle ratio/traditional dosing");
    Serial.println("stop        - Emergency stop all");
    
    #ifdef STORAGE_ENABLED
    Serial.println("\nStorage-enabled commands:");
    Serial.println("reservoir   - Show reservoir status");
    Serial.println("fill        - Start manual fill");
    Serial.println("volume [n]  - Set reservoir volume (10-500 L)");
    #endif
    
    Serial.println("\nWiFi commands:");
    Serial.println("wifi        - Show WiFi status");
    Serial.println("wifi list   - List configured networks");
    Serial.println("wifi scan   - Scan for available networks");
    Serial.println("wifi reconnect - Reconnect to WiFi");
    Serial.println("wifi ap     - Start AP mode with config portal");
    
    Serial.println("\nCurrent settings:");
    Serial.print("  Day: "); Serial.println(currentDayOfGrow);
    Serial.print("  Mode: "); Serial.println(useRatioDosing ? "Ratio" : "Traditional");
    Serial.print("  Brand: ");
    switch(currentBrand) {
        case RecipeBrand::BIOBIZZ:
            Serial.println("BioBizz");
            break;
        case RecipeBrand::ADVANCED_NUTRIENTS:
            Serial.println("Advanced Nutrients");
            break;
        case RecipeBrand::CANNA:
            Serial.println("CANNA");
            break;
        default:
            Serial.println("Unknown");
    }
    Serial.println("==================================\n");
}

void setupWiFi() {
    Serial.println("\n========================================");
    Serial.println("  WiFi Manager Initialization");
    Serial.println("========================================\n");
    
    // Initialize WiFi Manager
    if (!wifiManager.begin()) {
        Serial.println("[ERROR] WiFi Manager initialization failed!");
        return;
    }
    
    // ============================================================
    // SCENARIO 1: NO NETWORKS CONFIGURED → START AP MODE
    // ============================================================
    if (!wifiManager.hasConfiguredNetworks()) {
        Serial.println("⚠️  No WiFi networks configured!");
        Serial.println("Starting AP mode with configuration portal...\n");
        
        // Make sure WebServerPWA is stopped
        if (webServer.isRunning()) {
            Serial.println("[WebServerPWA] Stopping (AP mode starting)...");
            webServer.stop();
            delay(100);
        }
        
        // Start AP mode
        if (wifiManager.startAPMode()) {
            Serial.println("✅ Access Point Active!");
            Serial.println("\n┌─────────────────────────────────────────┐");
            Serial.println("│  Connect to configure WiFi:             │");
            Serial.println("├─────────────────────────────────────────┤");
            Serial.println("│  SSID:     WaterNode_Config             │");
            Serial.println("│  Password: waternode123                 │");
            Serial.println("│  URL:      http://192.168.4.1           │");
            Serial.println("└─────────────────────────────────────────┘\n");
            
            // Start ConfigWebServer on Port 80 (AP Mode only!)
            if (configServer.begin(80)) {
                Serial.println("📱 Configuration Portal started!");
                Serial.println("   URL: http://192.168.4.1");
                Serial.println("   ConfigWebServer running on port 80\n");
            }
        } else {
            Serial.println("[ERROR] Failed to start AP mode!");
        }
        
        Serial.println("========================================\n");
        return;  // Stay in AP mode
    }
    
    // ============================================================
    // SCENARIO 2: NETWORKS CONFIGURED → TRY TO CONNECT
    // ============================================================
    Serial.println("Found configured networks, attempting connection...\n");
    
    // Print configured networks
    wifiManager.printNetworkList();
    
    // Make sure ConfigWebServer is stopped before attempting connection
    if (configServer.isRunning()) {
        Serial.println("[ConfigWebServer] Stopping (attempting WiFi connect)...");
        configServer.stop();
        delay(100);
    }
    
    // Connect to WiFi (will try all networks in priority order)
    Serial.println("Connecting to WiFi...");
    if (wifiManager.connect(20000)) {  // 20 second timeout
        
        // ============================================================
        // CONNECTION SUCCESSFUL → START WebServerPWA
        // ============================================================
        Serial.println("\n✅ WiFi connected successfully!");
        wifiManager.printStatus();
        
        // ============================================================
        // V5.0.23: NTP TIME SYNCHRONIZATION
        // ============================================================
        Serial.println("\n[NTP] Synchronizing time...");
        configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
        
        // Wait for time sync (max 5 seconds)
        struct tm timeinfo;
        int ntpRetries = 0;
        while (!getLocalTime(&timeinfo) && ntpRetries < 10) {
            delay(500);
            ntpRetries++;
        }
        
        if (ntpRetries < 10) {
            ntpSynced = true;
            char timeStr[64];
            strftime(timeStr, sizeof(timeStr), "%d.%m.%Y %H:%M:%S", &timeinfo);
            Serial.printf("[NTP] ✅ Time synced: %s\n", timeStr);
            
            // V5.0.24: Set time reference for history systems
            time_t now = time(nullptr);
            #ifdef STORAGE_ENABLED
            sensorHistory.setTimeReference(now);
            dosingHistory.setTimeReference(now);
            Serial.println("[NTP] ✅ Time reference set for history systems");
            #endif
            
            // Calculate grow day from start timestamp
            if (growStartTimestamp > 0) {
                uint32_t daysSinceStart = (now - growStartTimestamp) / 86400;
                currentDayOfGrow = daysSinceStart + 1;  // Day 1 = start day
                Serial.printf("[NTP] ✅ Calculated grow day: %d\n", currentDayOfGrow);
            }
        } else {
            Serial.println("[NTP] ⚠️ Time sync failed - using stored grow day");
        }
        
        // CRITICAL: Make absolutely sure ConfigWebServer is stopped!
        if (configServer.isRunning()) {
            Serial.println("[ConfigWebServer] ⚠️  Still running! Forcing stop...");
            configServer.stop();
            delay(200);  // Give it time to fully stop
            Serial.println("[ConfigWebServer] ✅ Stopped");
        }
        
        // Start PWA Dashboard WebServer on Port 80
        Serial.println("\n[WebServerPWA] Starting PWA Dashboard...");
        
        // ✅ FIX: Attach sensors to WebServer (CRITICAL for calibration!)
        webServer.attachSensors(&phSensor, &ecSensor, &tempSensor, &floatSensors);
        delay(100);  // ✅ Give Serial time to flush
        Serial.println("[WebServerPWA] ✅ Sensors attached to web server");
        delay(50);
        
        // ✅ RE-ENABLED: All modules attached (Safe - no Serial.printf bugs)
        webServer.attachPumps(&pumps);
        webServer.attachDosing(&ratioDosing);
        webServer.attachAutoDosing(&autoDosing);  // V5.0.21-AUTODOSE
        webServer.attachWiFi(&wifiManager);
        delay(50);
        
        // CRITICAL: Always attach storage - calibration persistence depends on it!
        #ifdef STORAGE_ENABLED
        webServer.attachStorage(&storage);
        webServer.attachReservoir(&reservoir);
        webServer.attachAutoFill(&autoFill);
        webServer.attachSensorHistory(&sensorHistory);  // V5.0.22-HISTORY
        webServer.attachDosingHistory(&dosingHistory);  // V5.0.24-EXPORT
        #endif
        
        delay(100);  // ✅ Give Serial time to flush
        Serial.println("[WebServerPWA] ✅ All modules attached");
        Serial.flush();  // ✅ Force flush
        delay(100);
        
        if (webServer.begin()) {
            Serial.println("[WebServerPWA] ✅ Dashboard started successfully!");
            Serial.printf("[WebServerPWA] 🌐 Access at: http://%s\n", wifiManager.getIP().toString().c_str());
            Serial.printf("[WebServerPWA] 🌐 Or visit: http://waternode.local\n");
            Serial.println("[WebServerPWA] Running on port 80\n");
        } else {
            Serial.println("[WebServerPWA] ❌ Failed to start!");
        }
        
        // ============================================================
        // V5.0.25: ESP-NOW FOR UMWELTNODE INTEGRATION
        // ============================================================
        // Receives environmental data: VPD, CO2, Light (PPFD/DLI), Leaf Temp
        // ============================================================
        Serial.println("\n[ESP-NOW] Initializing UmweltNode receiver...");
        
        if (espNowHandler.begin()) {
            Serial.println("[ESP-NOW] ✅ Ready to receive UmweltNode data");
            webServer.logSuccess("[ESP-NOW] ✅ UmweltNode-Empfang aktiviert");
            
            // Attach handler to WebServer for API/WebSocket access
            webServer.attachESPNow(&espNowHandler);
            
            // Set callback for logging when data arrives
            espNowHandler.onDataReceived([](const UmweltData& data) {
                static uint32_t lastLog = 0;
                if (millis() - lastLog > 60000) {  // Log once per minute
                    char buf[100];
                    snprintf(buf, sizeof(buf), 
                        "[Umwelt] T=%.1f°C H=%.0f%% VPD=%.2f CO2=%.0fppm",
                        data.temperature, data.humidity, data.vpd, data.co2);
                    Serial.println(buf);
                    lastLog = millis();
                }
            });
        } else {
            Serial.println("[ESP-NOW] ⚠️ Initialization failed");
            webServer.logWarning("[ESP-NOW] ⚠️ UmweltNode nicht verfügbar");
        }
        
        // ============================================================
        // SINRIC PRO INITIALIZATION (Alexa/Google) V5.0.22
        // ============================================================
        #ifdef SINRICPRO_ENABLED
        setupSinricPro();
        #endif
        
    } else {
        
        // ============================================================
        // CONNECTION FAILED → FALLBACK TO AP MODE
        // ============================================================
        Serial.println("\n⚠️  WiFi connection failed!");
        Serial.println("Falling back to AP mode...\n");
        
        // Make sure WebServerPWA is stopped
        if (webServer.isRunning()) {
            Serial.println("[WebServerPWA] Stopping (WiFi failed)...");
            webServer.stop();
            delay(100);
        }
        
        // Start AP mode
        if (wifiManager.startAPMode()) {
            Serial.println("✅ Access Point Active!");
            
            // Start ConfigWebServer on Port 80 (AP Mode only!)
            if (configServer.begin(80)) {
                Serial.println("\n┌─────────────────────────────────────────┐");
                Serial.println("│  Configuration Portal Active:           │");
                Serial.println("├─────────────────────────────────────────┤");
                Serial.println("│  SSID:     WaterNode_Config             │");
                Serial.println("│  Password: waternode123                 │");
                Serial.println("│  URL:      http://192.168.4.1           │");
                Serial.println("└─────────────────────────────────────────┘\n");
                Serial.println("📱 ConfigWebServer running on port 80");
            }
        }
    }
    
    Serial.println("========================================\n");
}