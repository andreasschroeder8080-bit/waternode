# 🚰 AutoFill System - Integration Guide

**Automatisches Nachfüll-System für RDWC mit Float Switch Steuerung**

---

## 📋 Übersicht

Das AutoFill-System füllt automatisch Wasser nach, wenn Float 3 (100%) nicht mehr aktiv ist.

### Float Switch Konfiguration:
- **Float 1:** 50% (LOW)
- **Float 2:** 80% (MED)  
- **Float 3:** 100% (HIGH) ← Zielstand!

### Features:
- ✅ Startet automatisch wenn unter 100%
- ✅ Läuft **mindestens 1 Minute** (verhindert kurze Impulse)
- ✅ Stoppt wenn Float 3 wieder aktiv
- ✅ Einstellbare Dosierzeit
- ✅ Safety Timeout (max 10 Minuten)
- ✅ Statistik-Tracking

---

## 🚀 Step 1: Config.h erweitern

```cpp
// In src/Config/Config.h

// Debug flags
#ifndef WN_DEBUG_AUTOFILL
#define WN_DEBUG_AUTOFILL true  // Enable AutoFill debug
#endif

// AutoFill Configuration
#define AUTOFILL_MIN_RUNTIME 60000      // 1 Minute minimum
#define AUTOFILL_MAX_RUNTIME 600000     // 10 Minuten maximum
#define AUTOFILL_TARGET_LEVEL FLOAT_HIGH // Ziel: 100% (Float 3)
```

---

## 🚀 Step 2: main.cpp Integration

### Global Objects hinzufügen

```cpp
// In main.cpp
#include "AutoFill/AutoFillController.h"

// Global objects
AutoFillController autoFill;  // ADD THIS
FloatSensors floatSensors;
PumpController pumps;
ReservoirManager reservoir;
PHSensor phSensor;
ECSensor ecSensor;
TempSensor tempSensor;
```

### setup() erweitern

```cpp
void setup() {
    Serial.begin(115200);
    delay(100);
    
    Serial.println("=================================");
    Serial.println("  WaterNode V5.0 - RDWC AutoFill");
    Serial.println("=================================");
    
    // Initialize I2C, sensors, etc.
    Wire.begin(I2C_SDA, I2C_SCL);
    ads.begin();
    sensors.begin();
    
    // Initialize float sensors FIRST
    Serial.print("[FloatSensors] Initializing... ");
    floatSensors.begin();
    Serial.println("OK");
    
    // Initialize reservoir
    Serial.print("[ReservoirManager] Initializing... ");
    reservoir.begin();
    reservoir.setReservoirVolume(60.0f);  // Your tank size
    Serial.println("OK");
    
    // Initialize pumps
    Serial.print("[PumpController] Initializing... ");
    pumps.begin();
    Serial.println("OK");
    
    // Initialize sensors
    phSensor.begin(&ads);
    ecSensor.begin(&ads);
    tempSensor.begin(&sensors);
    
    // ===== INITIALIZE AUTO-FILL =====
    Serial.print("[AutoFill] Initializing... ");
    autoFill.begin();
    
    // Attach components
    autoFill.attachFloatSensors(&floatSensors);
    autoFill.attachPumpController(&pumps);
    autoFill.attachReservoir(&reservoir);
    
    // Configure timing
    autoFill.setMinimumRuntime(AUTOFILL_MIN_RUNTIME);      // 1 minute
    autoFill.setMaximumRuntime(AUTOFILL_MAX_RUNTIME);      // 10 minutes
    autoFill.setTargetLevel(AUTOFILL_TARGET_LEVEL);        // Float 3 (100%)
    
    // Enable auto mode
    autoFill.setMode(AUTOFILL_AUTO);
    
    Serial.println("OK");
    
    // Print initial status
    autoFill.printStatus();
    
    Serial.println("\n✅ RDWC System with AutoFill Ready!\n");
}
```

### loop() erweitern

