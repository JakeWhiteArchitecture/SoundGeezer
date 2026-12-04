// A tiny stand-in for the Arduino library, just enough to compile the
// Adafruit GFX drawing code on a normal computer for the screen previews.
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define PROGMEM
#define pgm_read_byte(addr) (*(const unsigned char*)(addr))
#define pgm_read_word(addr) (*(const unsigned short*)(addr))
#define pgm_read_dword(addr) (*(const unsigned long*)(addr))
#define pgm_read_pointer(addr) ((void*)pgm_read_dword(addr))
#define ARDUINO 10800

typedef bool boolean;
class __FlashStringHelper;
#define F(text) (text)

class String {
   public:
    String(const char* text = "") : text_(text) {}
    const char* c_str() const { return text_; }
    unsigned int length() const { return strlen(text_); }
    char operator[](unsigned int i) const { return text_[i]; }

   private:
    const char* text_;
};

#ifndef min
#define min(a, b) ((a) < (b) ? (a) : (b))
#endif
#ifndef max
#define max(a, b) ((a) > (b) ? (a) : (b))
#endif
#ifndef abs
#define abs(x) ((x) > 0 ? (x) : -(x))
#endif

#define radians(deg) ((deg) * 0.017453292519943295)

#include "Print.h"
