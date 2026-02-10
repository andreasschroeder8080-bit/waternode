# 🚀 WEBSERVER PWA - INTEGRATION GUIDE

## 📦 DATEIEN ERSTELLT:

```
src/Network/
├── WebServerPWA.h       ✅ Header mit API Definition
└── WebServerPWA.cpp     ✅ Implementation (907 Zeilen)
```

---

## 🔧 SCHRITT 1: DEPENDENCIES HINZUFÜGEN

### platformio.ini aktualisieren:

```ini
lib_deps = 
    Wire
    SPI
    adafruit/Adafruit ADS1X15@^2.4.0
    milesburton/DallasTemperature@^3.11.0
    paulstoffregen/OneWire@^2.3.7
    DNSServer
    # ===== NEU FÜR WEBSERVER =====
    me-no-dev/ESPAsyncWebServer@^1.2.3
    me-no-dev/AsyncTCP@^1.1.1
    bblanchon/ArduinoJson@^7.0.2

# File System für PWA
board_build.filesystem = littlefs
```

---

## 🔧 SCHRITT 2: MAIN.CPP INTEGRIEREN

### Header hinzufügen:

```cpp
#include "Network/WebServerPWA.h"
```

### WebServer Instanz erstellen (nach anderen Modulen):

```cpp
// NEW: PWA WebServer
WebServerPWA webServer(80);  // Port 80
```

### In setup() initialisieren (nach WiFi):

```cpp
void setup() {
    // ... existing code ...
    
    // Initialize WiFi (schon vorhanden)
    setupWiFi();
    
    // ===== NEU: WebServer PWA Setup =====
    Serial.println("\n[WebServer] Initializing PWA Server...");
    
    // Attach all system components
    webServer.attachSensors(&phSensor, &ecSensor, &tempSensor, &floatSensors);
    webServer.attachPumps(&pumps);
    webServer.attachDosing(&ratioDosing);
    webServer.attachWiFi(&wifiManager);
    
    #ifdef STORAGE_ENABLED
    webServer.attachStorage(&storage);
    webServer.attachReservoir(&reservoir);
    webServer.attachAutoFill(&autoFill);
    #endif
    
    // Optional: Authentication
    // webServer.setAuthentication("admin", "waternode123");
    
    // Enable CORS for development
    webServer.enableCORS(true);
    
    // Start server (only if WiFi connected)
    if (wifiManager.isConnected()) {
        if (webServer.begin()) {
            Serial.println("[WebServer] ✅ PWA Server started!");
            Serial.printf("[WebServer] URL: http://%s\n", WiFi.localIP().toString().c_str());
            Serial.printf("[WebServer] URL: http://waternode.local\n");
        } else {
            Serial.println("[WebServer] ❌ Failed to start server!");
        }
    } else {
        Serial.println("[WebServer] ⚠️ WiFi not connected, server not started");
    }
    
    Serial.println("\n✅ System Ready!\n");
}
```

### In loop() aufrufen:

```cpp
void loop() {
    unsigned long now = millis();
    
    // ... existing code ...
    
    // Update WebServer (cleanup WebSocket clients)
    if (webServer.isRunning()) {
        webServer.handleClient();
    }
    
    // Broadcast sensor data every 2 seconds
    static unsigned long lastBroadcast = 0;
    if (webServer.isRunning() && now - lastBroadcast >= 2000) {
        webServer.broadcastSensorData();
        lastBroadcast = now;
    }
    
    // ... rest of loop ...
}
```

---

## 📊 REST API ENDPOINTS (VERFÜGBAR):

### GET Endpoints:

```
GET /api/status          → Complete system status
GET /api/sensors         → Current sensor readings  
GET /api/settings        → Current settings
GET /api/dosing          → Dosing status
GET /api/pumps           → Pump status
GET /api/wifi            → WiFi status
GET /api/system          → System information
GET /api/history?hours=24 → Historical data (TODO)
```

### POST Endpoints:

```
POST /api/dosing/start   → Start dosing
POST /api/dosing/stop    → Stop dosing
POST /api/pump           → Manual pump control
POST /api/calibration    → Sensor calibration (TODO)
```

### PUT Endpoints:

```
PUT /api/settings        → Update settings
PUT /api/targets         → Update target values
```

---

## 🌐 WEBSOCKET PROTOKOLL:

### Connection:
```
ws://192.168.178.198/ws
ws://waternode.local/ws
```

### Client → Server Messages:

```javascript
// Ping
{ "type": "ping" }

// Request status
{ "type": "get_status" }

// Request sensors
{ "type": "get_sensors" }

// Command: Start dosing
{
  "type": "command",
  "action": "start_dosing",
  "params": {
    "brand": "biobizz",
    "day": 21
  }
}

// Command: Stop dosing
{
  "type": "command",
  "action": "stop_dosing"
}

// Command: Start pump
{
  "type": "command",
  "action": "start_pump",
  "pump": 2,
  "duration": 5000
}

// Command: Stop pump
{
  "type": "command",
  "action": "stop_pump",
  "pump": 2
}
```

