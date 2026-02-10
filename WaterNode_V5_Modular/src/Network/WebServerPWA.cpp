#include "Network/WebServerPWA.h"
#include "AutoDosing/AutoDosing.h"  // V5.0.21-AUTODOSE
#include "Storage/SensorHistory.h"  // V5.0.22-HISTORY
#include "Storage/DosingHistory.h"  // V5.0.24-EXPORT
#include "Sensors/PHSensor.h"
#include "Sensors/ECSensor.h"
#include "Sensors/TempSensor.h"
#include "Sensors/FloatSensors.h"
#include "Pumps/PumpController.h"
#include "RatioDosing/RatioBasedDosing.h"
#include "RatioDosing/NutrientRatios.h"  // ✅ For direct ratio access
#include "Network/WiFiManager.h"
#include <LittleFS.h>
#include <esp_task_wdt.h>  // ✅ For watchdog timer reset
#include <time.h>  // ✅ V5.0.22: For NTP time functions

// V5.0.25: ESP-NOW Handler for UmweltNode
#include "Network/ESPNowHandler.h"

// ⭐ OTA Update support (ElegantOTA V3 with Async Mode)
#ifdef OTA_ENABLED
#include <ElegantOTA.h>
#endif

#ifdef STORAGE_ENABLED
#include "Storage/StorageManager.h"
#include "Reservoir/ReservoirManager.h"
#include "AutoFill/AutoFillController.h"
#endif

// Add FIRMWARE_VERSION if not defined in Config.h
#ifndef FIRMWARE_VERSION
#define FIRMWARE_VERSION "5.0.27-LIGHT"
#endif

// Add PUMP_REFILL if not defined in Pins.h
#ifndef PUMP_REFILL
#define PUMP_REFILL 7  // Pump index for refill pump
#endif

// ============================================================
// CONSTRUCTOR & DESTRUCTOR
// ============================================================

WebServerPWA::WebServerPWA(uint16_t port) 
    : _port(port)
    , _running(false)
    , _phSensor(nullptr)
    , _ecSensor(nullptr)
    , _tempSensor(nullptr)
    , _floatSensors(nullptr)
    , _pumps(nullptr)
    , _dosing(nullptr)
    , _wifi(nullptr)
    , _authEnabled(false)
    , _corsEnabled(true)
    , _gzipEnabled(true)
    , _wsClients(0)
    , _totalRequests(0)
    , _startTime(0)
    , _autoDosing(nullptr)  // V5.0.21-AUTODOSE
    , _sensorHistory(nullptr)  // V5.0.22-HISTORY
    , _dosingHistoryStorage(nullptr)  // V5.0.24-EXPORT
    , _dosingMode(0)  // V5.0.22: Default water_change
    , _dosingHistoryIndex(0)
    , _dosingHistoryCount(0)
    , _espNow(nullptr)  // V5.0.25: ESP-NOW for UmweltNode
{
    _server = new AsyncWebServer(_port);
    _ws = new AsyncWebSocket("/ws");
    
    // V5.0.22: Clear dosing history
    memset(_dosingHistory, 0, sizeof(_dosingHistory));
    
    #ifdef STORAGE_ENABLED
    _storage = nullptr;
    _reservoir = nullptr;
    _autofill = nullptr;
    #endif
    
    memset(_authUser, 0, sizeof(_authUser));
    memset(_authPass, 0, sizeof(_authPass));
}

WebServerPWA::~WebServerPWA() {
    stop();
    delete _ws;
    delete _server;
}

// ============================================================
// ATTACH FUNCTIONS
// ============================================================

void WebServerPWA::attachSensors(PHSensor* ph, ECSensor* ec, TempSensor* temp, FloatSensors* floats) {
    _phSensor = ph;
    _ecSensor = ec;
    _tempSensor = temp;
    _floatSensors = floats;
    
    // Debug logging (FIXED: Use println to avoid flash string crash)
    Serial.println("[WebServer] Attaching sensors...");
    
    if (ph) {
        Serial.println("[WebServer]   pH Sensor: [OK] ATTACHED");
    } else {
        Serial.println("[WebServer]   pH Sensor: [ERR] NULL");
    }
    
    if (ec) {
        Serial.println("[WebServer]   EC Sensor: [OK] ATTACHED");
    } else {
        Serial.println("[WebServer]   EC Sensor: [ERR] NULL");
    }
    
    if (temp) {
        Serial.println("[WebServer]   Temp Sensor: [OK] ATTACHED");
    } else {
        Serial.println("[WebServer]   Temp Sensor: [ERR] NULL");
    }
    
    if (floats) {
        Serial.println("[WebServer]   Float Sensors: [OK] ATTACHED");
    } else {
        Serial.println("[WebServer]   Float Sensors: [ERR] NULL");
    }
}

void WebServerPWA::attachPumps(PumpController* pumps) {
    _pumps = pumps;
}

void WebServerPWA::attachDosing(RatioBasedDosing* dosing) {
    _dosing = dosing;
}

void WebServerPWA::attachWiFi(WiFiManager* wifi) {
    _wifi = wifi;
}

#ifdef STORAGE_ENABLED
void WebServerPWA::attachStorage(StorageManager* storage) {
    _storage = storage;
}

void WebServerPWA::attachReservoir(ReservoirManager* reservoir) {
    _reservoir = reservoir;
}

void WebServerPWA::attachAutoFill(AutoFillController* autofill) {
    _autofill = autofill;
}
#endif

// ============================================================
// V5.0.21-AUTODOSE: Auto-Dosing Controller Attachment
// ============================================================

void WebServerPWA::attachAutoDosing(AutoDosing* autoDosing) {
    _autoDosing = autoDosing;
    
    // Set log callback for terminal output
    if (_autoDosing) {
        _autoDosing->setLogCallback([this](const char* level, const char* message) {
            this->sendTerminalLog(level, message);
        });
        Serial.println("[WebServer] ✅ AutoDosing controller attached with log callback");
    }
}

// V5.0.22-HISTORY: Attach sensor history for /api/history endpoint
void WebServerPWA::attachSensorHistory(SensorHistory* history) {
    _sensorHistory = history;
    if (_sensorHistory) {
        Serial.println("[WebServer] ✅ SensorHistory attached");
    }
}

// V5.0.24-EXPORT: Attach dosing history for /api/pump/history endpoint
void WebServerPWA::attachDosingHistory(DosingHistory* history) {
    _dosingHistoryStorage = history;
    if (_dosingHistoryStorage) {
        Serial.println("[WebServer] ✅ DosingHistory storage attached");
    }
}

void WebServerPWA::setAuthentication(const char* username, const char* password) {
    strncpy(_authUser, username, sizeof(_authUser) - 1);
    strncpy(_authPass, password, sizeof(_authPass) - 1);
    _authEnabled = true;
}

void WebServerPWA::enableCORS(bool enable) {
    _corsEnabled = enable;
}

void WebServerPWA::enableGZIP(bool enable) {
    _gzipEnabled = enable;
}

// ============================================================
// SERVER LIFECYCLE
// ============================================================

bool WebServerPWA::begin() {
    if (_running) {
        Serial.println("[WebServer] Already running");
        return true;
    }
    
    Serial.println("\n[WebServer] Starting PWA Dashboard Server...");
    
    // ✅ Reset watchdog at start
    esp_task_wdt_reset();
    
    // Check if WiFi is connected
    if (!WiFi.isConnected()) {
        Serial.println("[WebServer] ERROR: WiFi not connected!");
        return false;
    }
    
    // Setup WebSocket first
    setupWebSocket();
    _server->addHandler(_ws);
    
    // ✅ Reset watchdog before route setup
    esp_task_wdt_reset();
    
    // ============================================================
    // REST API ENDPOINTS (REGISTERED FIRST!)
    // ============================================================
    setupRESTAPI();
    
    // ✅ Reset watchdog after route setup
    esp_task_wdt_reset();

    // ⭐ Initialize ElegantOTA V3 (Async Mode)
    #ifdef OTA_ENABLED
    Serial.println("[WebServer] Initializing OTA (ElegantOTA V3 Async)...");
    
    // Start ElegantOTA - automatically uses AsyncWebServer
    ElegantOTA.begin(_server);
    
    // Optional: Set authentication
    // ElegantOTA.setAuth("admin", "waternode2025");
    
    Serial.println("[WebServer] ✅ OTA enabled at /update");
    Serial.println("[WebServer] ℹ️  OTA Interface: http://<IP>/update");
    #else
    Serial.println("[WebServer] OTA: DISABLED (compile with -DOTA_ENABLED)");
    #endif
    
    Serial.printf("[WebServer] Authentication: %s\n", _authEnabled ? "ENABLED" : "DISABLED");
    Serial.printf("[WebServer] CORS: %s\n", _corsEnabled ? "ENABLED" : "DISABLED");
    Serial.printf("[WebServer] GZIP: %s\n", _gzipEnabled ? "ENABLED" : "DISABLED");
    
    // ============================================================
    // STATIC FILE ROUTES (NO CATCH-ALL!)
    // ============================================================
    
    Serial.println("[WebServer] Setting up static file serving from LittleFS...");
    
    // Serve root path (index.html)
    _server->on("/", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (LittleFS.exists("/index.html")) {
            request->send(LittleFS, "/index.html", "text/html");
        } else {
            request->send(404, "text/plain", "index.html not found");
        }
    });
    
    // Serve manifest.json
    _server->on("/manifest.json", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (LittleFS.exists("/manifest.json")) {
            request->send(LittleFS, "/manifest.json", "application/json");
        } else {
            request->send(404, "application/json", "{\"error\":\"manifest.json not found\"}");
        }
    });
    
    // Serve service-worker.js
    _server->on("/service-worker.js", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (LittleFS.exists("/service-worker.js")) {
            request->send(LittleFS, "/service-worker.js", "application/javascript");
        } else {
            request->send(404, "text/plain", "service-worker.js not found");
        }
    });
    
    // Serve icons
    _server->on("/icon-192.png", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (LittleFS.exists("/icon-192.png")) {
            request->send(LittleFS, "/icon-192.png", "image/png");
        } else {
            request->send(404, "text/plain", "Icon not found");
        }
    });
    
    _server->on("/icon-512.png", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (LittleFS.exists("/icon-512.png")) {
            request->send(LittleFS, "/icon-512.png", "image/png");
        } else {
            request->send(404, "text/plain", "Icon not found");
        }
    });
    
    // ============================================================
    // START SERVER
    // ============================================================
    
    _server->begin();
    _running = true;
    _startTime = millis();
    
    Serial.println("[WebServer] [OK] PWA Server started successfully!");
    Serial.printf("[WebServer] URL: http://%s\n", WiFi.localIP().toString().c_str());
    Serial.printf("[WebServer] WebSocket: ws://%s/ws\n", WiFi.localIP().toString().c_str());
    Serial.println("[WebServer] Files served from LittleFS");
    #ifdef OTA_ENABLED
    Serial.printf("[WebServer] OTA Update: http://%s/update\n", WiFi.localIP().toString().c_str());
    #endif
    
    // ✅ Reset watchdog before filesystem operations
    esp_task_wdt_reset();
    
    // List files in LittleFS for debugging (with safety checks)
    Serial.println("\n[LittleFS] Files available:");
    
    // ✅ SAFE: Don't crash if filesystem has issues
    File root = LittleFS.open("/");
    if (root && root.isDirectory()) {
        File file = root.openNextFile();
        int fileCount = 0;
        while (file && fileCount < 50) {  // ✅ Limit to 50 files to prevent hang
            Serial.printf("  - %s (%d bytes)\n", file.name(), file.size());
            file.close();
            file = root.openNextFile();
            fileCount++;
            
            // ✅ Reset watchdog every 10 files
            if (fileCount % 10 == 0) {
                esp_task_wdt_reset();
            }
        }
        root.close();
    } else {
        Serial.println("  [Warning] Could not list files");
    }
    Serial.println();
    
    return true;
}

void WebServerPWA::stop() {
    if (!_running) return;
    
    Serial.println("[WebServer] Stopping...");
    _ws->closeAll();
    _server->end();
    _running = false;
    Serial.println("[WebServer] Stopped");
}

void WebServerPWA::handleClient() {
    // AsyncWebServer handles everything in background
    // This function can be used for periodic tasks if needed
    #ifdef OTA_ENABLED
    ElegantOTA.loop();
    #endif
    
    // V5.0.23: More aggressive WebSocket cleanup
    _ws->cleanupClients();
    
    // V5.0.23: Periodic cleanup every 60 seconds
    static unsigned long lastCleanup = 0;
    unsigned long now = millis();
    if (now - lastCleanup >= 60000) {
        // Close stale WebSocket connections (idle > 5 min)
        _ws->cleanupClients(4);  // Max 4 clients, removes oldest
        
        // Force WiFi cleanup
        WiFi.setSleep(false);  // Prevent WiFi sleep issues
        
        lastCleanup = now;
    }
}

// ============================================================
// REST API SETUP
// ============================================================

