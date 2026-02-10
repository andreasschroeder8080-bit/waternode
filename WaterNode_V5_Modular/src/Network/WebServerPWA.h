#ifndef WEBSERVERPWA_H
#define WEBSERVERPWA_H

/**
 * @file WebServerPWA.h
 * @brief WaterNode PWA Dashboard Web Server
 * @version 5.0.27-LIGHT
 * 
 * Features:
 * - REST API for all system functions (56 endpoints)
 * - WebSocket for real-time updates
 * - PWA support with service worker
 * - OTA firmware updates (ElegantOTA V3)
 * - Sensor calibration wizards
 * - Grow cycle management
 * - Reservoir & AutoFill control
 * - Auto-Dosing control (V5.0.21)
 * - ESP-NOW UmweltNode Integration (V5.0.25)
 * - ESP-NOW LightNode Integration (V5.0.27)
 */

// CRITICAL: These MUST come BEFORE ESPAsyncWebServer.h!
#include <Arduino.h>
#include <list>        // Required by AsyncWebSocket
#include <mutex>       // Required by AsyncWebSocket
#include <FS.h>        // Filesystem base
#include <LittleFS.h>  // LittleFS implementation

// Now include ESPAsyncWebServer (needs list & mutex)
#include <ESPAsyncWebServer.h>
#include <AsyncTCP.h>
#include <ArduinoJson.h>

// Include Config for types - CRITICAL for FloatState!
#include "Config/Config.h"
#include "../Config/Types.h"  // For FloatState enum

// Forward declarations for classes
class PHSensor;
class ECSensor;
class TempSensor;
class FloatSensors;
class PumpController;
class RatioBasedDosing;
class WiFiManager;
class AutoDosing;  // V5.0.21-AUTODOSE
class SensorHistory;   // V5.0.22-HISTORY
class DosingHistory;   // V5.0.24-EXPORT
class ESPNowHandler;   // V5.0.25-ESPNOW

#ifdef STORAGE_ENABLED
class StorageManager;
class ReservoirManager;
class AutoFillController;

// Include for AutoFillState enum - only when STORAGE_ENABLED
#include "../AutoFill/AutoFillController.h"
#endif

/**
 * WebServerPWA - Modern REST API + WebSocket + PWA Server
 * 
 * Features:
 * - REST API for system control (56 endpoints)
 * - WebSocket for real-time data streaming
 * - Serves PWA static files from LittleFS
 * - CORS enabled for development
 * - GZIP compression for efficiency
 * - JSON responses
 */
class WebServerPWA {
public:
    WebServerPWA(uint16_t port = 80);
    ~WebServerPWA();
    
    // Server lifecycle
    bool begin();
    void stop();
    void handleClient();  // Call in loop() if needed
    bool isRunning() const { return _running; }
    
    // Attach system components (call these in setup())
    void attachSensors(PHSensor* ph, ECSensor* ec, TempSensor* temp, FloatSensors* floats);
    void attachPumps(PumpController* pumps);
    void attachDosing(RatioBasedDosing* dosing);
    void attachWiFi(WiFiManager* wifi);
    void attachAutoDosing(AutoDosing* autoDosing);  // V5.0.21-AUTODOSE
    void attachSensorHistory(SensorHistory* history);  // V5.0.22-HISTORY
    void attachDosingHistory(DosingHistory* history);  // V5.0.24-EXPORT
    void attachESPNow(ESPNowHandler* handler) { _espNow = handler; }  // V5.0.25-ESPNOW
    
    #ifdef STORAGE_ENABLED
    void attachStorage(StorageManager* storage);
    void attachReservoir(ReservoirManager* reservoir);
    void attachAutoFill(AutoFillController* autofill);
    #endif
    
    // WebSocket broadcasting
    void broadcastSensorData();
    void broadcastSystemStatus();
    void broadcastDosingProgress(uint8_t pump, float ml_dosed, float ml_total);
    void broadcastAlert(const char* level, const char* message);
    void broadcastReservoirStatus();
    
    // Terminal/Debug Logging
    void sendTerminalLog(const char* level, const char* message);
    void logInfo(const char* message);
    void logDebug(const char* message);
    void logWarning(const char* message);
    void logError(const char* message);
    void logSuccess(const char* message);
    
