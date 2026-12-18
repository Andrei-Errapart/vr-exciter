// Host tests for vr_track's pulse handling, with synthetic VR pulses (uniform magnets,
// tracker not learned). Build and run: ./run.sh
#include <cstdio>
#include <cstdlib>
#include <functional>

#include "../src/vr_track.h"

static constexpr float FS = 25000.0f;  // vr_adc's sample rate
static int failures = 0;

static void check(bool ok, const char* what, double got, double want) {
  std::printf("  %s %s: got %.3f, want %.3f\n", ok ? "ok  " : "FAIL", what, got, want);
  if (!ok) failures++;
}

// Feeds pulses at the given times (seconds). The clock runs on across tests, like the
// firmware's (vr_track keeps its labels); each test starts after a 1 s pause, which resets
// the speed history as a standstill does.
static double g_t = 1.0;
struct Disc {
  double& t = g_t;
  Disc() { t += 1.0; }
  void pulse(double at) {
    t = at;
    const uint32_t t256 = (uint32_t)(at * FS * 256.0);
    vr_track::onPulse(t256, 1000 * 16, t256 + 256);
  }
  // n magnets at a fixed speed; skip(i) drops pulse i, extra(i) adds one 0.3 gaps after it.
  void run(double rpm, int n, std::function<bool(int)> drop = nullptr,
           std::function<bool(int)> extra = nullptr) {
    const double gap = 60.0 / rpm / vr_track::MAGNETS;
    for (int i = 0; i < n; i++) {
      const double at = t + gap;
      if (drop && drop(i)) { t = at; continue; }
      pulse(at);
      if (extra && extra(i)) { pulse(at + 0.3 * gap); t = at; }
    }
  }
};

static void testNoisyStart() {
  std::printf("noisy start: 15 pulses at twice the magnet rate, then 5 clean revolutions at 50 rpm\n");
  vr_track::begin(4, FS);
  Disc d;
  const double gap = 60.0 / 50.0 / vr_track::MAGNETS;
  for (int i = 0; i < 15; i++) d.pulse(d.t + 0.5 * gap);  // detector noise near standstill
  d.run(50, 5 * vr_track::MAGNETS);
  const double rpm = vr_track::speedRpm();
  check(std::fabs(rpm - 50) < 2.5, "speed, rpm", rpm, 50);
}

static void testNoisyStartThenRamp() {
  std::printf("noisy start, then a ramp from 50 to 600 rpm at 15 rpm/s\n");
  vr_track::begin(4, FS);
  Disc d;
  const double gap = 60.0 / 50.0 / vr_track::MAGNETS;
  for (int i = 0; i < 15; i++) d.pulse(d.t + 0.5 * gap);
  double rpm = 50, t0 = d.t;
  while (rpm < 600) {
    d.run(rpm, 1);
    rpm = 50 + 15 * (d.t - t0);
  }
  d.run(600, 3 * vr_track::MAGNETS);
  const double got = vr_track::speedRpm();
  check(std::fabs(got - 600) < 30, "speed, rpm", got, 600);
}

static void testMissedPulse() {
  std::printf("one pulse missed at 1800 rpm\n");
  vr_track::begin(4, FS);
  Disc d;
  d.run(1800, 2 * vr_track::MAGNETS);
  const int l0 = vr_track::label();
  const uint32_t m0 = vr_track::missedPulses();
  d.run(1800, vr_track::MAGNETS, [](int i) { return i == 20; });
  check(vr_track::missedPulses() - m0 == 1, "missed pulses", vr_track::missedPulses() - m0, 1);
  // A whole revolution of magnets later the label is back where it was.
  check(vr_track::label() == l0, "label after one revolution", vr_track::label(), l0);
  check(std::fabs(vr_track::speedRpm() - 1800) < 18, "speed, rpm", vr_track::speedRpm(), 1800);
}

static void testExtraPulse() {
  std::printf("one spurious pulse at 1800 rpm\n");
  vr_track::begin(4, FS);
  Disc d;
  d.run(1800, 2 * vr_track::MAGNETS);
  const int l0 = vr_track::label();
  const uint32_t e0 = vr_track::extraPulses();
  d.run(1800, vr_track::MAGNETS, nullptr, [](int i) { return i == 20; });
  check(vr_track::extraPulses() - e0 == 1, "extra pulses", vr_track::extraPulses() - e0, 1);
  check(vr_track::label() == l0, "label after one revolution", vr_track::label(), l0);
}

int main() {
  testNoisyStart();
  testNoisyStartThenRamp();
  testMissedPulse();
  testExtraPulse();
  std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
  return failures ? 1 : 0;
}
