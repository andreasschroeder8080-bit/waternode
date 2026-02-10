#ifndef DOSING_HISTORY_H
#define DOSING_HISTORY_H

/**
 * @file DosingHistory.h
 * @brief Dosing History Storage with LittleFS Ring-Buffer
 * @version 5.0.24
 * 
 * Features:
 * - Persistent dosing history in LittleFS
 * - Ring-buffer for efficient storage
 * - Up to 200 dosing events (~2 weeks)
 * - Per-pump statistics
 * - Export to CSV/JSON
 */

#include <Arduino.h>
#include <LittleFS.h>

// Configuration
#define DOSING_HISTORY_FILE     "/dosing.bin"
#define DOSING_MAX_ENTRIES      200         // ~2 weeks of dosing events
#define DOSING_MAGIC_NUMBER     0x574E4448  // "WNDH" - WaterNode Dosing History

// Pump names for display
#define NUM_PUMPS 8
static const char* PUMP_NAMES[NUM_PUMPS] = {
    "pH Down", "pH Up", "Base A", "Base B", 
    "Bloom", "CalMag", "Booster", "Wasser"
};

/**
 * Single dosing event - 16 bytes aligned
 */
struct DosingEntry {
    uint32_t timestamp;     // Unix timestamp
    uint8_t pumpIndex;      // 0-7
    uint8_t reason;         // 0=Manual, 1=Auto pH, 2=Auto EC, 3=Scheduled
    uint16_t durationMs;    // Pump runtime in ms
    float mlDosed;          // Volume dosed in ml
    uint8_t reserved[2];    // Padding for alignment
};

/**
 * Dosing reasons
 */
enum class DosingReason : uint8_t {
    MANUAL = 0,
    AUTO_PH = 1,
    AUTO_EC = 2,
    SCHEDULED = 3,
    RATIO = 4
};

/**
 * File header - 32 bytes
 */
struct DosingHeader {
    uint32_t magic;
    uint32_t version;
    uint32_t maxEntries;
    uint32_t writeIndex;
    uint32_t entryCount;
    uint32_t reserved[3];
};

/**
 * Per-pump statistics
 */
struct PumpStats {
    uint32_t count;         // Number of doses
    float totalMl;          // Total volume dosed
    uint32_t lastTimestamp; // Last dose timestamp
};

/**
 * Overall dosing statistics
 */
struct DosingStats {
    uint32_t totalDoses;
    float totalVolume;
    uint32_t oldestTimestamp;
    uint32_t newestTimestamp;
    PumpStats pumps[NUM_PUMPS];
};

/**
 * DosingHistory - Ring-buffer based dosing event storage
 */
class DosingHistory {
public:
    DosingHistory();
    
    /**
     * Initialize the history system
     */
    bool begin();
    
    /**
     * Record a dosing event
     */
    bool addEntry(uint8_t pumpIndex, float mlDosed, uint16_t durationMs, 
                  DosingReason reason = DosingReason::MANUAL);
    
    /**
     * Get entries for a time period
     * @param entries Output array
     * @param maxCount Max entries to return
     * @param hoursBack Hours of history (0 = all)
     * @return Number of entries returned
     */
    uint32_t getEntries(DosingEntry* entries, uint32_t maxCount, uint32_t hoursBack = 24);
    
    /**
     * Get statistics for a time period
     */
    DosingStats getStats(uint32_t hoursBack = 168);  // Default 7 days
    
    /**
     * Get today's statistics
     */
    DosingStats getTodayStats();
    
    /**
     * Export to CSV format
     * @param output String to append CSV data
     * @param hoursBack Hours of history
     */
    void exportCSV(String& output, uint32_t hoursBack = 168);
    
    /**
     * Export to JSON format
     * @param output String to append JSON data
     * @param hoursBack Hours of history
     */
    void exportJSON(String& output, uint32_t hoursBack = 168);
    
    /**
     * Clear all history
     */
    void clear();
    
    /**
     * Get entry count
     */
    uint32_t getEntryCount() const { return _header.entryCount; }
    
    /**
     * Check if initialized
     */
    bool isInitialized() const { return _initialized; }
    
    /**
     * Set time reference from NTP
     */
    void setTimeReference(uint32_t unixTimestamp);
    
    /**
     * Get current timestamp
     */
    uint32_t getCurrentTimestamp() const;
    
private:
    DosingHeader _header;
    bool _initialized;
    uint32_t _bootTimestamp;
    unsigned long _bootMillis;
    
    bool loadHeader();
    bool saveHeader();
    bool writeEntry(uint32_t index, const DosingEntry& entry);
    bool readEntry(uint32_t index, DosingEntry& entry);
    uint32_t getFileOffset(uint32_t index) const;
    void initializeFile();
};

#endif // DOSING_HISTORY_H