    // Settings
    void setAuthentication(const char* username, const char* password);
    void enableCORS(bool enable = true);
    void enableGZIP(bool enable = true);
    
    // Statistics
    uint32_t getClientCount() const { return _wsClients; }
    uint32_t getTotalRequests() const { return _totalRequests; }
    
    // V5.0.22: Dosing History Entry (for manual dosing mode)
    struct DosingHistoryEntry {
        uint32_t timestamp;
        uint8_t mode;           // 0=water_change, 1=top_off, 2=flush
        float baseA_ml;
        float baseB_ml;
        float additive_ml;
        float phDown_ml;
        float phUp_ml;
        float ecBefore;
        float ecAfter;
        float phBefore;
        float phAfter;
    };
    
private:
    // Server components
    AsyncWebServer* _server;
    AsyncWebSocket* _ws;
    uint16_t _port;
    bool _running;
    
    // System component pointers
    PHSensor* _phSensor;
    ECSensor* _ecSensor;
    TempSensor* _tempSensor;
    FloatSensors* _floatSensors;
    PumpController* _pumps;
    RatioBasedDosing* _dosing;
    WiFiManager* _wifi;
    AutoDosing* _autoDosing;  // V5.0.21-AUTODOSE
    SensorHistory* _sensorHistory;   // V5.0.22-HISTORY
    DosingHistory* _dosingHistoryStorage;   // V5.0.24-EXPORT
    ESPNowHandler* _espNow;  // V5.0.25-ESPNOW
    
    // V5.0.22: Dosing state (for manual dosing mode)
    uint8_t _dosingMode;                    // 0=water_change, 1=top_off, 2=flush
    static const int MAX_DOSING_HISTORY = 50;
    DosingHistoryEntry _dosingHistory[50];
    int _dosingHistoryIndex;
    int _dosingHistoryCount;
    
    #ifdef STORAGE_ENABLED
    StorageManager* _storage;
    ReservoirManager* _reservoir;
    AutoFillController* _autofill;
    #endif
    
    // Authentication
    char _authUser[32];
    char _authPass[32];
    bool _authEnabled;
    
    // Settings
    bool _corsEnabled;
    bool _gzipEnabled;
    
    // Statistics
    uint32_t _wsClients;
    uint32_t _totalRequests;
    unsigned long _startTime;
    
    // REST API Setup
    void setupRESTAPI();
    
    // ===== GET HANDLERS =====
    void handleGetStatus(AsyncWebServerRequest* request);
    void handleGetSensors(AsyncWebServerRequest* request);
    void handleGetSettings(AsyncWebServerRequest* request);
    void handleGetDosing(AsyncWebServerRequest* request);
    void handleGetPumps(AsyncWebServerRequest* request);
    void handleGetPumpFlowRates(AsyncWebServerRequest* request);  // V5.0.22
    void handleGetDosingMode(AsyncWebServerRequest* request);     // V5.0.22
    void handleGetWiFi(AsyncWebServerRequest* request);
    void handleGetSystem(AsyncWebServerRequest* request);
    void handleGetHistory(AsyncWebServerRequest* request);
    void handleGetPumpHistory(AsyncWebServerRequest* request);    // V5.0.24 - AutoDosing pump events
    void handleGetDosingHistory(AsyncWebServerRequest* request);  // Manual dosing mode history
    void handleGetExportSensors(AsyncWebServerRequest* request);  // V5.0.24
    void handleGetExportDosing(AsyncWebServerRequest* request);   // V5.0.24
    void handleGetTargets(AsyncWebServerRequest* request);
    
