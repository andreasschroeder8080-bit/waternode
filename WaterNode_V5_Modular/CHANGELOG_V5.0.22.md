# WaterNode V5.0.22-RDWC-FIXED - Changelog

## 🐛 Bugs Behoben

### 1. Grow Days nicht auto-inkrementiert
**Problem:** Grow Tag wurde nicht automatisch hochgezählt
**Lösung:** 
- `StorageManager::updateDayFromNTP()` hinzugefügt
- Automatische Berechnung basierend auf NTP-Zeit
- Stündliche Überprüfung im main loop

### 2. IP/MAC zeigen "--" im Dashboard
**Problem:** System Tab zeigte "--" statt echter IP/MAC
**Lösung:**
- `handleGetSystem()` erweitert um IP, MAC, Storage, NTP
- `broadcastSystemStatus()` inkludiert jetzt IP/MAC
- `updateSystemInfo()` JavaScript erweitert
- `fetchSystemInfo()` API Call alle 30 Sekunden

### 3. Storage Info zeigt nichts
**Problem:** Storage-Bereich im Dashboard leer
**Lösung:**
- LittleFS used/free/total zur API hinzugefügt
- Statistics (total_doses, total_volume) hinzugefügt
- JavaScript für Storage-Display gefixt

### 4. WiFi Crash nach ~2 Tagen
**Problem:** WebIF nach einiger Zeit nicht mehr erreichbar
**Lösung:**
- WiFi Watchdog in main.cpp loop
- Prüfung alle 30 Sekunden
- 5x Reconnect-Versuche
- Auto-Reboot nach 5 Minuten ohne WiFi

### 5. Dashboard Version hardcoded (NEU!)
**Problem:** Terminal zeigte alte Version "V5.0.24-EXPORT" statt aktuelle
**Lösung:**
- Alle hardcoded Versionen entfernt
- Firmware-Version wird jetzt aus `/api/system` geladen
- Terminal zeigt echte ESP32-Firmware-Version

### 6. pH Startup-Glitch NOTFALL (NEU!)
**Problem:** Beim Boot kurzzeitig pH 3.4, löst NOTFALL-Alarm aus
**Lösung:**
- Sensor-Warmup Phase (5 Readings) in main.cpp
- Erste Readings werden mit sicheren Defaults ersetzt
- Safety-Check in Dashboard wartet 15 Sekunden nach Laden
- Serial Log zeigt "Warmup 1/5... 2/5... ✅ Complete"

---

## 📝 Geänderte Dateien

| Datei | Änderung |
|-------|----------|
| `src/Storage/StorageManager.h` | `updateDayFromNTP()` Deklaration |
| `src/Storage/StorageManager.cpp` | `updateDayFromNTP()` Implementation |
| `src/Network/WebServerPWA.cpp` | `handleGetSystem()` + `broadcastSystemStatus()` erweitert |
| `src/main.cpp` | WiFi Watchdog + Sensor Warmup |
| `data/index.html` | Dynamische Version + Safety Warmup |
| `src/Config/Config.h` | Version 5.0.22-RDWC-FIXED |

---

## 🚀 Installation

```bash
# Firmware kompilieren und flashen
pio run -t upload

# WICHTIG: Dashboard auch flashen!
pio run -t uploadfs
```

---

## ✅ Nach dem Update prüfen

### Serial Monitor (sollte erscheinen):
```
[Sensors] 🔄 Warmup 1/5 - Stabilizing...
[Sensors] 🔄 Warmup 2/5 - Stabilizing...
[Sensors] 🔄 Warmup 3/5 - Stabilizing...
[Sensors] 🔄 Warmup 4/5 - Stabilizing...
[Sensors] 🔄 Warmup 5/5 - Stabilizing...
[Sensors] ✅ Warmup complete - Readings now valid
[NTP] ✅ Time synced: 08.12.2024 23:45:00
[WiFi] ✅ Connected! Signal: -65 dBm
```

### Dashboard Terminal:
```
[INFO] 🚀 Firmware: 5.0.22-RDWC-FIXED
[INFO] ✅ Sensor warmup complete - Readings valid
```

### Dashboard System Tab:
- **Firmware:** `5.0.22-RDWC-FIXED` (nicht mehr hardcoded!)
- **IP Address:** `192.168.178.xxx` ✅
- **MAC Address:** Echte MAC ✅
- **Storage:** Echte Werte ✅

---

## ⚠️ Bekannte Verhaltensänderungen

### Sensor Warmup
- Erste 5 Sensor-Readings zeigen sichere Defaults
- pH/EC stabilisieren sich nach ~25 Sekunden (5 × 5s Intervall)
- NOTFALL-Alarme werden in den ersten 15 Sekunden unterdrückt

### WiFi Watchdog
- Automatischer Reconnect bei Verbindungsverlust
- Auto-Reboot nach 5 Minuten ohne Verbindung
- Log-Meldung: "WiFi disconnected - attempt X/10"

---

**Datum:** 08.12.2024
**Version:** V5.0.22-RDWC-FIXED
