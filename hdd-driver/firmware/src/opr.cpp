#include "opr.h"
#include "vr_adc.h"
#include "vr_track.h"

namespace opr {

static constexpr float TWO_PI_F = 6.2831853f;
static constexpr float DEG = 57.29578f;
static constexpr float MIN_RPM = 60;            // the ADC detector is within about 1 % from 45 rpm
static constexpr float HORIZON_US = 100;        // arm when the target is this close: more than
                                                // one control period (50 us) plus its jitter
static constexpr float LATE_US = 5;             // a target this late still fires (at once)
static constexpr float MAX_AHEAD_GAPS = 2.5f;   // predict at most this far past the last pulse
static constexpr float ADC_LATENCY_US = 1.4f;   // TIM1 update to the sample in memory (vr_adc.cpp)
static constexpr uint32_t TIM_PSC = 4;          // TIM4 at 170 MHz / 4 = 42.5 MHz: 23.5 ns steps,
                                                // up to 1.5 ms per one-pulse cycle (16 bit)

// Settings (main loop; the interrupt reads them)
static volatile bool enabled = true;
static volatile float angle_rad = 0;
static volatile uint32_t width_ticks = 0;
static float width_us = 100;
static bool active_high = true;

// Clock tie: the cycle count c_ref at sample time t_ref (1/256 sample), cps cycles per sample.
static volatile uint32_t c_ref = 0, t_ref = 0, cps = 0, cal_epoch = 0;
static volatile bool cal_ok = false;
static uint32_t hclk = 170000000;
static float ticks_per_cycle = 0.25f;
static int32_t horizon_cyc = 0, late_cyc = 0;

// Gate (main loop -> interrupt) and its reason for print()
static volatile bool gate = false;
static const char* why = "starting";

// Interrupt state and statistics
static bool done = false;  // armed (or skipped) on this approach of the target
static volatile uint32_t n_fired = 0, n_late = 0, n_skipped = 0, n_busy = 0;
static volatile uint32_t last_target = 0, rev_cycles = 0;
static volatile int32_t last_rem = 0;

static inline float wrap2pi(float a) {
  a = fmodf(a, TWO_PI_F);
  return a < 0 ? a + TWO_PI_F : a;
}

static uint32_t tim4ClockHz() {
  uint32_t clk = HAL_RCC_GetPCLK1Freq();
  if ((RCC->CFGR & RCC_CFGR_PPRE1) >= RCC_CFGR_PPRE1_2) clk *= 2;
  return clk;
}

static void applyPolarity() {
  if (active_high) TIM4->CCER &= ~TIM_CCER_CC4P;
  else TIM4->CCER |= TIM_CCER_CC4P;
}

void begin() {
  hclk = SystemCoreClock;
  ticks_per_cycle = (float)tim4ClockHz() / ((float)hclk * TIM_PSC);
  horizon_cyc = (int32_t)(HORIZON_US * 1e-6f * hclk);
  late_cyc = (int32_t)(LATE_US * 1e-6f * hclk);
  setWidthUs(width_us);

  // TIM4: one-pulse mode, CH4 in PWM mode 2 (inactive while CNT < CCR4, active from CCR4
  // to ARR). Stopped, CNT = 0 < CCR4: the output sits at the inactive level.
  __HAL_RCC_TIM4_CLK_ENABLE();
  TIM4->CR1 = 0;
  TIM4->PSC = TIM_PSC - 1;
  TIM4->ARR = 0xFFFF;
  TIM4->CCR4 = 0xFFFF;
  TIM4->CCMR2 = (TIM4->CCMR2 & ~(TIM_CCMR2_CC4S | TIM_CCMR2_OC4M | TIM_CCMR2_OC4PE)) |
                TIM_CCMR2_OC4M_0 | TIM_CCMR2_OC4M_1 | TIM_CCMR2_OC4M_2;
  TIM4->EGR = TIM_EGR_UG;  // load the prescaler
  TIM4->SR = 0;
  TIM4->CNT = 0;
  applyPolarity();
  TIM4->CCER |= TIM_CCER_CC4E;

  __HAL_RCC_GPIOB_CLK_ENABLE();
  GPIO_InitTypeDef g = {};
  g.Pin = GPIO_PIN_9;
  g.Mode = GPIO_MODE_AF_PP;
  g.Pull = GPIO_NOPULL;
  g.Speed = GPIO_SPEED_FREQ_MEDIUM;
  g.Alternate = GPIO_AF2_TIM4;
  HAL_GPIO_Init(GPIOB, &g);
}

// Tie the cycle counter to vr_adc's sample times (interrupts off for up to a sample period).
static void calibrate() {
  uint32_t t256, c, e;
  if (!vr_adc::clockMark(&t256, &c, &e)) return;
  const uint32_t n = vr_adc::cyclesPerSample();
  if (!n) return;
  noInterrupts();
  cps = n;
  t_ref = t256;
  // The sample was taken about ADC_LATENCY_US before it landed in memory.
  c_ref = c - (uint32_t)(ADC_LATENCY_US * 1e-6f * hclk);
  cal_epoch = e;
  cal_ok = true;
  interrupts();
}

void poll() {
  if (!cal_ok || vr_adc::epoch() != cal_epoch) {
    cal_ok = false;
    calibrate();
  }
  const char* w = nullptr;
  if (!enabled) w = "disabled";
  else if (!cal_ok) w = "no clock tie (VR detector paused?)";
  else if (vr_track::learning()) w = "learning";
  else if (!vr_track::learned()) w = "not learned (CL)";
  else if (vr_track::indexLabel() < 0) w = "no distinct weak magnet at learning";
  else if (!vr_track::locked()) w = "not locked";
  gate = w == nullptr;
  why = w ? w : vr_track::speedRpm() < MIN_RPM ? "below 60 rpm" : "running";
}

void isrStep() {
  if (!gate || !cal_ok || vr_adc::epoch() != cal_epoch) return;
  const uint32_t c_now = DWT->CYCCNT;
  // Keep the reference within seconds of now (CYCCNT wraps every 25 s), in whole samples.
  const uint32_t dc = c_now - c_ref;
  if (dc > (1u << 30)) {
    const uint32_t n = dc / cps;
    c_ref = c_ref + n * cps;
    t_ref = t_ref + (n << 8);
  }
  int k;
  uint32_t tk;
  float w;
  if (!vr_track::lastPulse(&k, &tk, &w)) return;
  if (w * 60.0f / TWO_PI_F < MIN_RPM) return;
  const int ix = vr_track::indexLabel();
  if (ix < 0) return;
  // How far past the last pulse the target lies, mechanical.
  const float ahead = wrap2pi(vr_track::labelAngle(ix) + angle_rad - vr_track::labelAngle(k));
  if (ahead > PI) {  // the target is far off: the next approach may arm again
    done = false;
    return;
  }
  if (done || ahead > MAX_AHEAD_GAPS * vr_track::gapAngle(k)) return;
  // The target's cycle count: the last pulse's (via the tie) plus ahead / speed.
  const int32_t dt256 = (int32_t)(tk - t_ref);
  const uint32_t c_k = c_ref + (uint32_t)(int32_t)((int64_t)dt256 * (int64_t)cps / 256);
  const uint32_t c_t = c_k + (uint32_t)(ahead / w * (float)hclk);

  noInterrupts();  // no other interrupt between reading the clock and starting TIM4
  const int32_t rem = (int32_t)(c_t - DWT->CYCCNT);
  if (rem > horizon_cyc) {
    interrupts();
    return;
  }
  done = true;
  if (rem < -late_cyc) {
    interrupts();
    n_skipped = n_skipped + 1;
    return;
  }
  if (TIM4->CR1 & TIM_CR1_CEN) {  // the last pulse is still out (width near a revolution)
    interrupts();
    n_busy = n_busy + 1;
    return;
  }
  uint32_t d = rem > 0 ? (uint32_t)(rem * ticks_per_cycle) : 0;
  if (d < 1) d = 1;  // CCR4 >= 1 keeps the output inactive at CNT = 0
  TIM4->CNT = 0;
  TIM4->CCR4 = d;
  TIM4->ARR = d + width_ticks;
  TIM4->CR1 = TIM_CR1_OPM | TIM_CR1_CEN;
  interrupts();
  if (rem < 0) n_late = n_late + 1;
  if (n_fired) rev_cycles = c_t - last_target;
  last_target = c_t;
  last_rem = rem;
  n_fired = n_fired + 1;
}

void setEnabled(bool on) { enabled = on; }
void setAngleDeg(float deg) { angle_rad = wrap2pi(deg / DEG); }
void setWidthUs(float us) {
  width_us = constrain(us, 1.0f, 1000.0f);
  width_ticks = (uint32_t)(width_us * 1e-6f * hclk * ticks_per_cycle);
}
void setActiveHigh(bool high) {
  active_high = high;
  applyPolarity();
}
uint32_t pulses() { return n_fired; }

void print(Print& out) {
  out.print("OPR on PB9 (P1.24): ");
  out.print(why);
  out.print(enabled ? ", enabled" : ", disabled");
  out.print(active_high ? ", active high" : ", active low");
  out.print(", angle "); out.print(angle_rad * DEG, 2);
  out.print(" deg past the index, width "); out.print(width_us, 0);
  out.print(" us; index label "); out.print(vr_track::indexLabel());
  out.print(" (swing "); out.print(vr_track::indexRatio(), 2);
  out.print(" of the median, next weakest "); out.print(vr_track::indexRunnerUp(), 2);
  out.print(" at label "); out.print(vr_track::indexRunnerUpLabel());
  out.print("; checks "); out.print(vr_track::indexChecks());
  out.print(", other weakest "); out.print(vr_track::indexMismatches());
  out.print(", last "); out.print(vr_track::lastWeakLabel());
  out.print("); pulses "); out.print(n_fired);
  out.print(", late "); out.print(n_late);
  out.print(", skipped "); out.print(n_skipped);
  out.print(", busy "); out.print(n_busy);
  out.print("; last armed "); out.print(last_rem * 1e6f / hclk, 1);
  out.print(" us ahead; revolution ");
  const uint32_t rc = rev_cycles;
  out.print(rc * 1e3f / hclk, 3);
  out.print(" ms (");
  out.print(rc ? 60.0f * hclk / rc : 0.0f, 2);
  out.println(" rpm)");
}

}  // namespace opr