### Server → Client Messages:

```javascript
// Connected
{
  "type": "connected",
  "client_id": 123,
  "message": "Connected to WaterNode"
}

// Pong
{
  "type": "pong",
  "timestamp": 12345678
}

// Sensor Update (broadcasted every 2s)
{
  "type": "sensor_update",
  "timestamp": 12345678,
  "data": {
    "ph": 7.2,
    "ec": 1200,
    "tds": 600,
    "temp": 22.5,
    "floats": {
      "low": true,
      "mid": true,
      "high": false
    }
  }
}

// System Status
{
  "type": "system_status",
  "timestamp": 12345678,
  "sensors": {
    "ph": 7.2,
    "ec": 1200,
    "tds": 600,
    "temp": 22.5
  },
  "dosing": {
    "active": false,
    "target_ec": 1.2
  },
  "system": {
    "uptime": 3600,
    "free_heap": 276000,
    "wifi_rssi": -45
  }
}

// Dosing Progress
{
  "type": "dosing_progress",
  "timestamp": 12345678,
  "pump": 2,
  "ml_dosed": 15.5,
  "ml_total": 50.0,
  "percent": 31
}

// Alert
{
  "type": "alert",
  "timestamp": 12345678,
  "level": "warning",  // "info", "warning", "error"
  "message": "pH out of range"
}

// Command Result
{
  "type": "command_result",
  "action": "start_dosing",
  "success": true
}

// Error
{
  "type": "error",
  "message": "Invalid JSON"
}
```

---

## 🧪 TESTING MIT CURL:

### Test Status Endpoint:
```bash
curl http://192.168.178.198/api/status
```

### Test Sensors:
```bash
curl http://192.168.178.198/api/sensors
```

### Start Dosing:
```bash
curl -X POST http://192.168.178.198/api/dosing/start \
  -H "Content-Type: application/json" \
  -d '{"brand":"biobizz","day":21}'
```

### Stop Dosing:
```bash
curl -X POST http://192.168.178.198/api/dosing/stop
```

### Manual Pump Control:
```bash
curl -X POST http://192.168.178.198/api/pump \
  -H "Content-Type: application/json" \
  -d '{"pump":2,"state":true,"duration":5000}'
```

---

## 🧪 TESTING MIT JAVASCRIPT:

### REST API:
```javascript
// Get status
fetch('http://192.168.178.198/api/status')
  .then(r => r.json())
  .then(data => console.log(data));

// Start dosing
fetch('http://192.168.178.198/api/dosing/start', {
  method: 'POST',
  headers: { 'Content-Type': 'application/json' },
  body: JSON.stringify({ brand: 'biobizz', day: 21 })
})
  .then(r => r.json())
  .then(data => console.log(data));
```

### WebSocket:
```javascript
const ws = new WebSocket('ws://192.168.178.198/ws');

ws.onopen = () => {
  console.log('Connected!');
  // Request status
  ws.send(JSON.stringify({ type: 'get_status' }));
};

ws.onmessage = (event) => {
  const data = JSON.parse(event.data);
  console.log('Received:', data);
  
  if (data.type === 'sensor_update') {
    console.log('pH:', data.data.ph);
    console.log('EC:', data.data.ec);
  }
};

ws.onerror = (error) => {
  console.error('WebSocket error:', error);
};

ws.onclose = () => {
  console.log('Disconnected');
};
```

---

## 📝 NÄCHSTE SCHRITTE:

1. ✅ **Backend fertig** - REST API + WebSocket implementiert
2. ⏳ **PWA Frontend** - Vue.js Dashboard (kommt als nächstes)
3. ⏳ **Build System** - Vite + Deployment
4. ⏳ **Testing** - Integration Tests

---

## 🎯 FEATURES IMPLEMENTIERT:

### Backend (ESP32):
- ✅ AsyncWebServer (non-blocking)
- ✅ 13 REST API Endpoints
- ✅ WebSocket Real-time Streaming
- ✅ JSON Request/Response
- ✅ CORS Support
- ✅ Authentication (optional)
- ✅ Error Handling
- ✅ Multiple Client Support
- ✅ Broadcast to all clients
- ✅ Command handling

### WebSocket Events:
- ✅ Sensor updates (broadcasted every 2s)
- ✅ System status
- ✅ Dosing progress
- ✅ Alerts
- ✅ Command responses
- ✅ Ping/Pong

### Statistics:
- ✅ Client count tracking
- ✅ Request counter
- ✅ Uptime tracking

---

## 🔒 OPTIONAL: AUTHENTICATION

Aktiviere Authentication in main.cpp:

```cpp
// Set username and password
webServer.setAuthentication("admin", "yourpassword");
```

Browser fragt dann nach Login bei jedem API Request.

---

**Backend ist FERTIG!** ✅  
**Jetzt kommt das PWA Frontend!** 🚀
