#include <vector>
#include <string>
#include "models/source_factory.h" // Ensure SOURCE_SIGENERGY_TCP is included

std::vector<std::pair<std::string, int>> dropdown_entries = {
    {"Sigenergy (Modbus TCP)", SOURCE_SIGENERGY_TCP},
};