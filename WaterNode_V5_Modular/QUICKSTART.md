# ⚡ QUICK START GUIDE

**Get WaterNode PWA Dashboard running in 5 minutes!**

---

## 📋 Prerequisites

- [x] ESP32-S3 board
- [x] PlatformIO installed
- [x] USB cable
- [x] WiFi credentials configured in your main.cpp

---

## 🚀 Installation Steps

### 1. Clone/Copy Project

```bash
# If using git
git clone <your-repo>
cd WaterNode_V5_PWA

# Or just extract the ZIP file
```

### 2. Install Dependencies

PlatformIO will automatically install all libraries on first build:

```bash
pio pkg install
```

**Libraries installed:**
- ESPAsyncWebServer
- AsyncTCP
- ArduinoJson
- (+ your existing sensors libs)

### 3. Upload Filesystem (PWA Files)

**This uploads the dashboard files from `data/` folder to ESP32:**

```bash
pio run --target uploadfs
```

**⚠️ Important:** Do this BEFORE uploading firmware!

### 4. Upload Firmware

```bash
pio run --target upload
```

### 5. Find Your ESP32 IP

Open Serial Monitor:

```bash
pio device monitor
```

Look for:
```
[WiFi] Connected!
[WiFi] IP Address: 192.168.178.198
[WebServer] ✅ PWA Server started!
[WebServer] URL: http://192.168.178.198
```

### 6. Open Dashboard

Open browser and go to:
```
http://192.168.178.198
```

**Done! 🎉**

---

## 🔧 Troubleshooting

### ❌ Can't upload filesystem

**Error:** `A fatal error occurred: Could not open port`

**Solution:**
1. Hold BOOT button on ESP32
2. Run `pio run --target uploadfs` again
3. Release BOOT when upload starts

### ❌ Dashboard shows "Connecting..."

**Check:**
```bash
# 1. Is WiFi connected?
pio device monitor
# Look for "[WiFi] Connected!"

# 2. Is server started?
# Look for "[WebServer] ✅ PWA Server started!"

# 3. Ping the ESP32
ping 192.168.178.198
```

**Solution:**
- Verify WiFi credentials in your code
- Check if ESP32 is on same network as your PC
- Try rebooting ESP32

### ❌ Compilation errors

```bash
# Clean and rebuild
pio run --target clean
pio run
```

### ❌ WebSocket not working

**Check in browser console (F12):**
```
WebSocket connection to 'ws://192.168.178.198/ws' failed
```

**Solution:**
1. Verify server is running (check Serial Monitor)
2. Check firewall settings
3. Try different browser (Chrome/Edge recommended)

---

## 📱 Install as PWA

### On Desktop (Chrome/Edge)

1. Click **🖥️ Install** button in address bar
2. Or: Menu → Install WaterNode...

### On Mobile (Chrome/Safari)

**Android:**
1. Open dashboard
2. Tap menu (⋮)
3. Tap "Install app" or "Add to Home screen"

**iOS:**
1. Open in Safari
2. Tap Share button
3. Tap "Add to Home Screen"

---

## 🎯 Next Steps

### Add Authentication

In `main.cpp`, uncomment:
```cpp
webServer.setAuthentication("admin", "waternode123");
```

### Change Broadcast Rate

In `main.cpp`:
```cpp
// Change from 2000ms to 5000ms
if (millis() - lastBroadcast >= 5000) {
    webServer.broadcastSensorData();
    lastBroadcast = millis();
}
```

### Customize Dashboard

Edit `data/index.html`:
- Change colors
- Modify layout
- Add new features

**Then re-upload filesystem:**
```bash
pio run --target uploadfs
```

---

## 📊 Check if Everything Works

### Test REST API

```bash
# Get system status
curl http://192.168.178.198/api/status

# Get sensors
curl http://192.168.178.198/api/sensors

# Start dosing
curl -X POST http://192.168.178.198/api/dosing/start \
  -H "Content-Type: application/json" \
  -d '{"brand":"biobizz","day":21}'
```

### Test WebSocket

Open browser console (F12) on dashboard:
```javascript
// Should see messages like:
// WebSocket connected!
// Received: {type: "sensor_update", data: {...}}
```

---

## 🆘 Still Having Issues?

1. **Check Serial Monitor** - Most errors show up here
2. **Check `README.md`** - Full documentation
3. **Check `INTEGRATION_GUIDE.md`** - Detailed API docs
4. **Check browser console** - JavaScript errors

---

## ✅ Success Checklist

- [ ] PlatformIO installed
- [ ] Project opened
- [ ] Dependencies installed (`pio pkg install`)
- [ ] Filesystem uploaded (`pio run --target uploadfs`)
- [ ] Firmware uploaded (`pio run --target upload`)
- [ ] Serial Monitor shows IP address
- [ ] Dashboard loads in browser
- [ ] WebSocket shows "Connected ✅"
- [ ] Sensor values update every 2 seconds

**All checked? You're ready to go! 🚀**

---

## 📝 Common Commands

```bash
# Upload filesystem
pio run --target uploadfs

# Upload firmware
pio run --target upload

# Monitor serial output
pio device monitor

# Clean build
pio run --target clean

# Upload + Monitor in one command
pio run --target upload && pio device monitor
```

---

**🌊 Enjoy your real-time hydroponic dashboard! 🌱**
