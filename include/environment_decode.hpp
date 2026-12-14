#pragma once

#include <stdint.h>

inline bool decodeCabinHumidity(uint8_t raw,float& value){
  value=raw/2.0f;
  return value>=0.0f&&value<=100.0f;
}

inline bool decodeWindshieldTemperature(uint8_t raw,float& value){
  value=raw/8.0f+6.5f;
  return value>=-50.0f&&value<=100.0f;
}
