#pragma once
#include <Arduino.h>
struct Ent { int x, y, dir; };
struct Ghost { int x, y, dir; uint16_t col; int sc, sr; bool eaten, out; };