void WebServerPWA::setupRESTAPI() {
    Serial.println("[WebServer] Setting up REST API endpoints...");
    
    // ✅ Reset watchdog at start of route registration
    esp_task_wdt_reset();
    
    // ===== GET ENDPOINTS =====
    
    // GET /api/status - Complete system status
    _server->on("/api/status", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetStatus(request);
    });
    
    // GET /api/sensors - Current sensor readings
    _server->on("/api/sensors", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetSensors(request);
    });
    
    // GET /api/settings - Current settings
    _server->on("/api/settings", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetSettings(request);
    });
    
    // GET /api/dosing - Dosing status
    _server->on("/api/dosing", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetDosing(request);
    });
    
    // GET /api/pumps - Pump status
    _server->on("/api/pumps", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetPumps(request);
    });
    
    // GET /api/wifi - WiFi status
    _server->on("/api/wifi", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetWiFi(request);
    });
    
    // GET /api/system - System info
    _server->on("/api/system", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetSystem(request);
    });
    
    // GET /api/history?hours=24 - Historical data
    _server->on("/api/history", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetHistory(request);
    });
    
    // V5.0.24: GET /api/pump/history?hours=24 - Pump/Dosing history (AutoDosing events)
    _server->on("/api/pump/history", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetPumpHistory(request);
    });
    
    // V5.0.24: GET /api/export/sensors?hours=168&format=csv - Export sensor data
    _server->on("/api/export/sensors", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetExportSensors(request);
    });
    
    // V5.0.24: GET /api/export/dosing?hours=168&format=csv - Export dosing data
    _server->on("/api/export/dosing", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetExportDosing(request);
    });
    
    // ════════════════════════════════════════════════════════════════
    // V5.0.25: GET /api/umwelt - Environmental data from UmweltNode
    // ════════════════════════════════════════════════════════════════
    _server->on("/api/umwelt", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        
        if (!_espNow) {
            request->send(503, "application/json", 
                "{\"error\":\"ESP-NOW not initialized\",\"online\":false}");
            return;
        }
        
        const UmweltData& u = _espNow->getUmweltData();
        bool online = _espNow->isUmweltOnline();
        
        // Build JSON response with Spectrum data
        char json[1024];
        snprintf(json, sizeof(json),
            "{"
            "\"online\":%s,"
            "\"valid\":%s,"
            "\"temperature\":%.1f,"
            "\"humidity\":%.1f,"
            "\"vpd\":%.2f,"
            "\"dewPoint\":%.1f,"
            "\"leafTemp\":%.1f,"
            "\"leafDiff\":%.1f,"
            "\"lux\":%.0f,"
            "\"ppfd\":%.0f,"
            "\"dli\":%.1f,"
            "\"co2\":%.0f,"
            "\"airQuality\":%.0f,"
            "\"mq135Ready\":%s,"
            "\"spectrum\":{"
              "\"valid\":%s,"
              "\"violet\":%.1f,"
              "\"blue\":%.1f,"
              "\"green\":%.1f,"
              "\"yellow\":%.1f,"
              "\"orange\":%.1f,"
              "\"red\":%.1f,"
              "\"colorTemp\":%u,"
              "\"sensorTemp\":%.0f"
            "},"
            "\"rssi\":%d,"
            "\"timeSinceUpdate\":%lu,"
            "\"packetsRx\":%lu,"
            "\"packetsLost\":%lu"
            "}",
            online ? "true" : "false",
            u.valid ? "true" : "false",
            u.temperature,
            u.humidity,
            u.vpd,
            u.dewPoint,
            u.leafTemp,
            u.leafTempDiff,
            u.lux,
            u.ppfd,
            u.dli,
            u.co2,
            (float)u.airQuality,
            u.mq135Warmed ? "true" : "false",
            u.spectrumValid ? "true" : "false",
            u.specViolet,
            u.specBlue,
            u.specGreen,
            u.specYellow,
            u.specOrange,
            u.specRed,
            u.colorTemp,
            u.specSensorTemp,
            u.rssi,
            _espNow->getTimeSinceUmweltData() / 1000,
            _espNow->getPacketsReceived(),
            _espNow->getPacketsDropped()
        );
        
        request->send(200, "application/json", json);
    });
    
    // ════════════════════════════════════════════════════════════════
    // V5.0.27: GET /api/light - Light status from LightNode
    // ════════════════════════════════════════════════════════════════
    _server->on("/api/light", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        
        if (!_espNow) {
            request->send(503, "application/json", 
                "{\"error\":\"ESP-NOW not initialized\",\"online\":false}");
            return;
        }
        
        const LightData& l = _espNow->getLightData();
        bool online = _espNow->isLightOnline();
        
        char json[512];
        snprintf(json, sizeof(json),
            "{"
            "\"online\":%s,"
            "\"valid\":%s,"
            "\"mainLightOn\":%s,"
            "\"brightness\":%d,"
            "\"phase\":%d,"
            "\"photoperiod\":%d,"
            "\"uvOn\":%s,"
            "\"irOn\":%s,"
            "\"ozoneOn\":%s,"
            "\"mode\":%d,"
            "\"dli\":%.1f,"
            "\"kwh\":%.1f,"
            "\"rssi\":%d,"
            "\"timeSinceUpdate\":%lu"
            "}",
            online ? "true" : "false",
            l.valid ? "true" : "false",
            l.mainLightOn ? "true" : "false",
            l.brightness,
            l.phase,
            l.photoperiod,
            l.uvOn ? "true" : "false",
            l.irOn ? "true" : "false",
            l.ozoneOn ? "true" : "false",
            l.mode,
            l.dli,
            l.kwh,
            l.rssi,
            _espNow->getTimeSinceLightData()
        );
        
        AsyncWebServerResponse* response = request->beginResponse(200, "application/json", json);
        if (_corsEnabled) addCORSHeaders(response);
        request->send(response);
    });
    
    // V5.0.27: POST /api/light/on - Turn main light ON
    _server->on("/api/light/on", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        
        if (!_espNow) {
            request->send(503, "application/json", "{\"error\":\"ESP-NOW not initialized\"}");
            return;
        }
        
        bool success = _espNow->sendLightOn();
        char json[64];
        snprintf(json, sizeof(json), "{\"success\":%s}", success ? "true" : "false");
        
        AsyncWebServerResponse* response = request->beginResponse(success ? 200 : 500, "application/json", json);
        if (_corsEnabled) addCORSHeaders(response);
        request->send(response);
    });
    
    // V5.0.27: POST /api/light/off - Turn main light OFF
    _server->on("/api/light/off", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        
        if (!_espNow) {
            request->send(503, "application/json", "{\"error\":\"ESP-NOW not initialized\"}");
            return;
        }
        
        bool success = _espNow->sendLightOff();
        char json[64];
        snprintf(json, sizeof(json), "{\"success\":%s}", success ? "true" : "false");
        
        AsyncWebServerResponse* response = request->beginResponse(success ? 200 : 500, "application/json", json);
        if (_corsEnabled) addCORSHeaders(response);
        request->send(response);
    });
    
    // V5.0.27: POST /api/light/dim - Set brightness {"brightness": 75}
    _server->on("/api/light/dim", HTTP_POST, 
        [](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (_authEnabled && !checkAuthentication(request)) return;
            _totalRequests++;
            
            if (!_espNow) {
                request->send(503, "application/json", "{\"error\":\"ESP-NOW not initialized\"}");
                return;
            }
            
            StaticJsonDocument<128> doc;
            DeserializationError error = deserializeJson(doc, (char*)data, len);
            if (error) {
                request->send(400, "application/json", "{\"error\":\"Invalid JSON\"}");
                return;
            }
            
            uint8_t brightness = doc["brightness"] | 0;
            if (brightness > 100) brightness = 100;
            
            bool success = _espNow->sendLightDim(brightness);
            char json[64];
            snprintf(json, sizeof(json), "{\"success\":%s,\"brightness\":%d}", success ? "true" : "false", brightness);
            
            AsyncWebServerResponse* response = request->beginResponse(success ? 200 : 500, "application/json", json);
            if (_corsEnabled) addCORSHeaders(response);
            request->send(response);
        }
    );
    
    // V5.0.27: POST /api/light/uv - Control UV bar {"on": true}
    _server->on("/api/light/uv", HTTP_POST,
        [](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (_authEnabled && !checkAuthentication(request)) return;
            _totalRequests++;
            
            if (!_espNow) {
                request->send(503, "application/json", "{\"error\":\"ESP-NOW not initialized\"}");
                return;
            }
            
            StaticJsonDocument<64> doc;
            deserializeJson(doc, (char*)data, len);
            bool on = doc["on"] | false;
            bool success = _espNow->sendLightUV(on);
            
            char json[64];
            snprintf(json, sizeof(json), "{\"success\":%s,\"uv\":%s}", success ? "true" : "false", on ? "true" : "false");
            
            AsyncWebServerResponse* response = request->beginResponse(success ? 200 : 500, "application/json", json);
            if (_corsEnabled) addCORSHeaders(response);
            request->send(response);
        }
    );
    
    // V5.0.27: POST /api/light/ir - Control IR bar {"on": true}
    _server->on("/api/light/ir", HTTP_POST,
        [](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (_authEnabled && !checkAuthentication(request)) return;
            _totalRequests++;
            
            if (!_espNow) {
                request->send(503, "application/json", "{\"error\":\"ESP-NOW not initialized\"}");
                return;
            }
            
            StaticJsonDocument<64> doc;
            deserializeJson(doc, (char*)data, len);
            bool on = doc["on"] | false;
            bool success = _espNow->sendLightIR(on);
            
            char json[64];
            snprintf(json, sizeof(json), "{\"success\":%s,\"ir\":%s}", success ? "true" : "false", on ? "true" : "false");
            
            AsyncWebServerResponse* response = request->beginResponse(success ? 200 : 500, "application/json", json);
            if (_corsEnabled) addCORSHeaders(response);
            request->send(response);
        }
    );
    
    // V5.0.27: POST /api/light/ozone - Control Ozone generator {"on": true}
    _server->on("/api/light/ozone", HTTP_POST,
        [](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (_authEnabled && !checkAuthentication(request)) return;
            _totalRequests++;
            
            if (!_espNow) {
                request->send(503, "application/json", "{\"error\":\"ESP-NOW not initialized\"}");
                return;
            }
            
            StaticJsonDocument<64> doc;
            deserializeJson(doc, (char*)data, len);
            bool on = doc["on"] | false;
            bool success = _espNow->sendLightOzone(on);
            
            char json[64];
            snprintf(json, sizeof(json), "{\"success\":%s,\"ozone\":%s}", success ? "true" : "false", on ? "true" : "false");
            
            AsyncWebServerResponse* response = request->beginResponse(success ? 200 : 500, "application/json", json);
            if (_corsEnabled) addCORSHeaders(response);
            request->send(response);
        }
    );
    
    // V5.0.27: POST /api/light/mode - Set light mode {"mode": 2}
    _server->on("/api/light/mode", HTTP_POST,
        [](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (_authEnabled && !checkAuthentication(request)) return;
            _totalRequests++;
            
            if (!_espNow) {
                request->send(503, "application/json", "{\"error\":\"ESP-NOW not initialized\"}");
                return;
            }
            
            StaticJsonDocument<64> doc;
            deserializeJson(doc, (char*)data, len);
            uint8_t mode = doc["mode"] | 0;
            if (mode > 4) mode = 0;
            
            bool success = _espNow->sendLightMode(mode);
            const char* modeNames[] = {"OFF", "Manual", "Schedule", "Sunrise", "Recipe"};
            
            char json[128];
            snprintf(json, sizeof(json), "{\"success\":%s,\"mode\":%d,\"modeName\":\"%s\"}", 
                     success ? "true" : "false", mode, modeNames[mode]);
            
            AsyncWebServerResponse* response = request->beginResponse(success ? 200 : 500, "application/json", json);
            if (_corsEnabled) addCORSHeaders(response);
            request->send(response);
        }
    );
    
    // GET /api/targets - Target values and dosing info (NEW V5.0.18-TARGETS)
    _server->on("/api/targets", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetTargets(request);
    });
    
    // ===== POST ENDPOINTS =====
    
    // POST /api/dosing/start - Start dosing
    _server->on("/api/dosing/start", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            // Handled in onBody callback
        },
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0 && _authEnabled && !checkAuthentication(request)) return;
            if (index + len == total) {
                _totalRequests++;
                handlePostDosingStart(request, data, len);
            }
        }
    );
    
    // POST /api/dosing/stop - Stop dosing
    _server->on("/api/dosing/stop", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handlePostDosingStop(request);
    });
    
    // POST /api/pump - Manual pump control
    _server->on("/api/pump", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            // Handled in onBody callback
        },
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0 && _authEnabled && !checkAuthentication(request)) return;
            if (index + len == total) {
                _totalRequests++;
                handlePostPumpControl(request, data, len);
            }
        }
    );
    
    // ============================================================
    // V5.0.22: PUMP CALIBRATION ENDPOINTS
    // ============================================================
    
    // POST /api/pump/calibrate - Set pump flow rate
    _server->on("/api/pump/calibrate", HTTP_POST,
        [this](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0 && _authEnabled && !checkAuthentication(request)) return;
            if (index + len == total) {
                _totalRequests++;
                handlePostPumpCalibrate(request, data, len);
            }
        }
    );
    
    // GET /api/pump/flowrates - Get all pump flow rates
    _server->on("/api/pump/flowrates", HTTP_GET, [this](AsyncWebServerRequest* request) {
        _totalRequests++;
        handleGetPumpFlowRates(request);
    });
    
    // ============================================================
    // V5.0.22: DOSING MODE & EXECUTION ENDPOINTS
    // ============================================================
    
    // GET /api/dosing/mode - Get current dosing mode
    _server->on("/api/dosing/mode", HTTP_GET, [this](AsyncWebServerRequest* request) {
        _totalRequests++;
        handleGetDosingMode(request);
    });
    
    // POST /api/dosing/mode - Set dosing mode
    _server->on("/api/dosing/mode", HTTP_POST,
        [this](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0 && _authEnabled && !checkAuthentication(request)) return;
            if (index + len == total) {
                _totalRequests++;
                handlePostDosingMode(request, data, len);
            }
        }
    );
    
    // POST /api/dosing/execute - Execute dosing with logging
    _server->on("/api/dosing/execute", HTTP_POST,
        [this](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0 && _authEnabled && !checkAuthentication(request)) return;
            if (index + len == total) {
                _totalRequests++;
                handlePostDosingExecute(request, data, len);
            }
        }
    );
    
    // GET /api/dosing/history - Get dosing history
    _server->on("/api/dosing/history", HTTP_GET, [this](AsyncWebServerRequest* request) {
        _totalRequests++;
        handleGetDosingHistory(request);
    });
    
    
    // ===== PUT ENDPOINTS =====
    
    // PUT /api/settings - Update settings
    _server->on("/api/settings", HTTP_PUT,
        [this](AsyncWebServerRequest* request) {
            // Handled in onBody callback
        },
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0 && _authEnabled && !checkAuthentication(request)) return;
            if (index + len == total) {
                _totalRequests++;
                handlePutSettings(request, data, len);
            }
        }
    );
    
    // PUT /api/targets - Update target values
    _server->on("/api/targets", HTTP_PUT,
        [this](AsyncWebServerRequest* request) {
            // Handled in onBody callback
        },
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0 && _authEnabled && !checkAuthentication(request)) return;
            if (index + len == total) {
                _totalRequests++;
                handlePutTargets(request, data, len);
            }
        }
    );
    
    
    // ✅ Reset watchdog before calibration endpoints (many routes!)
    esp_task_wdt_reset();
    
    // ===== CALIBRATION ENDPOINTS (NEW!) =====
    
    // pH Calibration
    _server->on("/api/calibration/ph/status", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetPHCalStatus(request);
    });
    
    _server->on("/api/calibration/ph/live", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetPHCalLive(request);
    });
    
    _server->on("/api/calibration/ph/start", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            // ✅ EMPTY MAIN HANDLER - Logic moved to body handler to avoid HTTP 501
        },
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            // ✅ ALL LOGIC IN BODY HANDLER (fixes HTTP 501 error)
            if (index + len == total) {  // Only process when all data received
                Serial.println("╔═══════════════════════════════════════════════════╗");
                Serial.println("║   POST /api/calibration/ph/start ROUTE HIT!      ║");
                Serial.printf("║   Auth enabled: %s                                 ║\n", _authEnabled ? "YES" : "NO");
                Serial.println("╚═══════════════════════════════════════════════════╝");
                Serial.flush();
                
                if (_authEnabled && !checkAuthentication(request)) {
                    Serial.println("[WebServer] ❌ Auth check failed - request already handled");
                    return;
                }
                
                Serial.println("[WebServer] ✅ Auth passed (or disabled), calling handler...");
                _totalRequests++;
                handlePostPHCalStart(request);
            }
        }
    );
    
    _server->on("/api/calibration/ph/point", HTTP_POST,
        [this](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0 && _authEnabled && !checkAuthentication(request)) return;
            if (index + len == total) {
                _totalRequests++;
                handlePostPHCalPoint(request, data, len);
            }
        }
    );
    
    _server->on("/api/calibration/ph/save", HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            // ✅ EMPTY - Logic in body handler
        },
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index + len == total) {
                if (_authEnabled && !checkAuthentication(request)) return;
                _totalRequests++;
                handlePostPHCalSave(request);
            }
        }
    );
    
    // EC Calibration
    _server->on("/api/calibration/ec/status", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetECCalStatus(request);
    });
    
    _server->on("/api/calibration/ec/live", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetECCalLive(request);
    });
    
    _server->on("/api/calibration/ec/start", HTTP_POST, [this](AsyncWebServerRequest* request) {
        Serial.println("╔═══════════════════════════════════════════════════╗");
        Serial.println("║   POST /api/calibration/ec/start ROUTE HIT!      ║");
        Serial.printf("║   Auth enabled: %s                                 ║\n", _authEnabled ? "YES" : "NO");
        Serial.println("╚═══════════════════════════════════════════════════╝");
        Serial.flush();
        
        if (_authEnabled && !checkAuthentication(request)) {
            Serial.println("[WebServer] ❌ Auth check failed - request already handled");
            return;  // checkAuthentication already called request->requestAuthentication()
        }
        
        Serial.println("[WebServer] ✅ Auth passed (or disabled), calling handler...");
        _totalRequests++;
        handlePostECCalStart(request);
    });
    
    _server->on("/api/calibration/ec/calibrate", HTTP_POST,
        [this](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0 && _authEnabled && !checkAuthentication(request)) return;
            if (index + len == total) {
                _totalRequests++;
                handlePostECCalibrate(request, data, len);
            }
        }
    );
    
    _server->on("/api/calibration/ec/save", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handlePostECCalSave(request);
    });
    
    // Temperature Calibration
    _server->on("/api/calibration/temp/status", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetTempCalStatus(request);
    });
    
    _server->on("/api/calibration/temp/live", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetTempCalLive(request);
    });
    
    _server->on("/api/calibration/temp/offset", HTTP_POST,
        [this](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0 && _authEnabled && !checkAuthentication(request)) return;
            if (index + len == total) {
                _totalRequests++;
                handlePostTempOffset(request, data, len);
            }
        }
    );
    
    _server->on("/api/calibration/temp/save", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handlePostTempCalSave(request);
    });
    
    // ============================================================
    // CALIBRATION RESET ROUTES
    // ============================================================
    
    _server->on("/api/calibration/ph/reset", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        
        if (!_phSensor) {
            request->send(400, "application/json", "{\"error\":\"pH sensor not available\"}");
            return;
        }
        
        _phSensor->resetCalibration();
        
        JsonDocument doc;
        doc["success"] = true;
        doc["message"] = "pH calibration reset successfully";
        sendJSONResponse(request, doc);
        
        if (WN_DEBUG_SENSORS) {
            Serial.println("[WebServer] ✅ pH calibration reset");
        }
    });
    
    _server->on("/api/calibration/ec/reset", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        
        if (!_ecSensor) {
            request->send(400, "application/json", "{\"error\":\"EC sensor not available\"}");
            return;
        }
        
        _ecSensor->resetCalibration();
        
        JsonDocument doc;
        doc["success"] = true;
        doc["message"] = "EC calibration reset successfully";
        sendJSONResponse(request, doc);
        
        if (WN_DEBUG_SENSORS) {
            Serial.println("[WebServer] ✅ EC calibration reset");
        }
    });
    
    // ✅ NEW: Reset ALL calibrations (pH + EC + Temp)
    _server->on("/api/calibration/reset", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        
        bool success = true;
        String message = "";
        
        if (_phSensor) {
            _phSensor->resetCalibration();
            message += "pH sensor reset. ";
        } else {
            message += "pH sensor not available. ";
            success = false;
        }
        
        if (_ecSensor) {
            _ecSensor->resetCalibration();
            message += "EC sensor reset. ";
        } else {
            message += "EC sensor not available. ";
            success = false;
        }
        
        if (_tempSensor) {
            _tempSensor->setOffset(0.0f);
            message += "Temperature offset reset.";
        } else {
            message += "Temperature sensor not available.";
        }
        
        JsonDocument doc;
        doc["success"] = success;
        doc["message"] = message;
        sendJSONResponse(request, doc);
        
        if (WN_DEBUG_SENSORS) {
            Serial.println("[WebServer] ═══════════════════════════════════════");
            Serial.println("[WebServer] ⚠️  ALL CALIBRATIONS RESET");
            Serial.println("[WebServer] " + message);
            Serial.println("[WebServer] ═══════════════════════════════════════");
        }
    });

    // ============================================================
    // 🌱 GROW CYCLE API ENDPOINTS (V5.0.19-GROW)
    // ============================================================
    
    _server->on("/api/grow", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetGrow(request);
    });
    
    _server->on("/api/grow/start", HTTP_POST,
        [this](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0 && _authEnabled && !checkAuthentication(request)) return;
            if (index + len == total) {
                _totalRequests++;
                handlePostGrowStart(request, data, len);
            }
        }
    );
    
    _server->on("/api/grow/day", HTTP_POST,
        [this](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0 && _authEnabled && !checkAuthentication(request)) return;
            if (index + len == total) {
                _totalRequests++;
                handlePostGrowDay(request, data, len);
            }
        }
    );
    
    _server->on("/api/grow/phase", HTTP_POST,
        [this](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0 && _authEnabled && !checkAuthentication(request)) return;
            if (index + len == total) {
                _totalRequests++;
                handlePostGrowPhase(request, data, len);
            }
        }
    );
    
    _server->on("/api/grow/brand", HTTP_POST,
        [this](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0 && _authEnabled && !checkAuthentication(request)) return;
            if (index + len == total) {
                _totalRequests++;
                handlePostGrowBrand(request, data, len);
            }
        }
    );
    
    _server->on("/api/grow/strength", HTTP_POST,
        [this](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0 && _authEnabled && !checkAuthentication(request)) return;
            if (index + len == total) {
                _totalRequests++;
                handlePostGrowStrength(request, data, len);
            }
        }
    );
    
    _server->on("/api/grow/reset", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handlePostGrowReset(request);
    });

    // ============================================================
    // 🪣 RESERVOIR & TANK ENDPOINTS (V5.0.20-TANK)
    // ============================================================
    
    _server->on("/api/reservoir", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetReservoir(request);
    });
    
    _server->on("/api/reservoir/volume", HTTP_POST,
        [this](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0 && _authEnabled && !checkAuthentication(request)) return;
            if (index + len == total) {
                _totalRequests++;
                handleSetTankVolume(request, data, len);
            }
        }
    );
    
    // ============================================================
    // 💧 AUTOFILL ENDPOINTS (V5.0.20-TANK)
    // ============================================================
    
    _server->on("/api/autofill", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetAutoFill(request);
    });
    
    _server->on("/api/autofill/start", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleStartAutoFill(request);
    });
    
    _server->on("/api/autofill/stop", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleStopAutoFill(request);
    });
    
    _server->on("/api/autofill/settings", HTTP_PUT,
        [this](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0 && _authEnabled && !checkAuthentication(request)) return;
            if (index + len == total) {
                _totalRequests++;
                handleSetAutoFillSettings(request, data, len);
            }
        }
    );

    // ============================================================
    // 🤖 AUTO-DOSING API ENDPOINTS (V5.0.21-AUTODOSE)
    // ============================================================
    
    // GET /api/autodosing/settings - Get auto-dosing settings
    _server->on("/api/autodosing/settings", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetAutoDosingSettings(request);
    });
    
    // POST /api/autodosing/settings - Update auto-dosing settings
    _server->on("/api/autodosing/settings", HTTP_POST,
        [this](AsyncWebServerRequest* request) {},
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0 && _authEnabled && !checkAuthentication(request)) return;
            if (index + len == total) {
                _totalRequests++;
                handlePostAutoDosingSettings(request, data, len);
            }
        }
    );
    
    // GET /api/autodosing/status - Get auto-dosing runtime status
    _server->on("/api/autodosing/status", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handleGetAutoDosingStatus(request);
    });
    
    // POST /api/autodosing/start - Start auto-dosing
    _server->on("/api/autodosing/start", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handlePostAutoDosingStart(request);
    });
    
    // POST /api/autodosing/stop - Stop auto-dosing
    _server->on("/api/autodosing/stop", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (_authEnabled && !checkAuthentication(request)) return;
        _totalRequests++;
        handlePostAutoDosingStop(request);
    });

    // ============================================================
    // 404 HANDLER - MUST BE REGISTERED LAST!
    // ============================================================
    
    _server->onNotFound([](AsyncWebServerRequest* request) {
        if (request->url().startsWith("/api/")) {
            request->send(404, "application/json", "{\"error\":\"API endpoint not found\"}");
        } else {
            if (LittleFS.exists("/index.html")) {
                request->send(LittleFS, "/index.html", "text/html");
            } else {
                request->send(404, "text/plain", "Not Found - index.html missing in LittleFS");
            }
        }
    });

    Serial.println("[WebServer] [OK] REST API configured (47 endpoints)");
}

