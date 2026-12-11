// OPR: one pulse per revolution on PB9 (WeAct P1.24), TIM4_CH4 (AF2), for an external
// device that synchronizes its sensor angles to the disc.
//
// The pulse marks a fixed mechanical angle: OA degrees past the index, the weak magnet
// that vr_track finds while learning (CL). It is a physical position, so the pulse is
// at the same place on the disc after a relearn.
//
// Timing: the control interrupt (20 kHz) predicts when the angle passes, from the last
// magnet's pulse time, its learned angle and the speed (vr_track). Once that is less
// than HORIZON_US away, TIM4 is started in one-pulse mode with the remaining delay, so
// the edge does not fall on the 50 us grid of the interrupt. The CPU cycle counter is
// the common clock: vr_adc's sample times are tied to it once (clockMark), and since
// TIM1 (the sample clock) and the CPU run from the same clock the tie does not drift.
//
// No pulse while the tracker is not learned and locked, below MIN_RPM, or when the
// prediction is late by more than LATE_US: a missing pulse rather than a wrong one.
// The output idles at the inactive level.
#pragma once
#include <Arduino.h>

namespace opr {

void begin();    // after vr_adc::begin() and DWT->CYCCNT is running
void isrStep();  // control interrupt, right after vr_adc::isrPoll()
void poll();     // main loop: clock tie, gate

void setEnabled(bool on);
void setAngleDeg(float deg);   // past the index, mechanical, 0..360
void setWidthUs(float us);     // 1..1000
void setActiveHigh(bool high);
void print(Print& out);

uint32_t pulses();  // pulses sent since boot

}  // namespace opr