    // ===== POST HANDLERS =====
    void handlePostDosingStart(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handlePostDosingStop(AsyncWebServerRequest* request);
    void handlePostPumpControl(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handlePostPumpCalibrate(AsyncWebServerRequest* request, uint8_t* data, size_t len);  // V5.0.22
    void handlePostDosingMode(AsyncWebServerRequest* request, uint8_t* data, size_t len);     // V5.0.22
    void handlePostDosingExecute(AsyncWebServerRequest* request, uint8_t* data, size_t len);  // V5.0.22
    
    // ===== PUT HANDLERS =====
    void handlePutSettings(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handlePutTargets(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    
    // ===== CALIBRATION HANDLERS =====
    // pH Calibration
    void handleGetPHCalStatus(AsyncWebServerRequest* request);
    void handleGetPHCalLive(AsyncWebServerRequest* request);
    void handlePostPHCalStart(AsyncWebServerRequest* request);
    void handlePostPHCalPoint(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handlePostPHCalSave(AsyncWebServerRequest* request);
    
    // EC Calibration
    void handleGetECCalStatus(AsyncWebServerRequest* request);
    void handleGetECCalLive(AsyncWebServerRequest* request);
    void handlePostECCalStart(AsyncWebServerRequest* request);
    void handlePostECCalibrate(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handlePostECCalSave(AsyncWebServerRequest* request);
    
    // Temperature Calibration
    void handleGetTempCalStatus(AsyncWebServerRequest* request);
    void handleGetTempCalLive(AsyncWebServerRequest* request);
    void handlePostTempOffset(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handlePostTempCalSave(AsyncWebServerRequest* request);
    
    // ===== GROW CYCLE HANDLERS (V5.0.19-GROW) =====
    void handleGetGrow(AsyncWebServerRequest* request);
    void handlePostGrowStart(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handlePostGrowDay(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handlePostGrowPhase(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handlePostGrowBrand(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handlePostGrowStrength(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handlePostGrowReset(AsyncWebServerRequest* request);
    
    // ===== RESERVOIR & TANK HANDLERS (V5.0.20-TANK) =====
    void handleGetReservoir(AsyncWebServerRequest* request);
    void handleSetTankVolume(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    const char* getFloatLevelName(FloatState level);
    
    // ===== AUTOFILL HANDLERS (V5.0.20-TANK) =====
    void handleGetAutoFill(AsyncWebServerRequest* request);
    void handleStartAutoFill(AsyncWebServerRequest* request);
    void handleStopAutoFill(AsyncWebServerRequest* request);
    void handleSetAutoFillSettings(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    #ifdef STORAGE_ENABLED
    const char* getAutoFillStateName(AutoFillState state);
    #endif
    
    // ===== AUTO-DOSING HANDLERS (V5.0.21-AUTODOSE) =====
    void handleGetAutoDosingSettings(AsyncWebServerRequest* request);
    void handlePostAutoDosingSettings(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handleGetAutoDosingStatus(AsyncWebServerRequest* request);
    void handlePostAutoDosingStart(AsyncWebServerRequest* request);
    void handlePostAutoDosingStop(AsyncWebServerRequest* request);
    
    // ===== LIGHT NODE HANDLERS (V5.0.27-LIGHT) =====
    void handleGetLight(AsyncWebServerRequest* request);
    void handlePostLightOn(AsyncWebServerRequest* request);
    void handlePostLightOff(AsyncWebServerRequest* request);
    void handlePostLightDim(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handlePostLightUV(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handlePostLightIR(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handlePostLightOzone(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    void handlePostLightMode(AsyncWebServerRequest* request, uint8_t* data, size_t len);
    
    // ===== WEBSOCKET HANDLERS =====
    void setupWebSocket();
    void onWebSocketEvent(AsyncWebSocket* server, AsyncWebSocketClient* client, 
                         AwsEventType type, void* arg, uint8_t* data, size_t len);
    void handleWebSocketMessage(AsyncWebSocketClient* client, uint8_t* data, size_t len);
    
    // ===== HELPER FUNCTIONS =====
    void sendJSONResponse(AsyncWebServerRequest* request, JsonDocument& doc);
    void sendJSONError(AsyncWebServerRequest* request, int code, const char* message);
    bool checkAuthentication(AsyncWebServerRequest* request);
    void addCORSHeaders(AsyncWebServerResponse* response);
    String getContentType(const String& filename);
    void sendWebSocketJSON(AsyncWebSocketClient* client, JsonDocument& doc);
    void broadcastWebSocketJSON(JsonDocument& doc);
};

#endif // WEBSERVERPWA_H