# 🌊 WaterNode V5.0 - PWA Dashboard Integration

**Complete Progressive Web App Dashboard for ESP32-S3 Hydroponic Control System**

## ✨ Features

### 🎨 Frontend (PWA)
- ✅ **Real-time WebSocket** - Live sensor data streaming (2s updates)
- ✅ **Progressive Web App** - Installable on mobile & desktop
- ✅ **Offline Support** - Service Worker with caching
- ✅ **Responsive Design** - Tailwind CSS, works on all devices
- ✅ **Zero Dependencies** - Pure JavaScript, no build step required
- ✅ **Auto-Reconnect** - Handles network interruptions gracefully

### ⚙️ Backend (ESP32)
- ✅ **AsyncWebServer** - Non-blocking, handles multiple clients
- ✅ **REST API** - 13 endpoints for full system control
- ✅ **WebSocket** - Real-time bidirectional communication
- ✅ **JSON Protocol** - Standard data format
- ✅ **CORS Enabled** - Development friendly
- ✅ **Optional Auth** - Basic authentication support
- ✅ **LittleFS** - File system for PWA assets

### 📊 Dashboard Display
- **Sensor Cards**: pH, EC, TDS, Temperature
- **Water Level**: Float sensor status with visual indicators
- **Dosing Control**: Start/Stop buttons with status
- **System Info**: WiFi, heap, uptime, client count
- **Connection Status**: Real-time connectivity indicator

---

## 📁 Project Structure

```
WaterNode_V5_PWA/
├── data/                          # PWA Frontend Files (Upload to LittleFS)
│   ├── index.html                # Main dashboard UI
│   ├── manifest.json             # PWA manifest
│   ├── service-worker.js         # Offline caching & PWA features
│   └── icons/
│       ├── icon-192.png          # PWA icon 192x192 (placeholder)
│       ├── icon-512.png          # PWA icon 512x512 (placeholder)
│       └── README.md             # Icon generation guide
│
├── src/
│   ├── Network/
│   │   ├── WebServerPWA.h        # WebServer header
│   │   └── WebServerPWA.cpp      # WebServer implementation (907 lines)
│   └── main.cpp                  # Your existing main with WebServer integration
│
├── platformio.ini                # Updated with WebServer libraries
├── README.md                     # This file
└── INTEGRATION_GUIDE.md          # Detailed integration instructions
```

---

## 🚀 Quick Start

### 1️⃣ Install Dependencies

The `platformio.ini` already includes all necessary libraries:

```ini
lib_deps = 
    me-no-dev/ESPAsyncWebServer@^1.2.3
    me-no-dev/AsyncTCP@^1.1.1
    bblanchon/ArduinoJson@^7.0.2
```

### 2️⃣ Upload Filesystem (PWA Files)

Upload the `data/` folder to LittleFS:

**PlatformIO:**
```bash
pio run --target uploadfs
```