// ============================================================
// GET ENDPOINT HANDLERS - ENHANCED
// ============================================================

void WebServerPWA::handleGetStatus(AsyncWebServerRequest* request) {
    extern SensorData data;
    
    JsonDocument doc;
    
    if (_phSensor && _ecSensor && _tempSensor) {
        doc["sensors"]["ph"]["value"] = data.phValue;
        doc["sensors"]["ph"]["unit"] = "pH";
        doc["sensors"]["ec"]["value"] = data.ecValue;
        doc["sensors"]["ec"]["unit"] = "µS/cm";
        doc["sensors"]["temp"]["value"] = data.temperature;
        doc["sensors"]["temp"]["unit"] = "°C";
        doc["sensors"]["tds"]["value"] = data.tdsValue;
        doc["sensors"]["tds"]["unit"] = "ppm";
    }
    
    if (_floatSensors) {
        FloatState level = _floatSensors->getLevel();
        doc["float"]["level"] = static_cast<int>(level);
    }
    
    if (_pumps) {
        int activePumps = 0;
        for (int i = 0; i < 8; i++) {
            doc["pumps"][i]["id"] = i;
            doc["pumps"][i]["running"] = _pumps->isPumpRunning(i);
            doc["pumps"][i]["dosing"] = _pumps->isDosing(i);
            doc["pumps"][i]["flow_rate"] = _pumps->getFlowRate(i);
            doc["pumps"][i]["state"] = static_cast<int>(_pumps->getPumpState(i));
            if (_pumps->isPumpRunning(i)) activePumps++;
        }
        doc["active_pumps"] = activePumps;
    }
    
    if (_dosing) {
        doc["dosing"]["active"] = _dosing->isDosingActive();
        doc["dosing"]["target_ec"] = _dosing->getTargetEC();
        doc["dosing"]["current_phase"] = static_cast<int>(_dosing->getPhase());
        doc["dosing"]["day_of_grow"] = _dosing->getDayOfGrow();
    }
    
    #ifdef STORAGE_ENABLED
    if (_reservoir) {
        doc["reservoir"]["volume"] = _reservoir->getCurrentVolume();
        doc["reservoir"]["max_volume"] = _reservoir->getMaxVolume();
        doc["reservoir"]["level"] = static_cast<int>(_reservoir->getCurrentLevel());
        doc["reservoir"]["consumption_rate"] = _reservoir->getConsumptionRate();
    }
    #endif
    
    if (_wifi) {
        doc["wifi"]["connected"] = _wifi->isConnected();
        String ssid = _wifi->getSSID();
        ssid.trim();
        if(ssid.length() == 0) ssid = "Unknown";
        doc["wifi"]["ssid"] = ssid;
        doc["wifi"]["rssi"] = _wifi->getRSSI();
        doc["wifi"]["quality"] = _wifi->getSignalQuality();
    } else {
        doc["wifi"]["connected"] = WiFi.isConnected();
        String ssid = WiFi.SSID();
        ssid.trim();
        if(ssid.length() == 0) ssid = "Unknown";
        doc["wifi"]["ssid"] = ssid;
        doc["wifi"]["rssi"] = WiFi.RSSI();
    }
    
    doc["system"]["firmware"] = FIRMWARE_VERSION;
    doc["system"]["uptime"] = millis() / 1000;
    doc["system"]["free_heap"] = ESP.getFreeHeap();
    doc["system"]["clients"] = _wsClients;
    
    doc["timestamp"] = millis();
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handleGetSensors(AsyncWebServerRequest* request) {
    extern SensorData data;
    
    JsonDocument doc;
    
    if (_phSensor) {
        float phValue = data.phValue;
        doc["ph"]["value"] = phValue;
        doc["ph"]["unit"] = "pH";
        doc["ph"] = phValue;
        doc["ph_voltage"] = _phSensor->getRawVoltage();
        doc["ph_slope"] = _phSensor->calculateSlope();
        doc["ph_calibrated"] = _phSensor->getIsCalibrated();
        doc["ph_cal_7v"] = _phSensor->getCal7V();
        doc["ph_cal_4v"] = _phSensor->getCal4V();
    }
    
    if (_ecSensor && _tempSensor) {
        float ecValue = data.ecValue;
        doc["ec"]["value"] = ecValue;
        doc["ec"]["unit"] = "µS/cm";
        doc["tds"]["value"] = data.tdsValue;
        doc["tds"]["unit"] = "ppm";
        doc["ec"] = ecValue;
        doc["ec_voltage"] = _ecSensor->getRawVoltage();
        doc["ec_calibrated"] = _ecSensor->getIsCalibrated();
        doc["ec_kvalue"] = _ecSensor->getKValue();
        doc["ec_cal_1413v"] = _ecSensor->getCal1413V();
    }
    
    if (_tempSensor) {
        doc["temp"]["value"] = data.temperature;
        doc["temp"]["unit"] = "°C";
        doc["temp"] = data.temperature;
    }
    
    doc["timestamp"] = millis();
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handleGetSettings(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    #ifdef STORAGE_ENABLED
    if (_storage) {
        doc["ph"]["target"] = _storage->getPHTarget();
        doc["ph"]["tolerance"] = PH_TOLERANCE_DEFAULT;
        doc["ec"]["target"] = _storage->getECTarget();
        doc["ec"]["tolerance"] = EC_TOLERANCE_DEFAULT;
        doc["temp"]["offset"] = _storage->getTempOffset();
        doc["reservoir"]["volume"] = _storage->getReservoirVolume();
        doc["recipe"]["brand"] = static_cast<int>(_storage->getRecipeBrand());
        doc["recipe"]["strength"] = static_cast<int>(_storage->getRecipeStrength());
        doc["day_of_grow"] = _storage->getDayOfGrow();
        doc["grow_preset"] = _storage->getGrowPreset();
        doc["seedling_days"] = _storage->getSeedlingDays();
        doc["vegi_days"] = _storage->getVegiDays();
        doc["bloom_days"] = _storage->getBloomDays();
        doc["tank_volume"] = _storage->getReservoirVolume();
    } else {
    #endif
        doc["ph"]["target"] = PH_TARGET_DEFAULT;
        doc["ph"]["tolerance"] = PH_TOLERANCE_DEFAULT;
        doc["ec"]["target"] = EC_TARGET_DEFAULT;
        doc["ec"]["tolerance"] = EC_TOLERANCE_DEFAULT;
        doc["temp"]["offset"] = 0.0;
        doc["grow_preset"] = "auto_standard";
        doc["seedling_days"] = 14;
        doc["vegi_days"] = 21;
        doc["bloom_days"] = 56;
        doc["tank_volume"] = 60;
    #ifdef STORAGE_ENABLED
    }
    
    if (_reservoir) {
        doc["reservoir"]["current_volume"] = _reservoir->getCurrentVolume();
        doc["reservoir"]["max_volume"] = _reservoir->getMaxVolume();
    }
    #endif
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handleGetDosing(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    if (_dosing) {
        doc["active"] = _dosing->isDosingActive();
        doc["target_ec"] = _dosing->getTargetEC();
        doc["current_phase"] = static_cast<int>(_dosing->getPhase());
        doc["day_of_grow"] = _dosing->getDayOfGrow();
        
        if (_ecSensor && _tempSensor) {
            float temp = _tempSensor->read();
            doc["current_ec"] = _ecSensor->read(temp);
        }
    } else {
        doc["error"] = "Dosing controller not attached";
    }
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handleGetPumps(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    if (_pumps) {
        for (int i = 0; i < 8; i++) {
            doc["pumps"][i]["id"] = i;
            doc["pumps"][i]["active"] = _pumps->isPumpRunning(i);
            doc["pumps"][i]["dosing"] = _pumps->isDosing(i);
            doc["pumps"][i]["flow_rate"] = _pumps->getFlowRate(i);
            doc["pumps"][i]["total_dosed"] = _pumps->getTotalDosed(i);
            doc["pumps"][i]["remaining_ml"] = _pumps->getRemainingDoseML(i);
            doc["pumps"][i]["state"] = static_cast<int>(_pumps->getPumpState(i));
        }
    } else {
        doc["error"] = "Pump controller not attached";
    }
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handleGetWiFi(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    if (_wifi) {
        doc["connected"] = _wifi->isConnected();
        String ssid = _wifi->getSSID();
        ssid.trim();
        if(ssid.length() == 0) ssid = "Unknown";
        doc["ssid"] = ssid;
        doc["ip"] = WiFi.localIP().toString();
        doc["rssi"] = _wifi->getRSSI();
        doc["quality"] = _wifi->getSignalQuality();
    } else {
        doc["connected"] = WiFi.isConnected();
        String ssid = WiFi.SSID();
        ssid.trim();
        if(ssid.length() == 0) ssid = "Unknown";
        doc["ssid"] = ssid;
        doc["ip"] = WiFi.localIP().toString();
        doc["rssi"] = WiFi.RSSI();
    }
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handleGetSystem(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    doc["firmware"] = FIRMWARE_VERSION;
    doc["chip"] = "ESP32-S3";
    doc["uptime"] = millis() / 1000;
    doc["free_heap"] = ESP.getFreeHeap();
    doc["total_heap"] = ESP.getHeapSize();
    doc["flash_size"] = ESP.getFlashChipSize();
    doc["cpu_freq"] = ESP.getCpuFreqMHz();
    doc["clients"] = _wsClients;
    doc["requests"] = _totalRequests;
    
    // ✅ V5.0.22: IP & MAC Address
    if (WiFi.status() == WL_CONNECTED) {
        doc["ip"] = WiFi.localIP().toString();
        doc["mode"] = "STA";
    } else {
        doc["ip"] = WiFi.softAPIP().toString();
        doc["mode"] = "AP";
    }
    doc["mac"] = WiFi.macAddress();
    doc["rssi"] = WiFi.RSSI();
    
    // ✅ V5.0.22: PSRAM Info
    doc["psram_size"] = ESP.getPsramSize();
    doc["psram_free"] = ESP.getFreePsram();
    
    // ✅ V5.0.22: Storage Info (LittleFS)
    doc["storage"]["used"] = LittleFS.usedBytes();
    doc["storage"]["total"] = LittleFS.totalBytes();
    doc["storage"]["free"] = LittleFS.totalBytes() - LittleFS.usedBytes();
    
    // ✅ V5.0.22: Statistics
    #ifdef STORAGE_ENABLED
    if (_storage) {
        doc["stats"]["total_doses"] = _storage->getTotalDoses();
        doc["stats"]["total_volume"] = _storage->getTotalVolumeDosed();
    }
    #endif
    
    // ✅ V5.0.22: NTP Status
    time_t now = time(nullptr);
    doc["ntp"]["synced"] = (now > 1700000000);
    if (now > 1700000000) {
        struct tm* tm = localtime(&now);
        char timeStr[32];
        strftime(timeStr, sizeof(timeStr), "%d.%m.%Y %H:%M:%S", tm);
        doc["ntp"]["time"] = timeStr;
    }
    
    sendJSONResponse(request, doc);
}

// ============================================================
// ✅ V5.0.22-HISTORY: GET /api/history - SENSOR HISTORY ENDPOINT
// ============================================================

void WebServerPWA::handleGetHistory(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    // Check if SensorHistory is attached
    if (!_sensorHistory || !_sensorHistory->isInitialized()) {
        doc["success"] = false;
        doc["error"] = "History system not initialized";
        doc["entries"] = JsonArray();
        sendJSONResponse(request, doc);
        return;
    }
    
    // Get hours parameter (default: 24)
    uint32_t hours = 24;
    if (request->hasParam("hours")) {
        hours = request->getParam("hours")->value().toInt();
        if (hours == 0) hours = 24;
        if (hours > 168) hours = 168;  // Max 7 days
    }
    
    Serial.printf("[History API] Requested %u hours of history\n", hours);
    
    // Calculate max entries based on interval
    uint32_t intervalSec = _sensorHistory->getIntervalMs() / 1000;
    uint32_t maxEntries = (hours * 3600) / intervalSec;
    if (maxEntries > 500) maxEntries = 500;  // Limit for JSON response size
    
    // Allocate buffer for entries
    HistoryEntry* entries = new HistoryEntry[maxEntries];
    if (!entries) {
        doc["success"] = false;
        doc["error"] = "Memory allocation failed";
        sendJSONResponse(request, doc);
        return;
    }
    
    // Get entries
    uint32_t count = _sensorHistory->getEntries(entries, maxEntries, hours);
    
    // Get statistics
    HistoryStats stats = _sensorHistory->getStats(hours);
    
    // Build response
    doc["success"] = true;
    doc["hours"] = hours;
    doc["entryCount"] = count;
    doc["intervalMs"] = _sensorHistory->getIntervalMs();
    doc["totalStored"] = _sensorHistory->getEntryCount();
    
    // Statistics
    JsonObject statsObj = doc["stats"].to<JsonObject>();
    statsObj["ph"]["min"] = stats.phMin;
    statsObj["ph"]["max"] = stats.phMax;
    statsObj["ph"]["avg"] = stats.phAvg;
    statsObj["ec"]["min"] = stats.ecMin;
    statsObj["ec"]["max"] = stats.ecMax;
    statsObj["ec"]["avg"] = stats.ecAvg;
    statsObj["temp"]["min"] = stats.tempMin;
    statsObj["temp"]["max"] = stats.tempMax;
    statsObj["temp"]["avg"] = stats.tempAvg;
    
    // Entries array - downsample if needed for response size
    JsonArray entriesArray = doc["entries"].to<JsonArray>();
    uint32_t step = 1;
    if (count > 200) {
        step = count / 200;  // Limit to ~200 points for charts
    }
    
    for (uint32_t i = 0; i < count; i += step) {
        JsonObject entry = entriesArray.add<JsonObject>();
        entry["t"] = entries[i].timestamp;
        entry["ph"] = round(entries[i].ph * 100) / 100.0;  // 2 decimal places
        entry["ec"] = round(entries[i].ec);                 // Integer µS/cm
        entry["temp"] = round(entries[i].temp * 10) / 10.0; // 1 decimal place
    }
    
    delete[] entries;
    
    Serial.printf("[History API] Returned %u entries (step=%u)\n", entriesArray.size(), step);
    
    sendJSONResponse(request, doc);
}

// ============================================================
// V5.0.24: GET /api/pump/history - PUMP HISTORY ENDPOINT (AutoDosing events)
// ============================================================

void WebServerPWA::handleGetPumpHistory(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    // Check if DosingHistory is attached
    if (!_dosingHistoryStorage || !_dosingHistoryStorage->isInitialized()) {
        doc["success"] = false;
        doc["error"] = "Dosing history not initialized";
        doc["entries"] = JsonArray();
        sendJSONResponse(request, doc);
        return;
    }
    
    // Get hours parameter (default: 24)
    uint32_t hours = 24;
    if (request->hasParam("hours")) {
        hours = request->getParam("hours")->value().toInt();
        if (hours == 0) hours = 24;
        if (hours > 720) hours = 720;  // Max 30 days
    }
    
    Serial.printf("[DosingHistory API] Requested %u hours\n", hours);
    
    // Get stats
    DosingStats stats = _dosingHistoryStorage->getStats(hours);
    DosingStats todayStats = _dosingHistoryStorage->getTodayStats();
    
    // Build response
    doc["success"] = true;
    doc["hours"] = hours;
    doc["totalStored"] = _dosingHistoryStorage->getEntryCount();
    
    // Today's summary
    JsonObject today = doc["today"].to<JsonObject>();
    today["doses"] = todayStats.totalDoses;
    today["volume"] = round(todayStats.totalVolume * 10) / 10.0;
    
    // Overall stats
    JsonObject statsObj = doc["stats"].to<JsonObject>();
    statsObj["totalDoses"] = stats.totalDoses;
    statsObj["totalVolume"] = round(stats.totalVolume * 10) / 10.0;
    
    // Per-pump stats
    JsonArray pumpsArray = doc["pumps"].to<JsonArray>();
    const char* pumpNames[] = {"pH Down", "pH Up", "Base A", "Base B", "Bloom", "CalMag", "Booster", "Wasser"};
    for (int i = 0; i < 8; i++) {
        JsonObject pump = pumpsArray.add<JsonObject>();
        pump["index"] = i;
        pump["name"] = pumpNames[i];
        pump["count"] = stats.pumps[i].count;
        pump["totalMl"] = round(stats.pumps[i].totalMl * 10) / 10.0;
    }
    
    // Get recent entries (max 50)
    DosingEntry* entries = new DosingEntry[50];
    if (entries) {
        uint32_t count = _dosingHistoryStorage->getEntries(entries, 50, hours);
        
        JsonArray entriesArray = doc["entries"].to<JsonArray>();
        for (uint32_t i = 0; i < count; i++) {
            JsonObject entry = entriesArray.add<JsonObject>();
            entry["t"] = entries[i].timestamp;
            entry["p"] = entries[i].pumpIndex;
            entry["name"] = (entries[i].pumpIndex < 8) ? pumpNames[entries[i].pumpIndex] : "?";
            entry["ml"] = round(entries[i].mlDosed * 100) / 100.0;
            entry["ms"] = entries[i].durationMs;
            
            const char* reasons[] = {"Manual", "Auto pH", "Auto EC", "Scheduled", "Ratio"};
            entry["reason"] = (entries[i].reason < 5) ? reasons[entries[i].reason] : "?";
        }
        
        delete[] entries;
    }
    
    sendJSONResponse(request, doc);
}

// ============================================================
// V5.0.24: GET /api/export/sensors - EXPORT SENSOR DATA
// ============================================================

void WebServerPWA::handleGetExportSensors(AsyncWebServerRequest* request) {
    // Get parameters
    uint32_t hours = 168;  // Default 7 days
    String format = "csv";
    
    if (request->hasParam("hours")) {
        hours = request->getParam("hours")->value().toInt();
        if (hours == 0) hours = 168;
        if (hours > 720) hours = 720;
    }
    if (request->hasParam("format")) {
        format = request->getParam("format")->value();
    }
    
    if (!_sensorHistory || !_sensorHistory->isInitialized()) {
        request->send(500, "text/plain", "History not initialized");
        return;
    }
    
    // Calculate entries needed
    uint32_t intervalSec = _sensorHistory->getIntervalMs() / 1000;
    uint32_t maxEntries = (hours * 3600) / intervalSec;
    if (maxEntries > 2000) maxEntries = 2000;
    
    HistoryEntry* entries = new HistoryEntry[maxEntries];
    if (!entries) {
        request->send(500, "text/plain", "Memory error");
        return;
    }
    
    uint32_t count = _sensorHistory->getEntries(entries, maxEntries, hours);
    
    String output;
    output.reserve(count * 50);  // Pre-allocate
    
    if (format == "json") {
        output = "{\"entries\":[";
        for (uint32_t i = 0; i < count; i++) {
            if (i > 0) output += ",";
            char json[100];
            snprintf(json, sizeof(json), 
                "{\"t\":%u,\"ph\":%.2f,\"ec\":%.0f,\"temp\":%.1f}",
                entries[i].timestamp, entries[i].ph, entries[i].ec, entries[i].temp);
            output += json;
        }
        output += "]}";
        
        AsyncWebServerResponse* response = request->beginResponse(200, "application/json", output);
        response->addHeader("Content-Disposition", "attachment; filename=sensors.json");
        request->send(response);
    } else {
        // CSV format
        output = "Timestamp,DateTime,pH,EC,Temp\n";
        for (uint32_t i = 0; i < count; i++) {
            time_t ts = entries[i].timestamp;
            struct tm* tm = localtime(&ts);
            char line[100];
            char dateStr[32];
            strftime(dateStr, sizeof(dateStr), "%Y-%m-%d %H:%M:%S", tm);
            snprintf(line, sizeof(line), "%u,%s,%.2f,%.0f,%.1f\n",
                     entries[i].timestamp, dateStr, 
                     entries[i].ph, entries[i].ec, entries[i].temp);
            output += line;
            
            if (i % 100 == 0) yield();
        }
        
        AsyncWebServerResponse* response = request->beginResponse(200, "text/csv", output);
        response->addHeader("Content-Disposition", "attachment; filename=sensors.csv");
        request->send(response);
    }
    
    delete[] entries;
}

// ============================================================
// V5.0.24: GET /api/export/dosing - EXPORT DOSING DATA
// ============================================================

void WebServerPWA::handleGetExportDosing(AsyncWebServerRequest* request) {
    // Get parameters
    uint32_t hours = 168;  // Default 7 days
    String format = "csv";
    
    if (request->hasParam("hours")) {
        hours = request->getParam("hours")->value().toInt();
        if (hours == 0) hours = 168;
        if (hours > 720) hours = 720;
    }
    if (request->hasParam("format")) {
        format = request->getParam("format")->value();
    }
    
    if (!_dosingHistoryStorage || !_dosingHistoryStorage->isInitialized()) {
        request->send(500, "text/plain", "Dosing history not initialized");
        return;
    }
    
    String output;
    output.reserve(5000);
    
    if (format == "json") {
        _dosingHistoryStorage->exportJSON(output, hours);
        
        AsyncWebServerResponse* response = request->beginResponse(200, "application/json", output);
        response->addHeader("Content-Disposition", "attachment; filename=dosing.json");
        request->send(response);
    } else {
        _dosingHistoryStorage->exportCSV(output, hours);
        
        AsyncWebServerResponse* response = request->beginResponse(200, "text/csv", output);
        response->addHeader("Content-Disposition", "attachment; filename=dosing.csv");
        request->send(response);
    }
}

// ============================================================
// ✅ NEW: GET /api/targets - TARGET VALUES ENDPOINT (V5.0.18-TARGETS)
// ============================================================

void WebServerPWA::handleGetTargets(AsyncWebServerRequest* request) {
    extern SensorData data;
    
    JsonDocument doc;
    
    doc["current"]["ph"] = data.phValue;
    doc["current"]["ec"] = data.ecValue;
    doc["current"]["tds"] = data.tdsValue;
    doc["current"]["temp"] = data.temperature;
    
    if (_dosing) {
        float targetPH = _dosing->getTargetEC() > 0 ? 6.0f : PH_TARGET_DEFAULT; 
        float targetEC = _dosing->getTargetEC();
        float phTolerance = PH_TOLERANCE_DEFAULT;
        float ecTolerance = EC_TOLERANCE_DEFAULT;
        
        doc["ph"]["target"] = targetPH;
        doc["ph"]["tolerance"] = phTolerance;
        doc["ph"]["min"] = targetPH - phTolerance;
        doc["ph"]["max"] = targetPH + phTolerance;
        doc["ph"]["current"] = data.phValue;
        
        float phDiff = abs(data.phValue - targetPH);
        if (phDiff <= phTolerance) {
            doc["ph"]["status"] = "in_range";
            doc["ph"]["status_color"] = "green";
        } else if (phDiff <= phTolerance * 2.0f) {
            doc["ph"]["status"] = "near_range";
            doc["ph"]["status_color"] = "yellow";
        } else {
            doc["ph"]["status"] = "out_of_range";
            doc["ph"]["status_color"] = "red";
        }
        
        doc["ec"]["target"] = targetEC;
        doc["ec"]["tolerance"] = ecTolerance;
        doc["ec"]["min"] = targetEC - ecTolerance;
        doc["ec"]["max"] = targetEC + ecTolerance;
        doc["ec"]["current"] = data.ecValue;
        
        float ecDiff = abs(data.ecValue - targetEC);
        if (ecDiff <= ecTolerance) {
            doc["ec"]["status"] = "in_range";
            doc["ec"]["status_color"] = "green";
        } else if (ecDiff <= ecTolerance * 2.0f) {
            doc["ec"]["status"] = "near_range";
            doc["ec"]["status_color"] = "yellow";
        } else {
            doc["ec"]["status"] = "out_of_range";
            doc["ec"]["status_color"] = "red";
        }
        
        float targetTDS = targetEC * 0.5f;
        float tdsTolerance = ecTolerance * 0.5f;
        doc["tds"]["target"] = targetTDS;
        doc["tds"]["tolerance"] = tdsTolerance;
        doc["tds"]["min"] = targetTDS - tdsTolerance;
        doc["tds"]["max"] = targetTDS + tdsTolerance;
        doc["tds"]["current"] = data.tdsValue;
        
        doc["phase"]["current"] = static_cast<int>(_dosing->getPhase());
        doc["phase"]["day"] = _dosing->getDayOfGrow();
        
        const char* phaseNames[] = {
            "Seedling", "Vegetative", "Early Bloom", 
            "Mid Bloom", "Late Bloom", "Flush"
        };
        int phaseIndex = static_cast<int>(_dosing->getPhase());
        if (phaseIndex >= 0 && phaseIndex < 6) {
            doc["phase"]["name"] = phaseNames[phaseIndex];
        } else {
            doc["phase"]["name"] = "Unknown";
        }
        
        doc["brand"]["current"] = static_cast<int>(_dosing->getBrand());
        
        const char* brandNames[] = {
            "BioBizz", "Advanced Nutrients", "CANNA"
        };
        int brandIndex = static_cast<int>(_dosing->getBrand());
        if (brandIndex >= 0 && brandIndex < 3) {
            doc["brand"]["name"] = brandNames[brandIndex];
        } else {
            doc["brand"]["name"] = "Unknown";
        }
        
        doc["strength"]["current"] = static_cast<int>(_dosing->getStrength());
        const char* strengthNames[] = {"Light", "Normal", "Aggressive"};
        int strengthIndex = static_cast<int>(_dosing->getStrength());
        if (strengthIndex >= 0 && strengthIndex < 3) {
            doc["strength"]["name"] = strengthNames[strengthIndex];
        } else {
            doc["strength"]["name"] = "Normal";
        }
        
        const NutrientRatios::NutrientRatio& ratios = NutrientRatios::getRatio(
            _dosing->getBrand(), 
            _dosing->getPhase()
        );
        
        doc["ratios"]["micro"] = ratios.micro;
        doc["ratios"]["grow"] = ratios.grow;
        doc["ratios"]["bloom"] = ratios.bloom;
        doc["ratios"]["calmag"] = ratios.calmag;
        
        doc["dosing"]["enabled"] = true;
        doc["dosing"]["active"] = _dosing->isDosingActive();
        
    } else {
        doc["ph"]["target"] = PH_TARGET_DEFAULT;
        doc["ph"]["tolerance"] = PH_TOLERANCE_DEFAULT;
        doc["ph"]["min"] = PH_TARGET_DEFAULT - PH_TOLERANCE_DEFAULT;
        doc["ph"]["max"] = PH_TARGET_DEFAULT + PH_TOLERANCE_DEFAULT;
        doc["ph"]["current"] = data.phValue;
        doc["ph"]["status"] = "unknown";
        doc["ph"]["status_color"] = "gray";
        
        doc["ec"]["target"] = EC_TARGET_DEFAULT;
        doc["ec"]["tolerance"] = EC_TOLERANCE_DEFAULT;
        doc["ec"]["min"] = EC_TARGET_DEFAULT - EC_TOLERANCE_DEFAULT;
        doc["ec"]["max"] = EC_TARGET_DEFAULT + EC_TOLERANCE_DEFAULT;
        doc["ec"]["current"] = data.ecValue;
        doc["ec"]["status"] = "unknown";
        doc["ec"]["status_color"] = "gray";
        
        doc["tds"]["target"] = EC_TARGET_DEFAULT * 0.5f;
        doc["tds"]["tolerance"] = EC_TOLERANCE_DEFAULT * 0.5f;
        doc["tds"]["min"] = (EC_TARGET_DEFAULT - EC_TOLERANCE_DEFAULT) * 0.5f;
        doc["tds"]["max"] = (EC_TARGET_DEFAULT + EC_TOLERANCE_DEFAULT) * 0.5f;
        doc["tds"]["current"] = data.tdsValue;
        
        doc["phase"]["current"] = 0;
        doc["phase"]["day"] = 0;
        doc["phase"]["name"] = "Not Set";
        
        doc["brand"]["current"] = 0;
        doc["brand"]["name"] = "Not Set";
        
        doc["strength"]["current"] = 1;
        doc["strength"]["name"] = "Normal";
        
        doc["ratios"]["micro"] = 0.0f;
        doc["ratios"]["grow"] = 0.0f;
        doc["ratios"]["bloom"] = 0.0f;
        doc["ratios"]["calmag"] = 0.0f;
        
        doc["dosing"]["enabled"] = false;
        doc["dosing"]["active"] = false;
        
        doc["warning"] = "Dosing controller not attached - using default values";
    }
    
    doc["timestamp"] = millis();
    
    sendJSONResponse(request, doc);
}

// ============================================================
// POST ENDPOINT HANDLERS - ENHANCED
// ============================================================

void WebServerPWA::handlePostDosingStart(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, data, len);
    
    if (error) {
        sendJSONError(request, 400, "Invalid JSON");
        return;
    }
    
    if (_dosing) {
        bool success = _dosing->executeDosing();
        
        JsonDocument response;
        response["success"] = success;
        response["message"] = success ? "Dosing started" : "Failed to start dosing";
        
        if (success) {
            response["target_ec"] = _dosing->getTargetEC();
            response["phase"] = static_cast<int>(_dosing->getPhase());
        }
        
        sendJSONResponse(request, response);
        
        if (success) {
            broadcastSystemStatus();
        }
    } else {
        sendJSONError(request, 503, "Dosing controller not available");
    }
}

void WebServerPWA::handlePostDosingStop(AsyncWebServerRequest* request) {
    if (_dosing) {
        _dosing->cancelDosing();
        
        JsonDocument doc;
        doc["success"] = true;
        doc["message"] = "Dosing stopped";
        sendJSONResponse(request, doc);
        
        broadcastSystemStatus();
    } else {
        sendJSONError(request, 503, "Dosing controller not available");
    }
}

void WebServerPWA::handlePostPumpControl(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, data, len);
    
    if (error) {
        sendJSONError(request, 400, "Invalid JSON");
        return;
    }
    
    if (!_pumps) {
        sendJSONError(request, 503, "Pump controller not available");
        return;
    }
    
    int pumpId = doc["pump"] | -1;
    bool state = doc["state"] | false;
    float duration = doc["duration"] | 0.0;
    float ml = doc["ml"] | 0.0;
    
    if (pumpId < 0 || pumpId >= 8) {
        sendJSONError(request, 400, "Invalid pump ID (0-7)");
        return;
    }
    
    JsonDocument response;
    
    if (ml > 0) {
        if (_pumps->startDosing(pumpId, ml)) {
            response["success"] = true;
            response["pump"] = pumpId;
            response["mode"] = "dosing";
            response["ml"] = ml;
            response["message"] = "Dosing started";
        } else {
            sendJSONError(request, 500, "Failed to start dosing");
            return;
        }
    } else if (duration > 0) {
        float flowRate = _pumps->getFlowRate(pumpId);
        if (flowRate > 0) {
            float calculatedML = (flowRate / 60.0) * duration;
            if (_pumps->startDosing(pumpId, calculatedML)) {
                response["success"] = true;
                response["pump"] = pumpId;
                response["mode"] = "timed";
                response["duration"] = duration;
                response["ml"] = calculatedML;
                response["message"] = "Timed operation started";
            } else {
                sendJSONError(request, 500, "Failed to start pump");
                return;
            }
        } else {
            sendJSONError(request, 400, "Pump not calibrated (flow rate = 0)");
            return;
        }
    } else {
        if (state) {
            _pumps->startPump(pumpId);
            response["success"] = true;
            response["pump"] = pumpId;
            response["mode"] = "manual";
            response["state"] = true;
            response["message"] = "Pump started";
        } else {
            _pumps->stopPump(pumpId);
            response["success"] = true;
            response["pump"] = pumpId;
            response["mode"] = "manual";
            response["state"] = false;
            response["message"] = "Pump stopped";
        }
    }
    
    sendJSONResponse(request, response);
    broadcastSystemStatus();
}

// ============================================================
// V5.0.22: PUMP CALIBRATION HANDLERS
// ============================================================

void WebServerPWA::handlePostPumpCalibrate(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, data, len);
    
    if (error) {
        sendJSONError(request, 400, "Invalid JSON");
        return;
    }
    
    int pumpId = doc["pump"] | -1;
    float flowRate = doc["flow_rate"] | -1.0f;
    
    // Alternative: Calculate from test run
    float testDuration = doc["test_duration"] | 0.0f;  // seconds
    float measuredML = doc["measured_ml"] | 0.0f;
    
    if (pumpId < 0 || pumpId >= 8) {
        sendJSONError(request, 400, "Invalid pump ID (0-7)");
        return;
    }
    
    // If test data provided, calculate flow rate
    if (testDuration > 0 && measuredML > 0) {
        flowRate = (measuredML / testDuration) * 60.0f;  // Convert to ml/min
    }
    
    if (flowRate <= 0 || flowRate > 500) {
        sendJSONError(request, 400, "Invalid flow rate (must be 0.1-500 ml/min)");
        return;
    }
    
    // Set flow rate on pump controller
    if (_pumps) {
        _pumps->setFlowRate(pumpId, flowRate);
    }
    
    // Also save to storage for persistence across reboots
    #ifdef STORAGE_ENABLED
    if (_storage) {
        _storage->setPumpFlowRate(pumpId, flowRate);
        Serial.printf("[Pump Calibration] Pump %d flow rate saved to NVS: %.2f ml/min\n", pumpId, flowRate);
    }
    #endif
    
    JsonDocument response;
    response["success"] = true;
    response["pump"] = pumpId;
    response["flow_rate"] = flowRate;
    response["message"] = "Pump calibration saved";
    
    logSuccess(String("Pump " + String(pumpId) + " calibrated: " + String(flowRate, 2) + " ml/min").c_str());
    
    sendJSONResponse(request, response);
}

void WebServerPWA::handleGetPumpFlowRates(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    for (int i = 0; i < 8; i++) {
        float flowRate = 100.0f;  // Default 100 ml/min
        
        // Get from PumpController (runtime values)
        if (_pumps) {
            flowRate = _pumps->getFlowRate(i);
        }
        
        // Fallback to storage if pump returns 0
        #ifdef STORAGE_ENABLED
        if (_storage && flowRate <= 0) {
            flowRate = _storage->getPumpFlowRate(i);
        }
        #endif
        
        doc["pumps"][i]["id"] = i;
        doc["pumps"][i]["flow_rate"] = flowRate;
    }
    
    doc["success"] = true;
    sendJSONResponse(request, doc);
}

// ============================================================
// V5.0.22: DOSING MODE & EXECUTION HANDLERS
// ============================================================

void WebServerPWA::handleGetDosingMode(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    const char* modeNames[] = {"water_change", "top_off", "flush"};
    const char* modeDescriptions[] = {
        "Full nutrient dosing for water change",
        "EC-based top-off dosing",
        "No nutrients - flush only"
    };
    
    doc["mode"] = modeNames[_dosingMode];
    doc["mode_index"] = _dosingMode;
    doc["description"] = modeDescriptions[_dosingMode];
    doc["success"] = true;
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handlePostDosingMode(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, data, len);
    
    if (error) {
        sendJSONError(request, 400, "Invalid JSON");
        return;
    }
    
    // Accept mode as string or index
    if (doc["mode"].is<const char*>()) {
        String mode = doc["mode"].as<const char*>();
        if (mode == "water_change") _dosingMode = 0;
        else if (mode == "top_off") _dosingMode = 1;
        else if (mode == "flush") _dosingMode = 2;
        else {
            sendJSONError(request, 400, "Invalid mode (water_change, top_off, flush)");
            return;
        }
    } else {
        int modeIndex = doc["mode"] | -1;
        if (modeIndex < 0 || modeIndex > 2) {
            sendJSONError(request, 400, "Invalid mode index (0-2)");
            return;
        }
        _dosingMode = modeIndex;
    }
    
    const char* modeNames[] = {"water_change", "top_off", "flush"};
    
    JsonDocument response;
    response["success"] = true;
    response["mode"] = modeNames[_dosingMode];
    response["mode_index"] = _dosingMode;
    
    logInfo(String("Dosing mode set to: " + String(modeNames[_dosingMode])).c_str());
    
    sendJSONResponse(request, response);
}

void WebServerPWA::handlePostDosingExecute(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, data, len);
    
    if (error) {
        sendJSONError(request, 400, "Invalid JSON");
        return;
    }
    
    if (!_pumps) {
        sendJSONError(request, 503, "Pump controller not available");
        return;
    }
    
    // Get dosing amounts from request
    float baseA = doc["baseA_ml"] | 0.0f;
    float baseB = doc["baseB_ml"] | 0.0f;
    float additive = doc["additive_ml"] | 0.0f;
    float phDown = doc["phDown_ml"] | 0.0f;
    float phUp = doc["phUp_ml"] | 0.0f;
    float calMag = doc["calMag_ml"] | 0.0f;
    float booster = doc["booster_ml"] | 0.0f;
    
    // Read current sensor values for logging
    float ecBefore = 0, phBefore = 0;
    if (_ecSensor) ecBefore = _ecSensor->read(25.0f);
    if (_phSensor) phBefore = _phSensor->read(25.0f);
    
    // Start dosing pumps (sequential with delays would be better, but async for now)
    int dosedCount = 0;
    
    // Pump mapping: 0=pH Down, 1=pH Up, 2=Base A, 3=Base B, 4=Bloom, 5=CalMag, 6=Booster
    if (baseA > 0 && _pumps->startDosing(2, baseA)) dosedCount++;
    if (baseB > 0 && _pumps->startDosing(3, baseB)) dosedCount++;
    if (additive > 0 && _pumps->startDosing(4, additive)) dosedCount++;
    if (calMag > 0 && _pumps->startDosing(5, calMag)) dosedCount++;
    if (booster > 0 && _pumps->startDosing(6, booster)) dosedCount++;
    if (phDown > 0 && _pumps->startDosing(0, phDown)) dosedCount++;
    if (phUp > 0 && _pumps->startDosing(1, phUp)) dosedCount++;
    
    // Add to history
    DosingHistoryEntry entry;
    entry.timestamp = millis() / 1000;
    entry.mode = _dosingMode;
    entry.baseA_ml = baseA;
    entry.baseB_ml = baseB;
    entry.additive_ml = additive;
    entry.phDown_ml = phDown;
    entry.phUp_ml = phUp;
    entry.ecBefore = ecBefore;
    entry.ecAfter = 0;  // Will be updated later
    entry.phBefore = phBefore;
    entry.phAfter = 0;
    
    _dosingHistory[_dosingHistoryIndex] = entry;
    _dosingHistoryIndex = (_dosingHistoryIndex + 1) % MAX_DOSING_HISTORY;
    if (_dosingHistoryCount < MAX_DOSING_HISTORY) _dosingHistoryCount++;
    
    float totalML = baseA + baseB + additive + phDown + phUp + calMag + booster;
    
    JsonDocument response;
    response["success"] = true;
    response["pumps_started"] = dosedCount;
    response["total_ml"] = totalML;
    response["baseA_ml"] = baseA;
    response["baseB_ml"] = baseB;
    response["additive_ml"] = additive;
    response["phDown_ml"] = phDown;
    response["phUp_ml"] = phUp;
    response["calMag_ml"] = calMag;
    response["booster_ml"] = booster;
    response["ec_before"] = ecBefore;
    response["ph_before"] = phBefore;
    response["message"] = "Dosing started";
    
    logSuccess(String("Dosing executed: " + String(totalML, 1) + " ml total").c_str());
    
    sendJSONResponse(request, response);
    broadcastSystemStatus();
}

void WebServerPWA::handleGetDosingHistory(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    const char* modeNames[] = {"water_change", "top_off", "flush"};
    
    doc["success"] = true;
    doc["count"] = _dosingHistoryCount;
    
    JsonArray entries = doc["entries"].to<JsonArray>();
    
    // Return history from newest to oldest
    for (int i = 0; i < _dosingHistoryCount; i++) {
        int index = (_dosingHistoryIndex - 1 - i + MAX_DOSING_HISTORY) % MAX_DOSING_HISTORY;
        DosingHistoryEntry& entry = _dosingHistory[index];
        
        JsonObject obj = entries.add<JsonObject>();
        obj["timestamp"] = entry.timestamp;
        obj["mode"] = modeNames[entry.mode];
        obj["baseA_ml"] = entry.baseA_ml;
        obj["baseB_ml"] = entry.baseB_ml;
        obj["additive_ml"] = entry.additive_ml;
        obj["phDown_ml"] = entry.phDown_ml;
        obj["phUp_ml"] = entry.phUp_ml;
        obj["total_ml"] = entry.baseA_ml + entry.baseB_ml + entry.additive_ml + 
                          entry.phDown_ml + entry.phUp_ml;
        obj["ec_before"] = entry.ecBefore;
        obj["ph_before"] = entry.phBefore;
    }
    
    sendJSONResponse(request, doc);
}

// ============================================================
// PUT ENDPOINT HANDLERS - ENHANCED
// ============================================================

void WebServerPWA::handlePutSettings(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, data, len);
    
    if (error) {
        sendJSONError(request, 400, "Invalid JSON");
        return;
    }
    
    bool updated = false;
    
    #ifdef STORAGE_ENABLED
    if (_storage) {
        if (!doc["ph_target"].isNull()) {
            float phTarget = doc["ph_target"];
            if (phTarget >= 4.0 && phTarget <= 8.0) {
                _storage->setPHTarget(phTarget);
                updated = true;
            }
        }
        
        if (!doc["ec_target"].isNull()) {
            float ecTarget = doc["ec_target"];
            if (ecTarget < 10.0f) {
                ecTarget = ecTarget * 1000.0f;
            }
            if (ecTarget >= 100 && ecTarget <= 5000) {
                _storage->setECTarget(ecTarget);
                Serial.printf("[API] EC target updated: %.0f µS/cm\n", ecTarget);
                updated = true;
            }
        }
        
        if (!doc["temp_offset"].isNull()) {
            float tempOffset = doc["temp_offset"];
            _storage->setTempOffset(tempOffset);
            updated = true;
        }
        
        if (!doc["reservoir_volume"].isNull()) {
            float volume = doc["reservoir_volume"];
            if (volume > 0 && volume <= 200) {
                _storage->setReservoirVolume(volume);
                if (_reservoir) {
                    _reservoir->setMaxVolume(volume);
                }
                updated = true;
            }
        }
        
        if (!doc["recipe_brand"].isNull()) {
            int brand = doc["recipe_brand"];
            if (brand >= 0 && brand <= 3) {
                _storage->setRecipeBrand(static_cast<RecipeBrand>(brand));
                if (_dosing) {
                    _dosing->setBrand(static_cast<RecipeBrand>(brand));
                }
                updated = true;
            }
        }
        
        if (!doc["recipe_strength"].isNull()) {
            int strength = doc["recipe_strength"];
            if (strength >= 0 && strength <= 2) {
                _storage->setRecipeStrength(static_cast<RecipeStrength>(strength));
                updated = true;
            }
        }
        
        if (!doc["day_of_grow"].isNull()) {
            uint16_t day = doc["day_of_grow"];
            if (day > 0 && day <= 365) {
                _storage->setDayOfGrow(day);
                if (_dosing) {
                    _dosing->setDayOfGrow(day);
                }
                updated = true;
            }
        }
        
        if (!doc["tank_volume"].isNull()) {
            float volume = doc["tank_volume"];
            if (volume >= 1.0 && volume <= 1000.0) {
                _storage->setReservoirVolume(volume);
                if (_dosing) {
                    _dosing->setManualVolume(volume);
                }
                if (_reservoir) {
                    _reservoir->setMaxVolume(volume);
                }
                updated = true;
                Serial.printf("[Settings API] Tank volume set to: %.1f L\n", volume);
            }
        }
        
        if (!doc["grow_preset"].isNull()) {
            const char* preset = doc["grow_preset"];
            if (preset && strlen(preset) > 0 && strlen(preset) < 32) {
                _storage->setGrowPreset(preset);
                updated = true;
                Serial.printf("[Settings API] Grow preset set to: %s\n", preset);
            }
        }
        
        if (!doc["seedling_days"].isNull()) {
            uint8_t days = doc["seedling_days"];
            if (days <= 30) {
                _storage->setSeedlingDays(days);
                updated = true;
            }
        }
        
        if (!doc["vegi_days"].isNull()) {
            uint8_t days = doc["vegi_days"];
            if (days <= 60) {
                _storage->setVegiDays(days);
                updated = true;
            }
        }
        
        if (!doc["bloom_days"].isNull()) {
            uint8_t days = doc["bloom_days"];
            if (days >= 21 && days <= 120) {
                _storage->setBloomDays(days);
                updated = true;
            }
        }
    }
    #endif
    
    JsonDocument response;
    if (updated) {
        response["success"] = true;
        response["message"] = "Settings updated successfully";
    } else {
        response["success"] = false;
        response["message"] = "No valid settings to update or storage not available";
    }
    
    sendJSONResponse(request, response);
    
    if (updated) {
        broadcastSystemStatus();
    }
}

void WebServerPWA::handlePutTargets(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, data, len);
    
    if (error) {
        sendJSONError(request, 400, "Invalid JSON");
        return;
    }
    
    bool updated = false;
    
    #ifdef STORAGE_ENABLED
    if (_storage) {
        if (!doc["ph_target"].isNull()) {
            float phTarget = doc["ph_target"];
            if (phTarget >= 4.0 && phTarget <= 8.0) {
                _storage->setPHTarget(phTarget);
                updated = true;
            }
        }
        
        if (!doc["ec_target"].isNull()) {
            float ecTarget = doc["ec_target"];
            if (ecTarget < 10.0f) {
                ecTarget = ecTarget * 1000.0f;
            }
            if (ecTarget >= 100 && ecTarget <= 5000) {
                _storage->setECTarget(ecTarget);
                Serial.printf("[API] EC target updated: %.0f µS/cm\n", ecTarget);
                updated = true;
            }
        }
    }
    #endif
    
    JsonDocument response;
    response["success"] = updated;
    response["message"] = updated ? "Targets updated successfully" : "Invalid target values or storage not available";
    
    sendJSONResponse(request, response);
    
    if (updated) {
        broadcastSystemStatus();
    }
}

