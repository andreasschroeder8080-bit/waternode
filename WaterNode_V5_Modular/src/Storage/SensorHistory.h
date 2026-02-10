#ifndef SENSOR_HISTORY_H
#define SENSOR_HISTORY_H

/**
 * @file SensorHistory.h
 * @brief Sensor History Storage with LittleFS Ring-Buffer
 * @version 5.0.22-HISTORY
 * 
 * Features:
 * - Persistent sensor history in LittleFS
 * - Ring-buffer for efficient storage (no fragmentation)
 * - Configurable recording interval (default: 5 min)
 * - Up to 7 days of history (2016 entries @ 5min)
 * - Binary format for efficiency (~24KB total)
 * - Thread-safe write operations
 */

#include <Arduino.h>
#include <LittleFS.h>

// Configuration
#define HISTORY_FILE_PATH       "/history.bin"
#define HISTORY_MAX_ENTRIES     2016        // 7 days @ 5min intervals
#define HISTORY_DEFAULT_INTERVAL 300000     // 5 minutes in ms
#define HISTORY_MAGIC_NUMBER    0x574E4853  // "WNHS" - WaterNode History Storage

/**
 * Single history entry - 16 bytes aligned
 */
struct HistoryEntry {
    uint32_t timestamp;     // Unix timestamp (seconds since epoch) or millis/1000
    float ph;               // pH value (0-14)
    float ec;               // EC value in µS/cm
    float temp;             // Temperature in °C
};

/**
 * File header for history storage - 32 bytes
 */
struct HistoryHeader {
    uint32_t magic;         // Magic number for validation
    uint32_t version;       // File format version
    uint32_t maxEntries;    // Maximum entries in ring buffer
    uint32_t writeIndex;    // Next write position (0 to maxEntries-1)
    uint32_t entryCount;    // Actual number of entries (0 to maxEntries)
    uint32_t intervalMs;    // Recording interval in milliseconds
    uint32_t reserved[2];   // Reserved for future use
};

/**
 * Statistics structure for API response
 */
struct HistoryStats {
    float phMin, phMax, phAvg;
    float ecMin, ecMax, ecAvg;
    float tempMin, tempMax, tempAvg;
    uint32_t entryCount;
    uint32_t oldestTimestamp;
    uint32_t newestTimestamp;
};

/**
 * SensorHistory - Ring-buffer based sensor history storage
 */
class SensorHistory {
public:
    SensorHistory();
    
    /**
     * Initialize the history system
     * @return true if successful
     */
    bool begin();
    
    /**
     * Add a new sensor reading to history
     * Automatically manages ring-buffer overflow
     * @param ph pH value
     * @param ec EC value in µS/cm
     * @param temp Temperature in °C
     * @return true if successfully written
     */
    bool addEntry(float ph, float ec, float temp);
    
    /**
     * Check if it's time to record (based on interval)
     * Call this in loop() and record if true
     * @return true if interval elapsed since last recording
     */
    bool shouldRecord();
    
    /**
     * Record current sensor values if interval elapsed
     * Convenience method combining shouldRecord() + addEntry()
     * @param ph pH value
     * @param ec EC value in µS/cm  
     * @param temp Temperature in °C
     * @return true if recorded, false if interval not elapsed yet
     */
    bool recordIfDue(float ph, float ec, float temp);
    
    /**
     * Get entries for a specific time period
     * @param entries Output array (caller must allocate)
     * @param maxCount Maximum entries to return
     * @param hoursBack How many hours of history (1, 6, 24, 168)
     * @return Actual number of entries returned
     */
    uint32_t getEntries(HistoryEntry* entries, uint32_t maxCount, uint32_t hoursBack = 24);
    
    /**
     * Get statistics for a time period
     * @param hoursBack How many hours to analyze
     * @return Statistics structure
     */
    HistoryStats getStats(uint32_t hoursBack = 24);
    
    /**
     * Get total number of stored entries
     */
    uint32_t getEntryCount() const { return _header.entryCount; }
    
    /**
     * Get recording interval in milliseconds
     */
    uint32_t getIntervalMs() const { return _header.intervalMs; }
    
    /**
     * Set recording interval
     * @param intervalMs Interval in milliseconds (minimum 60000 = 1 minute)
     */
    void setInterval(uint32_t intervalMs);
    
    /**
     * Clear all history data
     */
    void clear();
    
    /**
     * Check if history system is initialized
     */
    bool isInitialized() const { return _initialized; }
    
    /**
     * Get estimated time reference
     * Since ESP32 doesn't have RTC, we use millis() offset
     * Call setTimeReference() when NTP time is available
     */
    uint32_t getCurrentTimestamp() const;
    
    /**
     * Set time reference from NTP or external source
     * @param unixTimestamp Current Unix timestamp
     */
    void setTimeReference(uint32_t unixTimestamp);
    
private:
    HistoryHeader _header;
    bool _initialized;
    unsigned long _lastRecordTime;
    uint32_t _bootTimestamp;        // Unix timestamp at boot (from NTP)
    unsigned long _bootMillis;      // millis() when timestamp was set
    
    bool loadHeader();
    bool saveHeader();
    bool writeEntry(uint32_t index, const HistoryEntry& entry);
    bool readEntry(uint32_t index, HistoryEntry& entry);
    uint32_t getFileOffset(uint32_t index) const;
    void initializeFile();
};

#endif // SENSOR_HISTORY_H