```cpp
void loop() {
    static unsigned long lastSensorRead = 0;
    static unsigned long lastStatusPrint = 0;
    
    unsigned long now = millis();
    
    // ===== UPDATE FLOAT SENSORS =====
    floatSensors.update();
    
    // ===== UPDATE RESERVOIR =====
    FloatState currentFloat = floatSensors.getState();
    reservoir.update(currentFloat);
    
    // ===== UPDATE AUTO-FILL (WICHTIG!) =====
    bool isRefilling = autoFill.update();
    
    // If refilling just completed, read sensors for dilution calculation
    static bool wasRefilling = false;
    if (wasRefilling && !isRefilling) {
        // Refill just finished - read sensors
        delay(5000);  // Wait for mixing
        
        float temp = tempSensor.getTemperature();
        float ec = ecSensor.readEC(temp);
        float ph = phSensor.readPH();
        float waterAdded = autoFill.getWaterAdded();
        
        // Notify reservoir (this will recalculate EC/pH)
        reservoir.onWaterAdded(waterAdded, ec, ph);
        
#ifdef WN_DEBUG_AUTOFILL
        Serial.println("\n[AutoFill] Refill completed - sensors updated");
        Serial.printf("  Water added: %.2fL\n", waterAdded);
        Serial.printf("  EC: %.0f µS/cm\n", ec);
        Serial.printf("  pH: %.2f\n", ph);
#endif
    }
    wasRefilling = isRefilling;
    
    // ===== READ SENSORS (if not refilling) =====
    if (!isRefilling && (now - lastSensorRead >= SENSOR_READ_INTERVAL)) {
        float temp = tempSensor.getTemperature();
        float ph = phSensor.readPH();
        float ec = ecSensor.readEC(temp);
        float tds = ecSensor.getTDS();
        
        lastSensorRead = now;
        
        // Your dosing logic here
        // ...
    }
    
    // ===== PRINT STATUS (every 30 seconds) =====
    if (now - lastStatusPrint >= 30000) {
        printDashboard();
        lastStatusPrint = now;
    }
    
    // ===== SERIAL COMMANDS =====
    handleSerialCommands();
}
```

---

## 🚀 Step 3: Serial Commands

Füge diese Commands für manuelle Steuerung hinzu:

```cpp
void handleSerialCommands() {
    if (!Serial.available()) return;
    
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    
    // ===== AUTO-FILL COMMANDS =====
    
    if (cmd == "fill.start") {
        if (autoFill.startRefill()) {
            Serial.println("✓ Manual refill started");
        } else {
            Serial.println("✗ Could not start refill");
        }
    }
    else if (cmd == "fill.stop") {
        if (autoFill.stopRefill()) {
            Serial.println("✓ Refill stopped");
        } else {
            Serial.println("✗ Not currently refilling");
        }
    }
    else if (cmd == "fill.status") {
        autoFill.printStatus();
    }
    else if (cmd == "fill.auto") {
        autoFill.setMode(AUTOFILL_AUTO);
        Serial.println("✓ Auto-fill enabled");
    }
    else if (cmd == "fill.disable") {
        autoFill.setMode(AUTOFILL_DISABLED);
        Serial.println("✓ Auto-fill disabled");
    }
    else if (cmd.startsWith("fill.mintime ")) {
        // Set minimum runtime: fill.mintime 90
        uint32_t seconds = cmd.substring(13).toInt();
        autoFill.setMinimumRuntime(seconds * 1000);
        Serial.printf("✓ Minimum runtime: %lu seconds\n", seconds);
    }
    else if (cmd.startsWith("fill.dosetime ")) {
        // Set target dosing time: fill.dosetime 120
        uint32_t seconds = cmd.substring(14).toInt();
        autoFill.setTargetDosingTime(seconds * 1000);
        Serial.printf("✓ Target dosing time: %lu seconds\n", seconds);
    }
    else if (cmd == "fill.reset") {
        autoFill.resetStatistics();
        Serial.println("✓ Statistics reset");
    }
    
    // ... your other commands ...
}
```

---

## 🎮 Verwendung - Beispiele

### Automatischer Betrieb (Standard)