// ============================================================
// WEBSOCKET SETUP
// ============================================================

void WebServerPWA::setupWebSocket() {
    Serial.println("[WebSocket] Setting up WebSocket server...");
    delay(50);
    Serial.flush();
    
    _ws->onEvent([this](AsyncWebSocket* server, AsyncWebSocketClient* client, 
                       AwsEventType type, void* arg, uint8_t* data, size_t len) {
        this->onWebSocketEvent(server, client, type, arg, data, len);
    });
    
    delay(50);
    Serial.println("[WebSocket] WebSocket server configured");
    Serial.flush();
    delay(50);
}

void WebServerPWA::onWebSocketEvent(AsyncWebSocket* server, AsyncWebSocketClient* client, 
                                    AwsEventType type, void* arg, uint8_t* data, size_t len) {
    switch (type) {
        case WS_EVT_CONNECT:
            Serial.printf("[WebSocket] Client #%u connected from %s\n", 
                         client->id(), client->remoteIP().toString().c_str());
            _wsClients++;
            {
                JsonDocument doc;
                doc["type"] = "connected";
                doc["client_id"] = client->id();
                doc["message"] = "Connected to WaterNode V5.0";
                doc["firmware"] = FIRMWARE_VERSION;
                sendWebSocketJSON(client, doc);
            }
            broadcastSystemStatus();
            break;
            
        case WS_EVT_DISCONNECT:
            Serial.printf("[WebSocket] Client #%u disconnected\n", client->id());
            if (_wsClients > 0) _wsClients--;
            break;
            
        case WS_EVT_DATA:
            handleWebSocketMessage(client, data, len);
            break;
            
        case WS_EVT_PONG:
            Serial.printf("[WebSocket] Pong from client #%u\n", client->id());
            break;
            
        case WS_EVT_ERROR:
            Serial.printf("[WebSocket] Error from client #%u\n", client->id());
            break;
    }
}

