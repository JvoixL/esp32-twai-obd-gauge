#pragma once

#include <Arduino.h>

namespace ble_runtime {

enum class ScanOwner : uint8_t { kNone, kBleElm, kV1 };

bool begin();
void end();
bool ready();
bool acquireScan(ScanOwner owner);
void releaseScan(ScanOwner owner);
ScanOwner scanOwner();

}  // namespace ble_runtime
