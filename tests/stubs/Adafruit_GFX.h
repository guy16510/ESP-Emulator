#pragma once
#include "Arduino.h"
class GFXcanvas16 {
protected:
    uint16_t* buffer = nullptr;
    bool buffer_owned = false;
public:
    GFXcanvas16(int, int, bool) {}
    ~GFXcanvas16() { if (buffer_owned) free(buffer); }
};
