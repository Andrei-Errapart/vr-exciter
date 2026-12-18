// Minimal Arduino stand-in so vr_track.cpp builds on the host (see run.sh).
#pragma once
#include <cmath>
#include <cstdint>

#ifndef PI
#define PI 3.14159265358979f
#endif

inline void noInterrupts() {}
inline void interrupts() {}

template <typename T>
inline T sq(T x) { return x * x; }

template <typename T, typename L, typename H>
inline T constrain(T x, L lo, H hi) { return x < lo ? (T)lo : x > hi ? (T)hi : x; }
