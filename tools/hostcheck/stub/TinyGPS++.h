#pragma once
#include <Arduino.h>
struct TinyGPSLocation { bool isValid(){return false;} bool isUpdated(){return false;} double lat(){return 0;} double lng(){return 0;} uint32_t age(){return 0;} };
struct TinyGPSDate { bool isValid(){return false;} bool isUpdated(){return false;} uint16_t year(){return 0;} uint8_t month(){return 0;} uint8_t day(){return 0;} uint32_t age(){return 0;} };
struct TinyGPSTime { bool isValid(){return false;} bool isUpdated(){return false;} uint8_t hour(){return 0;} uint8_t minute(){return 0;} uint8_t second(){return 0;} uint32_t age(){return 0;} };
struct TinyGPSInteger { bool isValid(){return false;} bool isUpdated(){return false;} uint32_t value(){return 0;} uint32_t age(){return 0;} };
struct TinyGPSDecimal { bool isValid(){return false;} bool isUpdated(){return false;} int32_t value(){return 0;} uint32_t age(){return 0;} };
struct TinyGPSAltitude { bool isValid(){return false;} bool isUpdated(){return false;} double meters(){return 0;} uint32_t age(){return 0;} };
class TinyGPSPlus {
public:
  TinyGPSLocation location; TinyGPSDate date; TinyGPSTime time;
  TinyGPSInteger satellites; TinyGPSDecimal hdop; TinyGPSAltitude altitude;
  bool encode(char){return false;}
  uint32_t charsProcessed(){return 0;}
  uint32_t sentencesWithFix(){return 0;}
  uint32_t failedChecksum(){return 0;}
};
