#ifndef UTILS_H
#define UTILS_H

// Normalize grid power to ensure consistent convention
inline float normalizeGridPower(float grid_power) {
    return -grid_power; // Invert to align with global convention
}

// Battery power convention: positive=charging, negative=discharging
inline float normalizeBatteryPower(float battery_power) {
    return battery_power; // Already in correct convention
}

#endif // UTILS_H