**Arduino IDE:**
1. Install [ESP32 Filesystem Uploader](https://github.com/me-no-dev/arduino-esp32fs-plugin)
2. Tools → ESP32 Sketch Data Upload

### 3️⃣ Upload Firmware

```bash
pio run --target upload
```

### 4️⃣ Access Dashboard

Open in browser:
- **IP Address**: `http://192.168.178.198` (your ESP32's IP)
- **mDNS**: `http://waternode.local` (if mDNS enabled)

### 5️⃣ Install as PWA (Optional)

1. Open dashboard in Chrome/Edge
2. Click the **Install** button in the banner
3. Or use browser menu: **Install WaterNode...**

---

## 🔧 Integration into Your Project

The `main.cpp` already includes the WebServer integration. Key points:

### In `setup()`:

```cpp
#include "Network/WebServerPWA.h"

// Create instance
WebServerPWA webServer(80);

void setup() {
    // ... your existing code ...
    
    // Setup WiFi first
    setupWiFi();
    
    // Attach all components
    webServer.attachSensors(&phSensor, &ecSensor, &tempSensor, &floatSensors);
    webServer.attachPumps(&pumps);
    webServer.attachDosing(&ratioDosing);
    webServer.attachWiFi(&wifiManager);
    
    // Optional: Enable authentication
    // webServer.setAuthentication("admin", "waternode123");
    
    // Enable CORS for development
    webServer.enableCORS(true);
    
    // Start server
    if (wifiManager.isConnected()) {
        webServer.begin();
        Serial.printf("[WebServer] URL: http://%s\n", WiFi.localIP().toString().c_str());
    }
}
```

### In `loop()`:

```cpp
void loop() {
    // Handle WebSocket cleanup
    if (webServer.isRunning()) {
        webServer.handleClient();
    }
    
    // Broadcast sensor data every 2 seconds
    static unsigned long lastBroadcast = 0;
    if (webServer.isRunning() && millis() - lastBroadcast >= 2000) {
        webServer.broadcastSensorData();
        lastBroadcast = millis();
    }
    
    // ... your existing loop code ...
}
```

---

## 🌐 API Reference

### REST Endpoints

#### GET Endpoints
```
GET /api/status           → Complete system status (sensors + system + dosing)
GET /api/sensors          → Current sensor readings (pH, EC, TDS, temp)
GET /api/settings         → Current system settings
GET /api/dosing           → Dosing system status
GET /api/pumps            → Pump controller status
GET /api/wifi             → WiFi connection info
GET /api/system           → System info (uptime, heap, clients)
```

#### POST Endpoints
```
POST /api/dosing/start    → Start dosing cycle
     Body: {"brand": "biobizz", "day": 21}

POST /api/dosing/stop     → Stop dosing

POST /api/pump            → Manual pump control
     Body: {"pump": 2, "state": true, "duration": 5000}
```

#### PUT Endpoints
```
PUT /api/settings         → Update system settings
PUT /api/targets          → Update target pH/EC values
```

### WebSocket Protocol

**Connect:**
```javascript
ws://192.168.178.198/ws
```

**Client → Server:**
```json
// Ping
{"type": "ping"}

// Request status
{"type": "get_status"}

// Start dosing
{
  "type": "command",
  "action": "start_dosing",
  "params": {"brand": "biobizz", "day": 21}
}
```

**Server → Client:**
```json
// Sensor update (broadcasted every 2s)
{
  "type": "sensor_update",
  "timestamp": 12345678,
  "data": {
    "ph": 7.2,
    "ec": 1200,
    "tds": 600,
    "temp": 22.5,
    "floats": {"low": true, "mid": true, "high": false}
  }
}

// System status
{
  "type": "system_status",
  "sensors": {...},
  "dosing": {"active": false},
  "system": {"uptime": 3600, "free_heap": 276000}
}
```

---

## 🧪 Testing

### Test with cURL

```bash
# Get status
curl http://192.168.178.198/api/status

# Start dosing
curl -X POST http://192.168.178.198/api/dosing/start \
  -H "Content-Type: application/json" \
  -d '{"brand":"biobizz","day":21}'

# Stop dosing
curl -X POST http://192.168.178.198/api/dosing/stop
```

### Test with Browser Console

```javascript
// REST API
fetch('http://192.168.178.198/api/status')
  .then(r => r.json())
  .then(console.log);

// WebSocket
const ws = new WebSocket('ws://192.168.178.198/ws');
ws.onopen = () => ws.send(JSON.stringify({type: 'get_status'}));
ws.onmessage = (e) => console.log(JSON.parse(e.data));
```

---

## 🎨 Customization

### Change Dashboard Theme

Edit `data/index.html`:
```html
<!-- Change color scheme -->
<div class="bg-gray-900">  <!-- Background -->
<div class="from-blue-900">  <!-- pH card color -->
```

### Add Authentication

In `main.cpp`:
```cpp
webServer.setAuthentication("admin", "your_password");
```

### Adjust Broadcast Interval

In `main.cpp`:
```cpp
// Change from 2000ms to 5000ms
if (millis() - lastBroadcast >= 5000) {
    webServer.broadcastSensorData();
    lastBroadcast = millis();
}
```

### Custom Icons

Replace placeholder icons in `data/icons/`:
- `icon-192.png` - 192x192px
- `icon-512.png` - 512x512px

See `data/icons/README.md` for icon generation tools.

---

## 📝 Known Issues & Solutions

### Issue: Dashboard shows "Connecting..." forever

**Solutions:**
1. Check ESP32 WiFi connection
2. Verify IP address matches in browser
3. Check Serial Monitor for server start message
4. Ensure filesystem was uploaded (`pio run --target uploadfs`)

### Issue: PWA install button doesn't appear

**Solutions:**
1. Must use HTTPS or localhost for PWA features
2. Ensure `manifest.json` was uploaded
3. Check browser console for service worker errors
4. Try Chrome/Edge (best PWA support)

### Issue: WebSocket disconnects frequently

**Solutions:**
1. Increase ESP32 WiFi power: `WiFi.setTxPower(WIFI_POWER_19_5dBm)`
2. Reduce broadcast frequency in `loop()`
3. Check router settings (some routers kill idle connections)

### Issue: Compilation errors

**Solutions:**
1. Update PlatformIO: `pio pkg update`
2. Clean build: `pio run --target clean`
3. Check library versions in `platformio.ini`

---

## 🔒 Security Notes

### Production Deployment

**Always enable authentication:**
```cpp
webServer.setAuthentication("admin", "strong_password_here");
```

**Use HTTPS:**
- Consider ESP32 with mTLS
- Or use reverse proxy (nginx)

**Disable CORS:**
```cpp
webServer.enableCORS(false);
```

---

## 📊 Performance

### Memory Usage
- **Heap**: ~40KB for WebServer + WebSocket
- **Flash**: ~400KB for libraries
- **Data**: ~20KB for PWA files

### Concurrent Clients
- **WebSocket**: Up to 4 simultaneous clients
- **HTTP**: Multiple (AsyncWebServer handles queuing)

### Network
- **WebSocket**: ~1KB/s per client (2s broadcasts)
- **HTTP**: On-demand only

---

## 🤝 Contributing

Found a bug? Want to improve the dashboard?

1. Fork the repository
2. Create feature branch
3. Make your changes
4. Test thoroughly
5. Submit pull request

---

## 📜 License

This project is part of the WaterNode V5.0 system.

---

## 🙏 Credits

**Built with:**
- [ESPAsyncWebServer](https://github.com/me-no-dev/ESPAsyncWebServer) - Async HTTP
- [ArduinoJson](https://arduinojson.org/) - JSON parsing
- [Tailwind CSS](https://tailwindcss.com/) - UI styling

**Created by:** Andy (Techno DJ & Embedded Systems Developer)

---

## 📞 Support

Issues? Questions?

1. Check `INTEGRATION_GUIDE.md` for detailed instructions
2. Review Serial Monitor output
3. Test API with curl/browser console
4. Check WebSocket connection in browser DevTools

---

**🌊 Happy Growing! 🌱**