void WebServerPWA::handleWebSocketMessage(AsyncWebSocketClient* client, uint8_t* data, size_t len) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, data, len);
    
    if (error) {
        Serial.println("[WebSocket] Failed to parse message");
        return;
    }
    
    const char* type = doc["type"] | "";
    
    if (strcmp(type, "get_sensors") == 0) {
        broadcastSensorData();
    } else if (strcmp(type, "get_status") == 0) {
        broadcastSystemStatus();
    } else if (strcmp(type, "ping") == 0) {
        JsonDocument response;
        response["type"] = "pong";
        response["timestamp"] = millis();
        sendWebSocketJSON(client, response);
    }
    else if (strcmp(type, "terminal_command") == 0) {
        const char* cmd = doc["command"] | "";
        
        if (strcmp(cmd, "SAVE PH") == 0) {
            #ifdef STORAGE_ENABLED
            if (_storage && _phSensor) {
                if (_phSensor->getIsCalibrated()) {
                    _phSensor->saveToStorage(_storage);
                    logSuccess("✅ pH calibration saved to NVS!");
                    Serial.println("[Terminal] pH calibration saved");
                } else {
                    logError("❌ Cannot save - pH sensor not calibrated!");
                }
            } else {
                logError("❌ Storage or pH sensor not available!");
            }
            #else
            logError("❌ Storage not enabled in firmware!");
            #endif
        }
        else if (strcmp(cmd, "LOAD PH") == 0) {
            #ifdef STORAGE_ENABLED
            if (_storage && _phSensor) {
                _phSensor->loadFromStorage(_storage);
                if (_phSensor->getIsCalibrated()) {
                    logSuccess("✅ pH calibration loaded from NVS!");
                    Serial.printf("[Terminal] pH loaded: 7.00=%.1fmV, 4.01=%.1fmV\n",
                                _phSensor->getCal7V(), _phSensor->getCal4V());
                } else {
                    logWarning("⚠️ No pH calibration found in NVS");
                }
            } else {
                logError("❌ Storage or pH sensor not available!");
            }
            #else
            logError("❌ Storage not enabled in firmware!");
            #endif
        }
        else if (strcmp(cmd, "SAVE EC") == 0) {
            #ifdef STORAGE_ENABLED
            if (_storage && _ecSensor) {
                if (_ecSensor->getIsCalibrated()) {
                    _ecSensor->saveToStorage(_storage);
                    logSuccess("✅ EC calibration saved to NVS!");
                    Serial.println("[Terminal] EC calibration saved");
                } else {
                    logError("❌ Cannot save - EC sensor not calibrated!");
                }
            } else {
                logError("❌ Storage or EC sensor not available!");
            }
            #else
            logError("❌ Storage not enabled in firmware!");
            #endif
        }
        else if (strcmp(cmd, "LOAD EC") == 0) {
            #ifdef STORAGE_ENABLED
            if (_storage && _ecSensor) {
                _ecSensor->loadFromStorage(_storage);
                if (_ecSensor->getIsCalibrated()) {
                    logSuccess("✅ EC calibration loaded from NVS!");
                    Serial.printf("[Terminal] EC loaded: 1413=%.1fmV, K=%.3f\n",
                                _ecSensor->getCal1413V(), _ecSensor->getKValue());
                } else {
                    logWarning("⚠️ No EC calibration found in NVS");
                }
            } else {
                logError("❌ Storage or EC sensor not available!");
            }
            #else
            logError("❌ Storage not enabled in firmware!");
            #endif
        }
        else if (strcmp(cmd, "STATUS") == 0) {
            logInfo("📊 Calibration Status:");
            
            if (_phSensor) {
                if (_phSensor->getIsCalibrated()) {
                    char msg[150];
                    snprintf(msg, sizeof(msg), "  pH: ✅ CALIBRATED (Slope: %.1f%%)",
                            _phSensor->calculateSlope());
                    logSuccess(msg);
                } else {
                    logWarning("  pH: ⚠️ NOT CALIBRATED");
                }
            }
            
            if (_ecSensor) {
                if (_ecSensor->getIsCalibrated()) {
                    char msg[150];
                    snprintf(msg, sizeof(msg), "  EC: ✅ CALIBRATED (K-factor: %.3f)",
                            _ecSensor->getKValue());
                    logSuccess(msg);
                } else {
                    logWarning("  EC: ⚠️ NOT CALIBRATED");
                }
            }
        }
        else if (strcmp(cmd, "NVS DUMP") == 0) {
            #ifdef STORAGE_ENABLED
            logInfo("📦 Dumping NVS storage...");
            
            Preferences prefs;
            if (prefs.begin("waternode", true)) {
                float ec_lowPt = prefs.getFloat("ec_lowPt", -999.0f);
                float ec_lowVal = prefs.getFloat("ec_lowVal", -999.0f);
                
                char msg[200];
                snprintf(msg, sizeof(msg), "EC: lowPt=%.3f, lowVal=%.3f", ec_lowPt, ec_lowVal);
                logInfo(msg);
                
                float ph_lowPt = prefs.getFloat("ph_lowPt", -999.0f);
                float ph_lowVal = prefs.getFloat("ph_lowVal", -999.0f);
                float ph_highPt = prefs.getFloat("ph_highPt", -999.0f);
                float ph_highVal = prefs.getFloat("ph_highVal", -999.0f);
                
                snprintf(msg, sizeof(msg), "pH: lowPt=%.3f, lowVal=%.3f, highPt=%.3f, highVal=%.3f", 
                        ph_lowPt, ph_lowVal, ph_highPt, ph_highVal);
                logInfo(msg);
                
                prefs.end();
            } else {
                logError("❌ Failed to open NVS!");
            }
            #else
            logError("❌ Storage not enabled!");
            #endif
        }
        else if (strcmp(cmd, "NVS TEST") == 0) {
            #ifdef STORAGE_ENABLED
            logInfo("🧪 Testing NVS...");
            
            Preferences prefs;
            if (prefs.begin("waternode", false)) {
                float testValue = 123.456f;
                prefs.putFloat("test_key", testValue);
                float readValue = prefs.getFloat("test_key", -999.0f);
                
                char msg[100];
                snprintf(msg, sizeof(msg), "Write: %.3f, Read: %.3f", testValue, readValue);
                logInfo(msg);
                
                if (fabs(readValue - testValue) < 0.001f) {
                    logSuccess("✅ NVS works!");
                } else {
                    logError("❌ NVS FAILED!");
                }
                
                prefs.remove("test_key");
                prefs.end();
            }
            #else
            logError("❌ Storage not enabled!");
            #endif
        }
        else if (strcmp(cmd, "HELP") == 0) {
            logInfo("🔧 Available Terminal Commands:");
            logInfo("  SAVE PH   - Save pH calibration to NVS");
            logInfo("  LOAD PH   - Load pH calibration from NVS");
            logInfo("  SAVE EC   - Save EC calibration to NVS");
            logInfo("  LOAD EC   - Load EC calibration from NVS");
            logInfo("  NVS DUMP  - Show all NVS values");
            logInfo("  NVS TEST  - Test NVS write/read");
            logInfo("  STATUS    - Show calibration status");
            logInfo("  HELP      - Show this help");
        }
        else {
            char msg[100];
            snprintf(msg, sizeof(msg), "❌ Unknown command: %s (type HELP for commands)", cmd);
            logError(msg);
        }
    }
}

// ============================================================
// WEBSOCKET BROADCASTING - ENHANCED
// ============================================================

