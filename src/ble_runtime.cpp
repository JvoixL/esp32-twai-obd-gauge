#include "ble_runtime.hpp"

#ifndef GAUGE_HOST_PREVIEW
#include <BLEDevice.h>
#endif

namespace ble_runtime {
namespace {
bool initialized=false;
ScanOwner owner=ScanOwner::kNone;
#ifndef GAUGE_HOST_PREVIEW
portMUX_TYPE owner_mux=portMUX_INITIALIZER_UNLOCKED;
#endif
}

bool begin(){
  if(initialized)return true;
#ifndef GAUGE_HOST_PREVIEW
  BLEDevice::init("OBD Gauge");
#endif
  initialized=true;owner=ScanOwner::kNone;return true;
}

void end(){
  owner=ScanOwner::kNone;
#ifndef GAUGE_HOST_PREVIEW
  if(initialized)BLEDevice::deinit(false);
#endif
  initialized=false;
}

bool ready(){return initialized;}
bool acquireScan(ScanOwner next){
#ifndef GAUGE_HOST_PREVIEW
  portENTER_CRITICAL(&owner_mux);
#endif
  const bool acquired=initialized&&owner==ScanOwner::kNone;
  if(acquired)owner=next;
#ifndef GAUGE_HOST_PREVIEW
  portEXIT_CRITICAL(&owner_mux);
#endif
  return acquired;
}
void releaseScan(ScanOwner current){
#ifndef GAUGE_HOST_PREVIEW
  portENTER_CRITICAL(&owner_mux);
#endif
  if(owner==current)owner=ScanOwner::kNone;
#ifndef GAUGE_HOST_PREVIEW
  portEXIT_CRITICAL(&owner_mux);
#endif
}
ScanOwner scanOwner(){
#ifndef GAUGE_HOST_PREVIEW
  portENTER_CRITICAL(&owner_mux);
#endif
  const ScanOwner result=owner;
#ifndef GAUGE_HOST_PREVIEW
  portEXIT_CRITICAL(&owner_mux);
#endif
  return result;
}

}  // namespace ble_runtime
