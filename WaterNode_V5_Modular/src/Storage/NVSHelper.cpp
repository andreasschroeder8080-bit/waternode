/**
 * NVSHelper.cpp
 * Implementation of Non-Volatile Storage wrapper
 */

#include "NVSHelper.h"

bool NVSHelper::begin() {
    // Preferences library automatically initializes NVS
    // Just clear any error state
    lastError[0] = '\0';
    return true;
}

bool NVSHelper::openNamespace(const char* namespaceName, bool readOnly) {
    if (namespaceOpen) {
        closeNamespace();
    }

    if (strlen(namespaceName) > 15) {
        setError("Namespace name too long (max 15 chars)");
        return false;
    }

    bool success = preferences.begin(namespaceName, readOnly);
    if (success) {
        namespaceOpen = true;
        lastError[0] = '\0';
    } else {
        setError("Failed to open namespace");
        namespaceOpen = false;
    }

    return success;
}

void NVSHelper::closeNamespace() {
    if (namespaceOpen) {
        preferences.end();
        namespaceOpen = false;
    }
}

bool NVSHelper::clearNamespace() {
    if (!namespaceOpen) {
        setError("No namespace open");
        return false;
    }

    bool success = preferences.clear();
    if (!success) {
        setError("Failed to clear namespace");
    }

    return success;
}

bool NVSHelper::keyExists(const char* key) {
    if (!namespaceOpen) {
        return false;
    }

    return preferences.isKey(key);
}

// Write implementations
bool NVSHelper::writeUInt8(const char* key, uint8_t value) {
    if (!namespaceOpen) {
        setError("No namespace open");
        return false;
    }
    return preferences.putUChar(key, value) > 0;
}

bool NVSHelper::writeUInt16(const char* key, uint16_t value) {
    if (!namespaceOpen) {
        setError("No namespace open");
        return false;
    }
    return preferences.putUShort(key, value) > 0;
}

bool NVSHelper::writeUInt32(const char* key, uint32_t value) {
    if (!namespaceOpen) {
        setError("No namespace open");
        return false;
    }
    return preferences.putUInt(key, value) > 0;
}

bool NVSHelper::writeInt8(const char* key, int8_t value) {
    if (!namespaceOpen) {
        setError("No namespace open");
        return false;
    }
    return preferences.putChar(key, value) > 0;
}

bool NVSHelper::writeInt16(const char* key, int16_t value) {
    if (!namespaceOpen) {
        setError("No namespace open");
        return false;
    }
    return preferences.putShort(key, value) > 0;
}

bool NVSHelper::writeInt32(const char* key, int32_t value) {
    if (!namespaceOpen) {
        setError("No namespace open");
        return false;
    }
    return preferences.putInt(key, value) > 0;
}

bool NVSHelper::writeFloat(const char* key, float value) {
    if (!namespaceOpen) {
        setError("No namespace open");
        return false;
    }
    return preferences.putFloat(key, value) > 0;
}

bool NVSHelper::writeDouble(const char* key, double value) {
    if (!namespaceOpen) {
        setError("No namespace open");
        return false;
    }
    return preferences.putDouble(key, value) > 0;
}

bool NVSHelper::writeBool(const char* key, bool value) {
    if (!namespaceOpen) {
        setError("No namespace open");
        return false;
    }
    return preferences.putBool(key, value) > 0;
}

bool NVSHelper::writeString(const char* key, const char* value) {
    if (!namespaceOpen) {
        setError("No namespace open");
        return false;
    }
    return preferences.putString(key, value) > 0;
}

bool NVSHelper::writeString(const char* key, String value) {
    return writeString(key, value.c_str());
}

bool NVSHelper::writeBytes(const char* key, const void* value, size_t len) {
    if (!namespaceOpen) {
        setError("No namespace open");
        return false;
    }
    return preferences.putBytes(key, value, len) > 0;
}

// Read implementations
uint8_t NVSHelper::readUInt8(const char* key, uint8_t defaultValue) {
    if (!namespaceOpen) {
        return defaultValue;
    }
    return preferences.getUChar(key, defaultValue);
}

uint16_t NVSHelper::readUInt16(const char* key, uint16_t defaultValue) {
    if (!namespaceOpen) {
        return defaultValue;
    }
    return preferences.getUShort(key, defaultValue);
}

uint32_t NVSHelper::readUInt32(const char* key, uint32_t defaultValue) {
    if (!namespaceOpen) {
        return defaultValue;
    }
    return preferences.getUInt(key, defaultValue);
}

int8_t NVSHelper::readInt8(const char* key, int8_t defaultValue) {
    if (!namespaceOpen) {
        return defaultValue;
    }
    return preferences.getChar(key, defaultValue);
}

int16_t NVSHelper::readInt16(const char* key, int16_t defaultValue) {
    if (!namespaceOpen) {
        return defaultValue;
    }
    return preferences.getShort(key, defaultValue);
}

int32_t NVSHelper::readInt32(const char* key, int32_t defaultValue) {
    if (!namespaceOpen) {
        return defaultValue;
    }
    return preferences.getInt(key, defaultValue);
}

float NVSHelper::readFloat(const char* key, float defaultValue) {
    if (!namespaceOpen) {
        return defaultValue;
    }
    return preferences.getFloat(key, defaultValue);
}

double NVSHelper::readDouble(const char* key, double defaultValue) {
    if (!namespaceOpen) {
        return defaultValue;
    }
    return preferences.getDouble(key, defaultValue);
}

bool NVSHelper::readBool(const char* key, bool defaultValue) {
    if (!namespaceOpen) {
        return defaultValue;
    }
    return preferences.getBool(key, defaultValue);
}

String NVSHelper::readString(const char* key, const char* defaultValue) {
    if (!namespaceOpen) {
        return String(defaultValue);
    }
    return preferences.getString(key, defaultValue);
}

size_t NVSHelper::readBytes(const char* key, void* buffer, size_t maxLen) {
    if (!namespaceOpen) {
        return 0;
    }
    return preferences.getBytes(key, buffer, maxLen);
}

// Private helper
void NVSHelper::setError(const char* error) {
    strncpy(lastError, error, sizeof(lastError) - 1);
    lastError[sizeof(lastError) - 1] = '\0';
}