void WebServerPWA::broadcastSensorData() {
    if (_wsClients == 0) return;
    
    extern SensorData data;
    
    JsonDocument doc;
    doc["type"] = "sensor_update";
    doc["timestamp"] = millis();
    
    if (_phSensor && _tempSensor) {
        doc["data"]["ph"] = (double)data.phValue;
    }
    
    if (_ecSensor && _tempSensor) {
        doc["data"]["ec"] = (double)data.ecValue;
        doc["data"]["tds"] = (double)data.tdsValue;
        doc["data"]["temp"] = (double)data.temperature;
    }
    
    if (_floatSensors) {
        FloatState level = _floatSensors->getLevel();
        doc["data"]["floats"]["low"] = (level >= FLOAT_LOW);
        doc["data"]["floats"]["mid"] = (level >= FLOAT_MEDIUM);
        doc["data"]["floats"]["high"] = (level >= FLOAT_HIGH);
    }
    
    // V5.0.25: Include UmweltNode environmental data
    if (_espNow && _espNow->isUmweltOnline()) {
        const UmweltData& um = _espNow->getUmweltData();
        doc["umwelt"]["online"] = true;
        doc["umwelt"]["temp"] = (double)um.temperature;
        doc["umwelt"]["hum"] = (double)um.humidity;
        doc["umwelt"]["vpd"] = (double)um.vpd;
        doc["umwelt"]["leafTemp"] = (double)um.leafTemp;
        doc["umwelt"]["leafDiff"] = (double)um.leafTempDiff;
        doc["umwelt"]["lux"] = (double)um.lux;
        doc["umwelt"]["ppfd"] = (double)um.ppfd;
        doc["umwelt"]["dli"] = (double)um.dli;
        doc["umwelt"]["co2"] = (double)um.co2;
        doc["umwelt"]["airQuality"] = um.airQuality;
        doc["umwelt"]["rssi"] = um.rssi;
    } else {
        doc["umwelt"]["online"] = false;
    }
    
    // V5.0.27: Light Node data
    if (_espNow && _espNow->isLightOnline()) {
        const LightData& lt = _espNow->getLightData();
        doc["light"]["online"] = true;
        doc["light"]["mainOn"] = lt.mainLightOn;
        doc["light"]["brightness"] = lt.brightness;
        doc["light"]["phase"] = lt.phase;
        doc["light"]["photoperiod"] = lt.photoperiod;
        doc["light"]["uvOn"] = lt.uvOn;
        doc["light"]["irOn"] = lt.irOn;
        doc["light"]["ozoneOn"] = lt.ozoneOn;
        doc["light"]["mode"] = lt.mode;
        doc["light"]["dli"] = lt.dli;
        doc["light"]["kwh"] = lt.kwh;
    } else {
        doc["light"]["online"] = false;
    }
    
    broadcastWebSocketJSON(doc);
}

void WebServerPWA::broadcastSystemStatus() {
    if (_wsClients == 0) return;
    
    extern SensorData data;
    
    JsonDocument doc;
    doc["type"] = "system_status";
    
    if (_phSensor && _ecSensor && _tempSensor) {
        doc["sensors"]["ph"] = data.phValue;
        doc["sensors"]["ec"] = data.ecValue;
        doc["sensors"]["temp"] = data.temperature;
        doc["sensors"]["tds"] = data.tdsValue;
    }
    
    doc["system"]["uptime"] = millis() / 1000;
    doc["system"]["free_heap"] = ESP.getFreeHeap();
    
    // ✅ V5.0.22: Add IP and MAC to WebSocket updates
    if (WiFi.status() == WL_CONNECTED) {
        doc["system"]["ip"] = WiFi.localIP().toString();
    } else {
        doc["system"]["ip"] = WiFi.softAPIP().toString();
    }
    doc["system"]["mac"] = WiFi.macAddress();
    
    if (_wifi) {
        doc["system"]["wifi_rssi"] = _wifi->getRSSI();
    } else {
        doc["system"]["wifi_rssi"] = WiFi.RSSI();
    }
    
    if (_pumps) {
        int active = 0;
        for (int i = 0; i < 8; i++) {
            if (_pumps->isPumpRunning(i)) active++;
        }
        doc["system"]["active_pumps"] = active;
    }
    
    if (_dosing) {
        doc["system"]["dosing_active"] = _dosing->isDosingActive();
    }
    
    doc["timestamp"] = millis();
    
    broadcastWebSocketJSON(doc);
}

void WebServerPWA::broadcastDosingProgress(uint8_t pump, float ml_dosed, float ml_total) {
    if (_wsClients == 0) return;
    
    JsonDocument doc;
    doc["type"] = "dosing_progress";
    doc["pump"] = pump;
    doc["dosed"] = ml_dosed;
    doc["total"] = ml_total;
    doc["progress"] = (ml_total > 0) ? (ml_dosed / ml_total * 100.0) : 0;
    doc["timestamp"] = millis();
    
    broadcastWebSocketJSON(doc);
}

void WebServerPWA::broadcastAlert(const char* level, const char* message) {
    if (_wsClients == 0) return;
    
    JsonDocument doc;
    doc["type"] = "alert";
    doc["level"] = level;
    doc["message"] = message;
    doc["timestamp"] = millis();
    
    broadcastWebSocketJSON(doc);
}

// ============================================================
// TERMINAL / DEBUG LOGGING
// ============================================================

void WebServerPWA::sendTerminalLog(const char* level, const char* message) {
    if (_wsClients == 0) return;
    
    JsonDocument doc;
    doc["type"] = "log";
    doc["level"] = level;
    doc["message"] = message;
    doc["timestamp"] = millis();
    
    broadcastWebSocketJSON(doc);
    
    Serial.printf("[%s] %s\n", level, message);
}

void WebServerPWA::logInfo(const char* message) {
    sendTerminalLog("INFO", message);
}

void WebServerPWA::logDebug(const char* message) {
    sendTerminalLog("DEBUG", message);
}

void WebServerPWA::logWarning(const char* message) {
    sendTerminalLog("WARNING", message);
}

void WebServerPWA::logError(const char* message) {
    sendTerminalLog("ERROR", message);
}

void WebServerPWA::logSuccess(const char* message) {
    sendTerminalLog("SUCCESS", message);
}

// ============================================================
// HELPER FUNCTIONS
// ============================================================

void WebServerPWA::sendJSONResponse(AsyncWebServerRequest* request, JsonDocument& doc) {
    Serial.println("[WebServer] 📤 sendJSONResponse() called");
    
    String output;
    serializeJson(doc, output);
    
    Serial.printf("[WebServer] 📤 JSON length: %d bytes\n", output.length());
    Serial.printf("[WebServer] 📤 JSON content: %s\n", output.c_str());
    
    AsyncWebServerResponse* response = request->beginResponse(200, "application/json", output);
    
    if (_corsEnabled) {
        addCORSHeaders(response);
    }
    
    request->send(response);
    Serial.println("[WebServer] ✅ Response sent successfully!");
}

void WebServerPWA::sendJSONError(AsyncWebServerRequest* request, int code, const char* message) {
    JsonDocument doc;
    doc["error"] = message;
    doc["code"] = code;
    
    String output;
    serializeJson(doc, output);
    
    AsyncWebServerResponse* response = request->beginResponse(code, "application/json", output);
    
    if (_corsEnabled) {
        addCORSHeaders(response);
    }
    
    request->send(response);
}

bool WebServerPWA::checkAuthentication(AsyncWebServerRequest* request) {
    if (!_authEnabled) return true;
    
    if (!request->authenticate(_authUser, _authPass)) {
        request->requestAuthentication();
        return false;
    }
    
    return true;
}