```
System läuft automatisch:

1. Float 3 (100%) ist aktiv → System idle
2. Wasser sinkt → Float 3 inaktiv
3. AutoFill startet Pumpe 7 (REFILL)
4. Läuft mindestens 1 Minute
5. Stoppt wenn Float 3 wieder aktiv
6. Wartet 5 Sekunden für Mixing
7. Liest EC/pH neu
8. Berechnet Verdünnung
```

### Manuelle Befehle

```
fill.status          - Zeigt Status an
fill.start           - Manuell starten
fill.stop            - Manuell stoppen
fill.auto            - Auto-Modus aktivieren
fill.disable         - Auto-Modus deaktivieren
fill.mintime 90      - Minimum 90 Sekunden
fill.dosetime 120    - Ziel: 120 Sekunden extra
fill.reset           - Statistik zurücksetzen
```

---

## 📊 Status Display Beispiel

```
╔══════════════════════════════════════╗
║      AUTO-FILL STATUS               ║
╠══════════════════════════════════════╣
║ Mode:       AUTO                     
║ State:      RUNNING                  
╠──────────────────────────────────────╣
║ Target:     Float 3 (100%)           
║ Current:    Float 2 (below target)
╠──────────────────────────────────────╣
║ Min time:   60 seconds
║ Max time:   600 seconds (safety)
╠──────────────────────────────────────╣
║ Currently Refilling:
║   Runtime:  45 seconds
║   Added:    0.75 L
║   Remaining: 15 s (to minimum)
╠──────────────────────────────────────╣
║ Statistics:
║   Refills:  12 times
║   Total:    125.5 L added
║   Average:  10.5 L per refill
╚══════════════════════════════════════╝
```

---

## ⚙️ Konfiguration - Anpassungen

### Minimum Runtime anpassen

```cpp
// Für kleinere Tanks (30L)
autoFill.setMinimumRuntime(30000);  // 30 Sekunden

// Standard (60L)
autoFill.setMinimumRuntime(60000);  // 1 Minute

// Für größere Tanks (120L)
autoFill.setMinimumRuntime(120000); // 2 Minuten
```

**Warum Minimum Runtime?**
- Verhindert zu kurze Pump-Impulse
- Gibt Zeit für ordentliches Auffüllen
- Schont Pumpe und Relais

### Target Dosing Time (optional)

```cpp
// Stop genau nach Minimum (wenn Float 3 aktiv)
autoFill.setTargetDosingTime(0);

// Laufe mindestens 2 Minuten gesamt
autoFill.setMinimumRuntime(60000);    // 1 min minimum
autoFill.setTargetDosingTime(60000);  // +1 min = 2 min total

// Laufe 5 Minuten egal was passiert
autoFill.setMinimumRuntime(60000);     // 1 min minimum
autoFill.setTargetDosingTime(240000);  // +4 min = 5 min total
```

### Safety Timeout

```cpp
// Standard: 10 Minuten maximum
autoFill.setMaximumRuntime(600000);

// Für größere Systeme: 15 Minuten
autoFill.setMaximumRuntime(900000);
```

**Wichtig:** Safety Timeout verhindert Überlauf bei defekten Float Switches!

---

## 🧪 Testing Procedure

### Test 1: Automatischer Start

1. System im Auto-Mode
2. Manuell Wasser ablassen (Float 3 inaktiv)
3. Warte auf Auto-Start
4. Prüfe: Pumpe läuft

**Erwartung:** System startet automatisch

### Test 2: Minimum Runtime

1. Start mit `fill.start`
2. Float 3 wird aktiv nach 30 Sekunden
3. System läuft weiter
4. Stoppt erst nach 60 Sekunden

**Erwartung:** Läuft mindestens 1 Minute

### Test 3: Target Level

1. Start mit niedrigem Wasserstand
2. System füllt auf
3. Float 3 wird aktiv
4. Nach Minimum: Stop

**Erwartung:** Stoppt bei Float 3 aktiv

### Test 4: Safety Timeout

