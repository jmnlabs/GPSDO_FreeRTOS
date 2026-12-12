#pragma once
#include "Arduino.h"
class TwoWire { public: void begin(){} void beginTransmission(int){} int endTransmission(){return 0;} size_t write(uint8_t){return 1;} int requestFrom(int,int){return 0;} int available(){return 0;} int read(){return 0;} void setClock(uint32_t){} };
static TwoWire Wire;
