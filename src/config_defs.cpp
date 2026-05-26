/**
 * @file config_defs.cpp
 * @brief Static member definitions for config classes
 * 
 * This file contains the actual definitions of static members
 * that are declared in header files. This prevents multiple
 * definition errors when headers are included in multiple .cpp files.
 */

#include "nvs_config.h"
#include "config_manager.h"

// NVSConfig static members
bool NVSConfig::initialized_ = false;

// ConfigManager static members
uint32_t ConfigManager::last_save_ms_ = 0;
bool ConfigManager::nvs_initialized_ = false;