void WebServerPWA::addCORSHeaders(AsyncWebServerResponse* response) {
    response->addHeader("Access-Control-Allow-Origin", "*");
    response->addHeader("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
    response->addHeader("Access-Control-Allow-Headers", "Content-Type, Authorization");
}

String WebServerPWA::getContentType(const String& filename) {
    if (filename.endsWith(".html")) return "text/html";
    else if (filename.endsWith(".css")) return "text/css";
    else if (filename.endsWith(".js")) return "application/javascript";
    else if (filename.endsWith(".json")) return "application/json";
    else if (filename.endsWith(".png")) return "image/png";
    else if (filename.endsWith(".jpg")) return "image/jpeg";
    else if (filename.endsWith(".gif")) return "image/gif";
    else if (filename.endsWith(".svg")) return "image/svg+xml";
    else if (filename.endsWith(".ico")) return "image/x-icon";
    return "text/plain";
}

void WebServerPWA::sendWebSocketJSON(AsyncWebSocketClient* client, JsonDocument& doc) {
    String output;
    serializeJson(doc, output);
    client->text(output);
}

void WebServerPWA::broadcastWebSocketJSON(JsonDocument& doc) {
    String output;
    serializeJson(doc, output);
    _ws->textAll(output);
}

// ============================================================================
// pH CALIBRATION HANDLERS
// ============================================================================

void WebServerPWA::handleGetPHCalStatus(AsyncWebServerRequest* request) {
    if(!_phSensor) {
        sendJSONError(request, 500, "pH sensor not available");
        return;
    }
    
    JsonDocument doc;
    auto status = _phSensor->getCalibrationStatus();
    
    doc["isCalibrated"] = status.isCalibrated;
    doc["cal7Voltage"] = status.cal7Voltage;
    doc["cal4Voltage"] = status.cal4Voltage;
    doc["slopePercent"] = status.slopePercent;
    doc["lastCalibration"] = status.lastCalibration;
    
    if(status.slopePercent >= 95.0f && status.slopePercent <= 105.0f) {
        doc["quality"] = "excellent";
    } else if(status.slopePercent >= 90.0f && status.slopePercent <= 110.0f) {
        doc["quality"] = "good";
    } else {
        doc["quality"] = "poor";
    }
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handleGetPHCalLive(AsyncWebServerRequest* request) {
    if(!_phSensor) {
        sendJSONError(request, 500, "pH sensor not available");
        return;
    }
    
    JsonDocument doc;
    
    float temperature = 25.0f;
    if (_tempSensor) {
        float temp = _tempSensor->read();
        if (temp > -50.0f && temp < 100.0f) {
            temperature = temp;
        } else {
            logWarning("Temperature sensor error - using 25°C default");
        }
    }
    
    _phSensor->addCalibrationReading();
    
    float voltageV = _phSensor->getRawVoltage();
    
    if (isnan(voltageV) || isinf(voltageV) || voltageV < 0.0f || voltageV > 5.0f) {
        logWarning("Invalid pH voltage reading - sensor may not be connected");
        voltageV = 2.0f;
    }
    
    float phValue = _phSensor->read(temperature);
    
    if (isnan(phValue) || isinf(phValue) || phValue < 0.0f || phValue > 14.0f) {
        logWarning("Invalid pH reading - using default");
        phValue = 7.0f;
    }
    
    float stability = _phSensor->getStability();
    
    if ((isnan(phValue) || phValue < 0.0f || phValue > 14.0f) && 
        voltageV > 0.5f && voltageV < 3.0f) {
        stability = 85.0f;
        Serial.println("[pH Cal] Using voltage-based stability estimate (sensor uncalibrated)");
    }
    
    if (isnan(stability) || isinf(stability) || stability < 0.0f || stability > 100.0f) {
        stability = 0.0f;
    }
    
    doc["voltage"] = voltageV;
    doc["voltage_V"] = voltageV;
    doc["ph"] = phValue;
    doc["temperature"] = temperature;
    doc["stability"] = stability;
    doc["isStable"] = (stability > 80.0f);
    doc["timestamp"] = millis();
    doc["sensor_connected"] = (voltageV > 0.5f && voltageV < 3.0f);
    
    Serial.printf("[pH Cal Live] V=%.4fV, pH=%.2f, T=%.1f°C, Stability=%.1f%%\n", 
                  voltageV, phValue, temperature, stability);
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handlePostPHCalStart(AsyncWebServerRequest* request) {
    Serial.println("╔══════════════════════════════════════════════════════╗");
    Serial.println("║   handlePostPHCalStart() FUNCTION ENTERED!          ║");
    Serial.println("╚══════════════════════════════════════════════════════╝");
    Serial.flush();
    
    Serial.println("[WebServer] 🧪 pH Calibration Start requested");
    
    if(!_phSensor) {
        Serial.println("[WebServer] [ERR] ERROR: pH sensor not available!");
        sendJSONError(request, 500, "pH sensor not available");
        return;
    }
    
    Serial.println("[WebServer] [OK] pH sensor available, starting calibration session...");
    _phSensor->startCalibrationSession();
    logInfo("pH calibration session started");
    
    JsonDocument doc;
    doc["success"] = true;
    doc["message"] = "Calibration session started";
    
    Serial.println("[WebServer] [OK] Sending JSON response...");
    sendJSONResponse(request, doc);
    Serial.println("[WebServer] [OK] pH calibration session response sent!");
}

void WebServerPWA::handlePostPHCalPoint(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    esp_task_wdt_reset();
    
    if(!_phSensor) {
        sendJSONError(request, 500, "pH sensor not available");
        return;
    }
    
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, data, len);
    
    if(error) {
        sendJSONError(request, 400, "Invalid JSON");
        return;
    }
    
    int point = 0;
    if (doc["point"].is<const char*>()) {
        const char* pointStr = doc["point"];
        if (strcmp(pointStr, "mid") == 0) {
            point = 1;
        } else if (strcmp(pointStr, "low") == 0) {
            point = 2;
        }
    } else {
        point = doc["point"] | 0;
    }
    
    float voltage = doc["voltage"] | 0.0f;
    float temperature = _tempSensor ? _tempSensor->read() : 25.0f;
    
    esp_task_wdt_reset();
    
    if(point == 1) {
        _phSensor->calibratePoint(voltage, 7.0f, temperature, _storage);
        logSuccess("pH 7.00 calibration point saved");
    } else if(point == 2) {
        _phSensor->calibratePoint(voltage, 4.01f, temperature, _storage);
        logSuccess("pH 4.01 calibration point saved");
    } else {
        sendJSONError(request, 400, "Invalid point value - use 'mid'/1 for pH 7 or 'low'/2 for pH 4");
        return;
    }
    
    esp_task_wdt_reset();
    
    JsonDocument response;
    response["success"] = true;
    response["point"] = point;
    response["voltage"] = voltage;
    response["slope"] = _phSensor->calculateSlope();
    
    esp_task_wdt_reset();
    
    sendJSONResponse(request, response);
}

void WebServerPWA::handlePostPHCalSave(AsyncWebServerRequest* request) {
    if(!_phSensor || !_storage) {
        sendJSONError(request, 500, "Sensor or storage not available");
        return;
    }
    
    _phSensor->saveToStorage(_storage);
    
    logSuccess("pH calibration saved to NVS");
    
    JsonDocument doc;
    doc["success"] = true;
    doc["message"] = "Calibration saved";
    doc["calibrated"] = _phSensor->getIsCalibrated();
    sendJSONResponse(request, doc);
}

// ============================================================================
// EC CALIBRATION HANDLERS
// ============================================================================

void WebServerPWA::handleGetECCalStatus(AsyncWebServerRequest* request) {
    if(!_ecSensor) {
        sendJSONError(request, 500, "EC sensor not available");
        return;
    }
    
    JsonDocument doc;
    auto status = _ecSensor->getCalibrationStatus();
    
    doc["isCalibrated"] = status.isCalibrated;
    doc["cal1413Voltage"] = status.cal1413Voltage;
    doc["calibrationFactor"] = status.calibrationFactor;
    doc["temperatureComp"] = status.temperatureComp;
    doc["lastCalibration"] = status.lastCalibration;
    
    if(status.calibrationFactor >= 0.95f && status.calibrationFactor <= 1.05f) {
        doc["quality"] = "excellent";
    } else if(status.calibrationFactor >= 0.90f && status.calibrationFactor <= 1.10f) {
        doc["quality"] = "good";
    } else {
        doc["quality"] = "poor";
    }
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handleGetECCalLive(AsyncWebServerRequest* request) {
    if(!_ecSensor) {
        sendJSONError(request, 500, "EC sensor not available");
        return;
    }
    
    JsonDocument doc;
    
    float temperature = 25.0f;
    if (_tempSensor) {
        float temp = _tempSensor->read();
        if (temp > -50.0f && temp < 100.0f) {
            temperature = temp;
        } else {
            logWarning("Temperature sensor error - using 25°C default");
        }
    }
    
    _ecSensor->addCalibrationReading();
    
    float voltageV = _ecSensor->getRawVoltage();
    
    if (isnan(voltageV) || isinf(voltageV) || voltageV < 0.0f || voltageV > 3.5f) {
        logWarning("Invalid EC voltage reading - sensor may not be connected");
        voltageV = 0.0f;
    }
    
    float ecValue = _ecSensor->read(temperature);
    
    if (isnan(ecValue) || isinf(ecValue) || ecValue < 0.0f || ecValue > 50000.0f) {
        logWarning("Invalid EC reading - using default");
        ecValue = 0.0f;
    }
    
    float stability = _ecSensor->getStability();
    
    if (ecValue < 10.0f && voltageV > 0.5f && voltageV < 3.0f) {
        stability = 85.0f;
        Serial.println("[EC Cal] Using voltage-based stability estimate (sensor uncalibrated)");
    }
    
    if (isnan(stability) || isinf(stability) || stability < 0.0f || stability > 100.0f) {
        stability = 0.0f;
    }
    
    doc["voltage"] = voltageV;
    doc["voltage_V"] = voltageV;
    doc["ec"] = ecValue;
    doc["temperature"] = temperature;
    doc["stability"] = stability;
    doc["isStable"] = (stability > 80.0f);
    doc["timestamp"] = millis();
    doc["sensor_connected"] = (voltageV > 0.1f && voltageV < 3.3f);
    
    Serial.printf("[EC Cal Live] V=%.4fV, EC=%.0fµS, T=%.1f°C, Stability=%.1f%%\n", 
                  voltageV, ecValue, temperature, stability);
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handlePostECCalStart(AsyncWebServerRequest* request) {
    Serial.println("[WebServer] ⚡ EC Calibration Start requested");
    
    if(!_ecSensor) {
        Serial.println("[WebServer] [ERR] ERROR: EC sensor not available!");
        sendJSONError(request, 500, "EC sensor not available");
        return;
    }
    
    Serial.println("[WebServer] [OK] Starting EC calibration session...");
    _ecSensor->startCalibrationSession();
    logInfo("EC calibration session started");
    
    JsonDocument doc;
    doc["success"] = true;
    doc["message"] = "Calibration session started";
    sendJSONResponse(request, doc);
    Serial.println("[WebServer] [OK] EC calibration session response sent");
}

void WebServerPWA::handlePostECCalibrate(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    esp_task_wdt_reset();
    
    if(!_ecSensor) {
        sendJSONError(request, 500, "EC sensor not available");
        return;
    }
    
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, data, len);
    
    if(error) {
        sendJSONError(request, 400, "Invalid JSON");
        return;
    }
    
    float voltage = doc["voltage"] | 0.0f;
    float temperature = doc["temperature"] | 25.0f;
    
    esp_task_wdt_reset();
    
    _ecSensor->calibrateSinglePoint(voltage, temperature, _storage);
    
    esp_task_wdt_reset();
    
    logSuccess("EC 1.413 mS/cm calibration point saved");
    
    JsonDocument response;
    response["success"] = true;
    response["voltage"] = voltage;
    response["temperature"] = temperature;
    response["factor"] = _ecSensor->calculateCalibrationFactor();
    
    esp_task_wdt_reset();
    
    sendJSONResponse(request, response);
}

void WebServerPWA::handlePostECCalSave(AsyncWebServerRequest* request) {
    if(!_ecSensor || !_storage) {
        sendJSONError(request, 500, "Sensor or storage not available");
        return;
    }
    
    _ecSensor->saveToStorage(_storage);
    
    logSuccess("EC calibration saved to NVS");
    
    JsonDocument doc;
    doc["success"] = true;
    doc["message"] = "Calibration saved";
    doc["calibrated"] = _ecSensor->getIsCalibrated();
    sendJSONResponse(request, doc);
}

// ============================================================================
// TEMPERATURE CALIBRATION HANDLERS
// ============================================================================

void WebServerPWA::handleGetTempCalStatus(AsyncWebServerRequest* request) {
    if(!_tempSensor) {
        sendJSONError(request, 500, "Temperature sensor not available");
        return;
    }
    
    JsonDocument doc;
    auto status = _tempSensor->getCalibrationStatus();
    
    doc["hasOffset"] = status.hasOffset;
    doc["currentOffset"] = status.currentOffset;
    doc["rawTemperature"] = status.rawTemperature;
    doc["calibratedTemperature"] = status.calibratedTemperature;
    doc["lastCalibration"] = status.lastCalibration;
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handleGetTempCalLive(AsyncWebServerRequest* request) {
    if(!_tempSensor) {
        sendJSONError(request, 500, "Temperature sensor not available");
        return;
    }
    
    JsonDocument doc;
    doc["rawTemperature"] = _tempSensor->getCurrentRaw();
    doc["calibratedTemperature"] = _tempSensor->read();
    doc["currentOffset"] = _tempSensor->getOffset();
    doc["stability"] = _tempSensor->getStability();
    doc["isStable"] = _tempSensor->isStable(0.1f);
    doc["timestamp"] = millis();
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handlePostTempOffset(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    if(!_tempSensor) {
        sendJSONError(request, 500, "Temperature sensor not available");
        return;
    }
    
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, data, len);
    
    if(error) {
        sendJSONError(request, 400, "Invalid JSON");
        return;
    }
    
    float referenceTemp = doc["referenceTemp"] | 25.0f;
    float rawTemp = _tempSensor->getCurrentRaw();
    float offset = referenceTemp - rawTemp;
    
    _tempSensor->setOffset(offset);
    logSuccess(String("Temperature offset set: " + String(offset, 2) + "°C").c_str());
    
    JsonDocument response;
    response["success"] = true;
    response["offset"] = offset;
    response["rawTemp"] = rawTemp;
    response["referenceTemp"] = referenceTemp;
    sendJSONResponse(request, response);
}

void WebServerPWA::handlePostTempCalSave(AsyncWebServerRequest* request) {
    if(!_tempSensor || !_storage) {
        sendJSONError(request, 500, "Sensor or storage not available");
        return;
    }
    
    float offset = _tempSensor->getOffset();
    _storage->setTempOffset(offset);
    
    logSuccess("Temperature offset saved to NVS");
    
    JsonDocument doc;
    doc["success"] = true;
    doc["message"] = "Offset saved";
    sendJSONResponse(request, doc);
}

// ============================================================================
// 🌱 GROW CYCLE HANDLERS (V5.0.19-GROW)
// ============================================================================

void WebServerPWA::handleGetGrow(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    if (!_dosing) {
        sendJSONError(request, 500, "Dosing controller not available");
        return;
    }
    
    // ✅ V5.0.22: Auto-update day from NTP before returning
    #ifdef STORAGE_ENABLED
    if (_storage) {
        if (_storage->updateDayFromNTP()) {
            Serial.println("[Grow API] 📅 Day auto-updated from NTP");
            // Sync dosing controller with storage
            _dosing->setDayOfGrow(_storage->getDayOfGrow());
        }
    }
    #endif
    
    int currentDay = _dosing->getDayOfGrow();
    RecipePhase currentPhase = _dosing->getPhase();
    RecipeBrand currentBrand = _dosing->getBrand();
    NutrientRatios::DosingStrength currentStrength = _dosing->getStrength();
    
    const char* phaseNames[] = {
        "Seedling", "Vegetative", "Early Bloom", 
        "Mid Bloom", "Late Bloom", "Flush"
    };
    
    const int phaseDurations[] = {14, 28, 14, 21, 14, 7};
    
    const char* brandNames[] = {"BioBizz", "Advanced Nutrients", "CANNA"};
    const char* strengthNames[] = {"Light", "Normal", "Aggressive"};
    
    int phaseIndex = static_cast<int>(currentPhase);
    int daysIntoPhase = 0;
    int cumulativeDays = 0;
    
    for (int i = 0; i < phaseIndex; i++) {
        cumulativeDays += phaseDurations[i];
    }
    daysIntoPhase = currentDay - cumulativeDays;
    if (daysIntoPhase < 0) daysIntoPhase = 0;
    
    int totalGrowDays = 0;
    for (int i = 0; i < 6; i++) {
        totalGrowDays += phaseDurations[i];
    }
    
    doc["day"]["current"] = currentDay;
    doc["day"]["total"] = totalGrowDays;
    doc["day"]["inPhase"] = daysIntoPhase;
    doc["day"]["phaseTotal"] = phaseDurations[phaseIndex];
    
    doc["phase"]["index"] = phaseIndex;
    doc["phase"]["name"] = phaseNames[phaseIndex];
    doc["phase"]["progress"] = (phaseDurations[phaseIndex] > 0) ? 
        (float)daysIntoPhase / phaseDurations[phaseIndex] * 100.0f : 0.0f;
    
    JsonArray phases = doc["phases"].to<JsonArray>();
    int dayCounter = 0;
    for (int i = 0; i < 6; i++) {
        JsonObject phase = phases.add<JsonObject>();
        phase["index"] = i;
        phase["name"] = phaseNames[i];
        phase["duration"] = phaseDurations[i];
        phase["startDay"] = dayCounter;
        phase["endDay"] = dayCounter + phaseDurations[i] - 1;
        phase["active"] = (i == phaseIndex);
        phase["completed"] = (i < phaseIndex);
        dayCounter += phaseDurations[i];
    }
    
    int brandIndex = static_cast<int>(currentBrand);
    doc["brand"]["index"] = brandIndex;
    doc["brand"]["name"] = brandNames[brandIndex];
    
    JsonArray brands = doc["brands"].to<JsonArray>();
    for (int i = 0; i < 3; i++) {
        JsonObject brand = brands.add<JsonObject>();
        brand["index"] = i;
        brand["name"] = brandNames[i];
        brand["selected"] = (i == brandIndex);
    }
    
    int strengthIndex = static_cast<int>(currentStrength);
    doc["strength"]["index"] = strengthIndex;
    doc["strength"]["name"] = strengthNames[strengthIndex];
    
    JsonArray strengths = doc["strengths"].to<JsonArray>();
    for (int i = 0; i < 3; i++) {
        JsonObject strength = strengths.add<JsonObject>();
        strength["index"] = i;
        strength["name"] = strengthNames[i];
        strength["selected"] = (i == strengthIndex);
    }
    
    doc["targets"]["ph"] = _storage ? _storage->getPHTarget() : 6.0f;
    doc["targets"]["ec"] = _dosing->getTargetEC();
    
    const NutrientRatios::NutrientRatio& ratios = NutrientRatios::getRatio(
        currentBrand, currentPhase
    );
    doc["ratios"]["micro"] = ratios.micro;
    doc["ratios"]["grow"] = ratios.grow;
    doc["ratios"]["bloom"] = ratios.bloom;
    doc["ratios"]["calmag"] = ratios.calmag;
    
    doc["status"]["active"] = (currentDay > 0);
    doc["status"]["dosingEnabled"] = _dosing->isDosingActive();
    doc["status"]["daysRemaining"] = totalGrowDays - currentDay;
    
    #ifdef STORAGE_ENABLED
    if (_storage) {
        doc["preset"]["name"] = _storage->getGrowPreset();
        doc["preset"]["seedling_days"] = _storage->getSeedlingDays();
        doc["preset"]["vegi_days"] = _storage->getVegiDays();
        doc["preset"]["bloom_days"] = _storage->getBloomDays();
    } else {
    #endif
        doc["preset"]["name"] = "auto_standard";
        doc["preset"]["seedling_days"] = 14;
        doc["preset"]["vegi_days"] = 21;
        doc["preset"]["bloom_days"] = 56;
    #ifdef STORAGE_ENABLED
    }
    #endif
    
    doc["timestamp"] = millis();
    
    // V5.0.23: Add NTP-based time info
    #ifdef STORAGE_ENABLED
    if (_storage) {
        uint32_t startTs = _storage->getGrowStartTimestamp();
        if (startTs > 0) {
            doc["ntp"]["startTimestamp"] = startTs;
            time_t now = time(nullptr);
            if (now > 1700000000) {  // Valid timestamp
                uint32_t daysSinceStart = (now - startTs) / 86400;
                doc["ntp"]["calculatedDay"] = daysSinceStart + 1;
                doc["ntp"]["synced"] = true;
                
                // Format start date
                struct tm* tmStart = localtime((time_t*)&startTs);
                char startDate[16];
                strftime(startDate, sizeof(startDate), "%d.%m.%Y", tmStart);
                doc["ntp"]["startDate"] = startDate;
            } else {
                doc["ntp"]["synced"] = false;
            }
        } else {
            doc["ntp"]["synced"] = false;
            doc["ntp"]["startTimestamp"] = 0;
        }
    }
    #endif
    
    sendJSONResponse(request, doc);
    
    Serial.printf("[Grow API] GET /api/grow - Day %d, Phase: %s, Brand: %s\n",
                  currentDay, phaseNames[phaseIndex], brandNames[brandIndex]);
}

void WebServerPWA::handlePostGrowStart(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    if (!_dosing || !_storage) {
        sendJSONError(request, 500, "Dosing controller or storage not available");
        return;
    }
    
    JsonDocument inputDoc;
    int brand = 0;
    int strength = 1;
    
    if (len > 0) {
        DeserializationError error = deserializeJson(inputDoc, data, len);
        if (!error) {
            brand = inputDoc["brand"] | 0;
            strength = inputDoc["strength"] | 1;
        }
    }
    
    if (brand < 0 || brand > 2) brand = 0;
    if (strength < 0 || strength > 2) strength = 1;
    
    _dosing->setBrand(static_cast<RecipeBrand>(brand));
    _dosing->setDosingStrength(static_cast<NutrientRatios::DosingStrength>(strength));
    _dosing->setDayOfGrow(1);
    _dosing->setPhase(RecipePhase::SEEDLING);
    
    #ifdef STORAGE_ENABLED
    _storage->setRecipeBrand(static_cast<RecipeBrand>(brand));
    _storage->setRecipeStrength(static_cast<RecipeStrength>(strength));
    _storage->setDayOfGrow(1);
    _storage->setRecipePhase(RecipePhase::SEEDLING);
    
    // V5.0.23: Save grow start timestamp for NTP-based day counting
    time_t now = time(nullptr);
    if (now > 1700000000) {  // Valid timestamp (after 2023)
        _storage->setGrowStartTimestamp(now);
        Serial.printf("[Grow API] Saved grow start timestamp: %lu\n", now);
    }
    #endif
    
    const char* brandNames[] = {"BioBizz", "Advanced Nutrients", "CANNA"};
    const char* strengthNames[] = {"Light", "Normal", "Aggressive"};
    
    logSuccess("🌱 New grow cycle started!");
    Serial.printf("[Grow API] Started grow - Brand: %s, Strength: %s\n",
                  brandNames[brand], strengthNames[strength]);
    
    JsonDocument doc;
    doc["success"] = true;
    doc["message"] = "Grow cycle started";
    doc["day"] = 1;
    doc["phase"] = "Seedling";
    doc["brand"] = brandNames[brand];
    doc["strength"] = strengthNames[strength];
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handlePostGrowDay(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    if (!_dosing || !_storage) {
        sendJSONError(request, 500, "Dosing controller or storage not available");
        return;
    }
    
    JsonDocument inputDoc;
    DeserializationError error = deserializeJson(inputDoc, data, len);
    
    if (error) {
        sendJSONError(request, 400, "Invalid JSON");
        return;
    }
    
    int day = inputDoc["day"] | -1;
    
    if (day < 1 || day > 150) {
        sendJSONError(request, 400, "Day must be between 1 and 150");
        return;
    }
    
    _dosing->setDayOfGrow(day);
    
    RecipePhase autoPhase = RecipePhase::SEEDLING;
    const int phaseDurations[] = {14, 28, 14, 21, 14, 7};
    int cumulativeDays = 0;
    
    for (int i = 0; i < 6; i++) {
        cumulativeDays += phaseDurations[i];
        if (day <= cumulativeDays) {
            autoPhase = static_cast<RecipePhase>(i);
            break;
        }
    }
    
    _dosing->setPhase(autoPhase);
    
    #ifdef STORAGE_ENABLED
    _storage->setDayOfGrow(day);
    _storage->setRecipePhase(autoPhase);
    #endif
    
    const char* phaseNames[] = {
        "Seedling", "Vegetative", "Early Bloom", 
        "Mid Bloom", "Late Bloom", "Flush"
    };
    
    logInfo(String("📅 Grow day set to " + String(day)).c_str());
    Serial.printf("[Grow API] Day set to %d, auto-phase: %s\n", 
                  day, phaseNames[static_cast<int>(autoPhase)]);
    
    JsonDocument doc;
    doc["success"] = true;
    doc["day"] = day;
    doc["phase"] = phaseNames[static_cast<int>(autoPhase)];
    doc["message"] = "Day updated";
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handlePostGrowPhase(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    if (!_dosing || !_storage) {
        sendJSONError(request, 500, "Dosing controller or storage not available");
        return;
    }
    
    JsonDocument inputDoc;
    DeserializationError error = deserializeJson(inputDoc, data, len);
    
    if (error) {
        sendJSONError(request, 400, "Invalid JSON");
        return;
    }
    
    int phase = inputDoc["phase"] | -1;
    
    if (phase < 0 || phase > 5) {
        sendJSONError(request, 400, "Phase must be between 0 and 5");
        return;
    }
    
    RecipePhase newPhase = static_cast<RecipePhase>(phase);
    _dosing->setPhase(newPhase);
    
    #ifdef STORAGE_ENABLED
    _storage->setRecipePhase(newPhase);
    #endif
    
    const char* phaseNames[] = {
        "Seedling", "Vegetative", "Early Bloom", 
        "Mid Bloom", "Late Bloom", "Flush"
    };
    
    logInfo(String("🌿 Phase changed to " + String(phaseNames[phase])).c_str());
    Serial.printf("[Grow API] Phase set to %s (%d)\n", phaseNames[phase], phase);
    
    JsonDocument doc;
    doc["success"] = true;
    doc["phase"]["index"] = phase;
    doc["phase"]["name"] = phaseNames[phase];
    doc["message"] = "Phase updated";
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handlePostGrowBrand(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    if (!_dosing || !_storage) {
        sendJSONError(request, 500, "Dosing controller or storage not available");
        return;
    }
    
    JsonDocument inputDoc;
    DeserializationError error = deserializeJson(inputDoc, data, len);
    
    if (error) {
        sendJSONError(request, 400, "Invalid JSON");
        return;
    }
    
    int brand = inputDoc["brand"] | -1;
    
    if (brand < 0 || brand > 2) {
        sendJSONError(request, 400, "Brand must be 0 (BioBizz), 1 (Advanced Nutrients), or 2 (CANNA)");
        return;
    }
    
    RecipeBrand newBrand = static_cast<RecipeBrand>(brand);
    _dosing->setBrand(newBrand);
    
    #ifdef STORAGE_ENABLED
    _storage->setRecipeBrand(newBrand);
    #endif
    
    const char* brandNames[] = {"BioBizz", "Advanced Nutrients", "CANNA"};
    
    logInfo(String("🧴 Nutrient brand changed to " + String(brandNames[brand])).c_str());
    Serial.printf("[Grow API] Brand set to %s (%d)\n", brandNames[brand], brand);
    
    JsonDocument doc;
    doc["success"] = true;
    doc["brand"]["index"] = brand;
    doc["brand"]["name"] = brandNames[brand];
    doc["message"] = "Brand updated";
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handlePostGrowStrength(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    if (!_dosing || !_storage) {
        sendJSONError(request, 500, "Dosing controller or storage not available");
        return;
    }
    
    JsonDocument inputDoc;
    DeserializationError error = deserializeJson(inputDoc, data, len);
    
    if (error) {
        sendJSONError(request, 400, "Invalid JSON");
        return;
    }
    
    int strength = inputDoc["strength"] | -1;
    
    if (strength < 0 || strength > 2) {
        sendJSONError(request, 400, "Strength must be 0 (Light), 1 (Normal), or 2 (Aggressive)");
        return;
    }
    
    NutrientRatios::DosingStrength newStrength = static_cast<NutrientRatios::DosingStrength>(strength);
    _dosing->setDosingStrength(newStrength);
    
    #ifdef STORAGE_ENABLED
    _storage->setRecipeStrength(static_cast<RecipeStrength>(strength));
    #endif
    
    const char* strengthNames[] = {"Light", "Normal", "Aggressive"};
    
    logInfo(String("💪 Dosing strength changed to " + String(strengthNames[strength])).c_str());
    Serial.printf("[Grow API] Strength set to %s (%d)\n", strengthNames[strength], strength);
    
    JsonDocument doc;
    doc["success"] = true;
    doc["strength"]["index"] = strength;
    doc["strength"]["name"] = strengthNames[strength];
    doc["message"] = "Strength updated";
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handlePostGrowReset(AsyncWebServerRequest* request) {
    if (!_dosing || !_storage) {
        sendJSONError(request, 500, "Dosing controller or storage not available");
        return;
    }
    
    _dosing->setDayOfGrow(0);
    _dosing->setPhase(RecipePhase::SEEDLING);
    _dosing->setBrand(RecipeBrand::BIOBIZZ);
    _dosing->setDosingStrength(NutrientRatios::DosingStrength::NORMAL);
    
    #ifdef STORAGE_ENABLED
    _storage->setDayOfGrow(0);
    _storage->setRecipePhase(RecipePhase::SEEDLING);
    _storage->setRecipeBrand(RecipeBrand::BIOBIZZ);
    _storage->setRecipeStrength(RecipeStrength::NORMAL);
    #endif
    
    logWarning("🔄 Grow cycle has been reset");
    Serial.println("[Grow API] Grow cycle reset to defaults");
    
    JsonDocument doc;
    doc["success"] = true;
    doc["message"] = "Grow cycle reset to defaults";
    doc["day"] = 0;
    doc["phase"] = "Seedling";
    doc["brand"] = "BioBizz";
    doc["strength"] = "Normal";
    
    sendJSONResponse(request, doc);
}

// ============================================================
// 🪣 RESERVOIR & TANK HANDLERS (V5.0.20-TANK)
// ============================================================

void WebServerPWA::handleGetReservoir(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    if (_floatSensors) {
        FloatState level = _floatSensors->getLevel();
        FloatSensorData state = _floatSensors->getState();
        doc["floats"]["level"] = static_cast<int>(level);
        doc["floats"]["level_name"] = getFloatLevelName(level);
        doc["floats"]["low"] = state.sensor1Active;
        doc["floats"]["mid"] = state.sensor2Active;
        doc["floats"]["high"] = state.sensor3Active;
        doc["floats"]["empty"] = _floatSensors->isEmpty();
        doc["floats"]["full"] = _floatSensors->isFull();
    } else {
        doc["floats"]["level"] = -1;
        doc["floats"]["level_name"] = "No Sensors";
    }
    
    #ifdef STORAGE_ENABLED
    if (_reservoir) {
        doc["reservoir"]["current_volume"] = _reservoir->getCurrentVolume();
        doc["reservoir"]["max_volume"] = _reservoir->getMaxVolume();
        doc["reservoir"]["percentage"] = (_reservoir->getMaxVolume() > 0) 
            ? (_reservoir->getCurrentVolume() / _reservoir->getMaxVolume() * 100.0) : 0;
        doc["reservoir"]["level"] = static_cast<int>(_reservoir->getCurrentLevel());
        doc["reservoir"]["consumption_rate"] = _reservoir->getConsumptionRate();
    }
    
    if (_dosing) {
        doc["tank"]["volume"] = _dosing->getManualVolume();
    }
    
    if (_storage) {
        doc["settings"]["max_volume"] = _storage->getReservoirVolume();
    }
    #endif
    
    doc["timestamp"] = millis();
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handleSetTankVolume(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, data, len);
    
    if (error) {
        sendJSONError(request, 400, "Invalid JSON");
        return;
    }
    
    bool updated = false;
    JsonDocument response;
    
    if (!doc["volume"].isNull()) {
        float volume = doc["volume"];
        if (volume >= 1.0 && volume <= 1000.0) {
            if (_dosing) {
                _dosing->setManualVolume(volume);
                updated = true;
            }
            
            #ifdef STORAGE_ENABLED
            if (_storage) {
                _storage->setReservoirVolume(volume);
            }
            if (_reservoir) {
                _reservoir->setMaxVolume(volume);
            }
            #endif
            
            response["volume"] = volume;
            
            Serial.printf("[Reservoir API] Tank volume set to: %.1f L\n", volume);
        } else {
            sendJSONError(request, 400, "Volume must be between 1 and 1000 liters");
            return;
        }
    }
    
    if (!doc["max_volume"].isNull()) {
        float maxVol = doc["max_volume"];
        if (maxVol >= 1.0 && maxVol <= 1000.0) {
            #ifdef STORAGE_ENABLED
            if (_storage) {
                _storage->setReservoirVolume(maxVol);
            }
            if (_reservoir) {
                _reservoir->setMaxVolume(maxVol);
            }
            #endif
            response["max_volume"] = maxVol;
            updated = true;
        }
    }
    
    response["success"] = updated;
    response["message"] = updated ? "Tank volume updated" : "No changes made";
    
    sendJSONResponse(request, response);
    
    if (updated) {
        broadcastReservoirStatus();
    }
}

const char* WebServerPWA::getFloatLevelName(FloatState level) {
    switch(level) {
        case FLOAT_EMPTY: return "Empty";
        case FLOAT_LOW: return "Low";
        case FLOAT_MEDIUM: return "Medium";
        case FLOAT_HIGH: return "High";
        default: return "Unknown";
    }
}

void WebServerPWA::broadcastReservoirStatus() {
    if (_wsClients == 0) return;
    
    JsonDocument doc;
    doc["type"] = "reservoir";
    
    if (_floatSensors) {
        FloatState level = _floatSensors->getLevel();
        FloatSensorData state = _floatSensors->getState();
        doc["floats"]["level"] = static_cast<int>(level);
        doc["floats"]["level_name"] = getFloatLevelName(level);
        doc["floats"]["low"] = state.sensor1Active;
        doc["floats"]["mid"] = state.sensor2Active;
        doc["floats"]["high"] = state.sensor3Active;
    }
    
    #ifdef STORAGE_ENABLED
    if (_reservoir) {
        doc["reservoir"]["volume"] = _reservoir->getCurrentVolume();
        doc["reservoir"]["max_volume"] = _reservoir->getMaxVolume();
        doc["reservoir"]["percentage"] = (_reservoir->getMaxVolume() > 0) 
            ? (_reservoir->getCurrentVolume() / _reservoir->getMaxVolume() * 100.0) : 0;
    }
    
    if (_autofill) {
        doc["autofill"]["enabled"] = (_autofill->getMode() != AUTOFILL_DISABLED);
        doc["autofill"]["active"] = _autofill->isRefilling();
        doc["autofill"]["state"] = _autofill->getStateString();
    }
    #endif
    
    if (_dosing) {
        doc["tank"]["volume"] = _dosing->getManualVolume();
    }
    
    doc["timestamp"] = millis();
    
    broadcastWebSocketJSON(doc);
}

// ============================================================
// 💧 AUTOFILL HANDLERS (V5.0.20-TANK)
// ============================================================

void WebServerPWA::handleGetAutoFill(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    #ifdef STORAGE_ENABLED
    if (_autofill) {
        doc["status"]["enabled"] = (_autofill->getMode() != AUTOFILL_DISABLED);
        doc["status"]["mode"] = static_cast<int>(_autofill->getMode());
        doc["status"]["active"] = _autofill->isRefilling();
        doc["status"]["state"] = static_cast<int>(_autofill->getState());
        doc["status"]["state_name"] = _autofill->getStateString();
        doc["status"]["total_refills"] = _autofill->getRefillCount();
        doc["status"]["total_volume_refilled"] = _autofill->getTotalWaterAdded();
        
        if (_autofill->isRefilling()) {
            uint32_t runtime = _autofill->getCurrentRuntime();
            doc["progress"]["duration"] = runtime / 1000;
            doc["progress"]["volume_added"] = _autofill->getWaterAdded();
            doc["progress"]["remaining_min"] = _autofill->getRemainingMinTime() / 1000;
        }
        
        doc["settings"]["target_level"] = static_cast<int>(_autofill->getTargetLevel());
        doc["settings"]["min_runtime"] = _autofill->getMinimumRuntime() / 1000;
        doc["settings"]["max_runtime"] = _autofill->getMaximumRuntime() / 1000;
        doc["settings"]["target_dosing_time"] = _autofill->getTargetDosingTime() / 1000;
        doc["settings"]["refill_pump"] = PUMP_REFILL;
        
        if (_autofill->getState() == AUTOFILL_ERROR) {
            doc["error"] = _autofill->getLastError();
        }
    } else {
        doc["status"]["enabled"] = false;
        doc["status"]["active"] = false;
        doc["status"]["state_name"] = "Not Available";
    }
    #else
    doc["status"]["enabled"] = false;
    doc["status"]["state_name"] = "Storage Disabled";
    #endif
    
    if (_floatSensors) {
        FloatState level = _floatSensors->getLevel();
        doc["floats"]["current_level"] = static_cast<int>(level);
        doc["floats"]["level_name"] = getFloatLevelName(level);
        doc["floats"]["percentage"] = _floatSensors->getPercentage();
        doc["floats"]["needs_refill"] = !_floatSensors->isFull();
        doc["floats"]["is_full"] = _floatSensors->isFull();
        doc["floats"]["is_empty"] = _floatSensors->isEmpty();
    }
    
    doc["timestamp"] = millis();
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handleStartAutoFill(AsyncWebServerRequest* request) {
    JsonDocument response;
    
    #ifdef STORAGE_ENABLED
    if (_autofill) {
        if (_autofill->isRefilling()) {
            response["success"] = false;
            response["message"] = "Refill already in progress";
        }
        else if (_floatSensors && _floatSensors->getLevel() >= FLOAT_HIGH) {
            response["success"] = false;
            response["message"] = "Tank is already full";
        }
        else {
            _autofill->startRefill();
            response["success"] = true;
            response["message"] = "Refill started";
            
            Serial.println(F("[AutoFill API] Manual refill started"));
            logInfo("💧 Manual refill started");
        }
    } else if (_pumps) {
        _pumps->startPump(PUMP_REFILL);
        response["success"] = true;
        response["message"] = "Refill pump started (manual mode)";
        
        Serial.println(F("[AutoFill API] Direct pump refill started (no AutoFillController)"));
    } else {
        response["success"] = false;
        response["message"] = "AutoFill not available";
    }
    #else
    response["success"] = false;
    response["message"] = "Storage not enabled";
    #endif
    
    sendJSONResponse(request, response);
}

void WebServerPWA::handleStopAutoFill(AsyncWebServerRequest* request) {
    JsonDocument response;
    
    #ifdef STORAGE_ENABLED
    if (_autofill) {
        _autofill->stopRefill();
        response["success"] = true;
        response["message"] = "Refill stopped";
        
        Serial.println(F("[AutoFill API] Refill stopped"));
        logWarning("💧 Refill stopped");
    } else if (_pumps) {
        _pumps->stopPump(PUMP_REFILL);
        response["success"] = true;
        response["message"] = "Refill pump stopped";
    } else {
        response["success"] = false;
        response["message"] = "AutoFill not available";
    }
    #else
    response["success"] = false;
    response["message"] = "Storage not enabled";
    #endif
    
    sendJSONResponse(request, response);
}

void WebServerPWA::handleSetAutoFillSettings(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, data, len);
    
    if (error) {
        sendJSONError(request, 400, "Invalid JSON");
        return;
    }
    
    bool updated = false;
    JsonDocument response;
    
    #ifdef STORAGE_ENABLED
    if (_autofill) {
        if (!doc["enabled"].isNull()) {
            bool enabled = doc["enabled"];
            _autofill->setMode(enabled ? AUTOFILL_AUTO : AUTOFILL_DISABLED);
            response["enabled"] = enabled;
            response["mode"] = enabled ? "AUTO" : "DISABLED";
            updated = true;
        }
        
        if (!doc["mode"].isNull()) {
            int mode = doc["mode"];
            if (mode >= 0 && mode <= 2) {
                _autofill->setMode(static_cast<AutoFillMode>(mode));
                response["mode"] = mode;
                updated = true;
            }
        }
        
        if (!doc["target_level"].isNull()) {
            int level = doc["target_level"];
            if (level >= 0 && level <= 3) {
                _autofill->setTargetLevel(static_cast<FloatState>(level));
                response["target_level"] = level;
                updated = true;
            }
        }
        
        if (!doc["min_runtime"].isNull()) {
            uint32_t time = doc["min_runtime"];
            if (time >= 10 && time <= 600) {
                _autofill->setMinimumRuntime(time * 1000);
                response["min_runtime"] = time;
                updated = true;
            }
        }
        
        if (!doc["max_runtime"].isNull()) {
            uint32_t time = doc["max_runtime"];
            if (time >= 60 && time <= 1800) {
                _autofill->setMaximumRuntime(time * 1000);
                response["max_runtime"] = time;
                updated = true;
            }
        }
        
        if (!doc["target_dosing_time"].isNull()) {
            uint32_t time = doc["target_dosing_time"];
            if (time <= 600) {
                _autofill->setTargetDosingTime(time * 1000);
                response["target_dosing_time"] = time;
                updated = true;
            }
        }
        
        if (!doc["reset_error"].isNull() && doc["reset_error"].as<bool>()) {
            _autofill->resetError();
            response["error_reset"] = true;
            updated = true;
        }
        
        if (!doc["reset_stats"].isNull() && doc["reset_stats"].as<bool>()) {
            _autofill->resetStatistics();
            response["stats_reset"] = true;
            updated = true;
        }
    }
    #endif
    
    response["success"] = updated;
    response["message"] = updated ? "AutoFill settings updated" : "No changes made or AutoFill not available";
    
    sendJSONResponse(request, response);
}

const char* WebServerPWA::getAutoFillStateName(AutoFillState state) {
    switch(state) {
        case AUTOFILL_IDLE: return "Idle";
        case AUTOFILL_RUNNING: return "Running";
        case AUTOFILL_MIN_TIME: return "Min Time";
        case AUTOFILL_COMPLETED: return "Completed";
        case AUTOFILL_ERROR: return "Error";
        default: return "Unknown";
    }
}

// ============================================================================
// 🤖 AUTO-DOSING HANDLERS (V5.0.21-AUTODOSE)
// ============================================================================

void WebServerPWA::handleGetAutoDosingSettings(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    if (!_autoDosing) {
        doc["error"] = "AutoDosing controller not attached";
        doc["enabled"] = false;
        sendJSONResponse(request, doc);
        return;
    }
    
    // Get all settings from AutoDosing controller
    doc["enabled"] = _autoDosing->isEnabled();
    doc["checkInterval"] = _autoDosing->getCheckInterval();
    doc["maxDosePerCycle"] = _autoDosing->getMaxDosePerCycle();
    doc["phCooldown"] = _autoDosing->getPHCooldown();
    doc["ecCooldown"] = _autoDosing->getECCooldown();
    doc["phTolerance"] = _autoDosing->getPHTolerance();
    doc["ecTolerance"] = _autoDosing->getECTolerance();
    doc["phEnabled"] = _autoDosing->isPHEnabled();
    doc["ecEnabled"] = _autoDosing->isECEnabled();
    doc["nightModeEnabled"] = _autoDosing->isNightModeEnabled();
    doc["nightStartHour"] = _autoDosing->getNightStartHour();
    doc["nightEndHour"] = _autoDosing->getNightEndHour();
    
    // Target values
    doc["targetPH"] = _autoDosing->getTargetPH();
    doc["targetEC"] = _autoDosing->getTargetEC();
    
    doc["timestamp"] = millis();
    
    sendJSONResponse(request, doc);
    
    Serial.println("[AutoDosing API] GET /api/autodosing/settings");
}

void WebServerPWA::handlePostAutoDosingSettings(AsyncWebServerRequest* request, uint8_t* data, size_t len) {
    if (!_autoDosing) {
        sendJSONError(request, 503, "AutoDosing controller not attached");
        return;
    }
    
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, data, len);
    
    if (error) {
        sendJSONError(request, 400, "Invalid JSON");
        return;
    }
    
    bool updated = false;
    
    // Update settings if provided
    if (!doc["enabled"].isNull()) {
        _autoDosing->setEnabled(doc["enabled"].as<bool>());
        updated = true;
    }
    
    if (!doc["checkInterval"].isNull()) {
        uint16_t interval = doc["checkInterval"];
        if (interval >= 1 && interval <= 60) {
            _autoDosing->setCheckInterval(interval);
            updated = true;
        }
    }
    
    if (!doc["maxDosePerCycle"].isNull()) {
        float maxDose = doc["maxDosePerCycle"];
        if (maxDose >= 0.1f && maxDose <= 50.0f) {
            _autoDosing->setMaxDosePerCycle(maxDose);
            updated = true;
        }
    }
    
    if (!doc["phCooldown"].isNull()) {
        uint16_t cooldown = doc["phCooldown"];
        if (cooldown >= 1 && cooldown <= 120) {
            _autoDosing->setPHCooldown(cooldown);
            updated = true;
        }
    }
    
    if (!doc["ecCooldown"].isNull()) {
        uint16_t cooldown = doc["ecCooldown"];
        if (cooldown >= 1 && cooldown <= 120) {
            _autoDosing->setECCooldown(cooldown);
            updated = true;
        }
    }
    
    if (!doc["phTolerance"].isNull()) {
        float tolerance = doc["phTolerance"];
        if (tolerance >= 0.05f && tolerance <= 1.0f) {
            _autoDosing->setPHTolerance(tolerance);
            updated = true;
        }
    }
    
    if (!doc["ecTolerance"].isNull()) {
        float tolerance = doc["ecTolerance"];
        if (tolerance >= 10.0f && tolerance <= 500.0f) {
            _autoDosing->setECTolerance(tolerance);
            updated = true;
        }
    }
    
    if (!doc["phEnabled"].isNull()) {
        _autoDosing->setPHEnabled(doc["phEnabled"].as<bool>());
        updated = true;
    }
    
    if (!doc["ecEnabled"].isNull()) {
        _autoDosing->setECEnabled(doc["ecEnabled"].as<bool>());
        updated = true;
    }
    
    if (!doc["nightModeEnabled"].isNull()) {
        bool nightEnabled = doc["nightModeEnabled"].as<bool>();
        uint8_t startHour = doc["nightStartHour"] | _autoDosing->getNightStartHour();
        uint8_t endHour = doc["nightEndHour"] | _autoDosing->getNightEndHour();
        _autoDosing->setNightMode(nightEnabled, startHour, endHour);
        updated = true;
    }
    
    if (!doc["targetPH"].isNull()) {
        float target = doc["targetPH"];
        if (target >= 4.0f && target <= 8.0f) {
            _autoDosing->setTargetPH(target);
            updated = true;
        }
    }
    
    if (!doc["targetEC"].isNull()) {
        float target = doc["targetEC"];
        if (target >= 100.0f && target <= 5000.0f) {
            _autoDosing->setTargetEC(target);
            updated = true;
        }
    }
    
    // Save to NVS if updated
    if (updated) {
        _autoDosing->saveSettings();
    }
    
    JsonDocument response;
    response["success"] = updated;
    response["message"] = updated ? "AutoDosing settings updated" : "No valid settings to update";
    
    sendJSONResponse(request, response);
    
    Serial.printf("[AutoDosing API] POST /api/autodosing/settings - Updated: %s\n", 
                  updated ? "YES" : "NO");
}

void WebServerPWA::handleGetAutoDosingStatus(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    if (!_autoDosing) {
        doc["error"] = "AutoDosing controller not attached";
        doc["running"] = false;
        sendJSONResponse(request, doc);
        return;
    }
    
    // Runtime status
    doc["running"] = _autoDosing->isRunning();
    doc["enabled"] = _autoDosing->isEnabled();
    doc["inNightMode"] = _autoDosing->isInNightMode();
    
    // Timing
    doc["secondsUntilCheck"] = _autoDosing->getSecondsUntilNextCheck();
    doc["phCooldownRemaining"] = _autoDosing->getPHCooldownRemaining();
    doc["ecCooldownRemaining"] = _autoDosing->getECCooldownRemaining();
    
    // Last readings
    doc["lastPHValue"] = _autoDosing->getLastPHValue();
    doc["lastECValue"] = _autoDosing->getLastECValue();
    doc["lastAction"] = _autoDosing->getLastAction();
    
    // Daily statistics
    doc["checksToday"] = _autoDosing->getChecksToday();
    doc["phCorrectionsToday"] = _autoDosing->getPHCorrectionsToday();
    doc["ecDosingsToday"] = _autoDosing->getECDosingsToday();
    doc["totalPHDosedToday"] = _autoDosing->getTotalPHDosedToday();
    doc["totalECDosedToday"] = _autoDosing->getTotalECDosedToday();
    
    doc["timestamp"] = millis();
    
    sendJSONResponse(request, doc);
}

void WebServerPWA::handlePostAutoDosingStart(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    if (!_autoDosing) {
        sendJSONError(request, 503, "AutoDosing controller not attached");
        return;
    }
    
    _autoDosing->start();
    
    doc["success"] = true;
    doc["message"] = "AutoDosing started";
    doc["running"] = _autoDosing->isRunning();
    
    sendJSONResponse(request, doc);
    
    logSuccess("🤖 AutoDosing started via API");
    Serial.println("[AutoDosing API] POST /api/autodosing/start - AutoDosing STARTED");
}

void WebServerPWA::handlePostAutoDosingStop(AsyncWebServerRequest* request) {
    JsonDocument doc;
    
    if (!_autoDosing) {
        sendJSONError(request, 503, "AutoDosing controller not attached");
        return;
    }
    
    _autoDosing->stop();
    
    doc["success"] = true;
    doc["message"] = "AutoDosing stopped";
    doc["running"] = _autoDosing->isRunning();
    
    sendJSONResponse(request, doc);
    
    logWarning("🤖 AutoDosing stopped via API");
    Serial.println("[AutoDosing API] POST /api/autodosing/stop - AutoDosing STOPPED");
}