1. Setze kurzen Timeout: `fill.maxtime 120`
2. Start refill
3. Deaktiviere Float 3 (simuliere Defekt)
4. Warte 2 Minuten

**Erwartung:** System stoppt nach 2 Minuten mit ERROR

### Test 5: Dilution Tracking

1. Notiere EC/pH vor Refill
2. Refill läuft
3. Nach Stop: Neue EC/pH Werte
4. Check Reservoir Status

**Erwartung:** Dilution Event geloggt

---

## ⚠️ Wichtige Hinweise

### Float Switch Positionierung

```
Tank (60L):
├─ Float 3 (100%) → 60L  ← ZIEL
├─ Float 2 (80%)  → 48L
├─ Float 1 (50%)  → 30L
└─ Bottom         → 0L
```

### Pump Calibration

Refill-Pumpe (Pump 7) sollte kalibriert sein:

```cpp
// Messe tatsächliche Flow Rate
float mlPerSecond = 16.67f;  // z.B. 1L/min = 16.67ml/s
pumps.calibrate(PUMP_REFILL, mlPerSecond);
```

### Wiring Check

```
Pump 7 (REFILL):
- GPIO: 13 (PUMP_REFILL)
- Relay: Channel 7
- Power: 12V
- Function: Refill pump
```

### Sensor Delays

Nach Refill:
1. Pumpe stop
2. Warte 5 Sekunden (Mixing)
3. Lese EC/pH
4. Berechne Dilution

---

## 🐛 Troubleshooting

### Pumpe startet nicht

**Check:**
- `fill.status` - Ist Mode = AUTO?
- Float Sensors - Ist Float 3 inaktiv?
- Pump Controller - Ist Pump 7 funktional?

**Fix:**
```
fill.disable
fill.auto
fill.start  // Manueller Test
```

### Läuft zu lange

**Check:**
- Float 3 Position - Ist er erreichbar?
- Float 3 Verkabelung - Signal kommt an?
- Maximum Runtime - Zu hoch gesetzt?

**Fix:**
```
fill.stop           // Sofort stoppen
fill.maxtime 180    // Kürzeres Timeout
```

### Stoppt zu früh

**Check:**
- Minimum Runtime - Zu kurz?
- Float 3 - Aktiviert zu früh?

**Fix:**
```
fill.mintime 120    // Längeres Minimum
```

### Error State

**Check:**
```
fill.status
```

Zeigt Fehler: "Maximum runtime exceeded" oder "Components not attached"

**Fix:**
```
fill.reset      // Reset error
fill.status     // Check wieder
```

### Statistik falsch

**Reset:**
```
fill.reset      // Nullt Statistik
```

---

## 📈 Erwartete Performance

### Typische Werte (60L RDWC, 1L/min Refill)

```
Start:          Float 2 aktiv (48L, 80%)
Target:         Float 3 aktiv (60L, 100%)
Water needed:   ~12L
Runtime:        ~12 minutes
Min runtime:    1 minute (enforced)
Actual runtime: ~12 minutes
```

### Daily Operations

```
Verbrauch:      10-15 L/day
Refills:        1-2x täglich
Avg per refill: 8-12L
Runtime:        8-12 minutes each
```

---

## ✅ Integration Complete!

Nach dieser Integration hast du:

- ✅ Float 1, 2, 3 richtig konfiguriert (50%, 80%, 100%)
- ✅ Automatisches Nachfüllen bei < 100%
- ✅ Mindestens 1 Minute Laufzeit
- ✅ Einstellbare Dosierzeit
- ✅ Safety Features
- ✅ Dilution Tracking
- ✅ Statistiken

**Dein RDWC System füllt sich jetzt automatisch!** 🚰

---

## 🎯 Next Steps

1. Installiere Float Switches in Tank
2. Kalibriere Positionen (50%, 80%, 100%)
3. Teste manuell: `fill.start` und `fill.stop`
4. Aktiviere Auto: `fill.auto`
5. Überwache ersten Auto-Refill
6. Passe Timing an falls nötig

**Ready to go!** 🚀
