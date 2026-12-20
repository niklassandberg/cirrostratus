// Functional test for the voltage range (hold button + pot) in the segment
// generator modes, end to end on the computer:
//
//   pot position -> SetVoltageRangeFromPot (the gesture, as ui.cc does it)
//   -> the segment's configuration word -> the real SegmentGenerator,
//      configured as chain_state.cc does it, 8-sample blocks as stages.cc
//   -> VoltageRangeGainForSegment (the gain, as stages.cc does it)
//   -> the DAC code, as Settings::dac_code with the default calibration
//   -> volts at the output jack.
//
// Run with: make -f stages/test/voltage_range.mk test

#include <cmath>
#include <cstdio>
#include <cstring>

#include "stages/io_buffer.h"
#include "stages/segment_generator.h"
#include "stages/voltage_range.h"
#include "stmlib/utils/gate_flags.h"
#include "stmlib/utils/random.h"

using namespace stages;
using namespace stmlib;

namespace {

int failures = 0;

void Check(bool ok, const char* what) {
  printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) ++failures;
}

// Pot positions in the middle of each zone, fully left to fully right.
const float kPot[4] = { 0.1f, 0.4f, 0.6f, 0.9f };
const char* kZoneName[4] = { "0..+8 V", "0..+5 V", "-5..+5 V", "-8..+8 V" };
const float kLow[4] = { 0.0f, 0.0f, -5.0f, -8.0f };
const float kHigh[4] = { 8.0f, 5.0f, 5.0f, 8.0f };

// Settings::dac_code with the default calibration, and back to volts.
float JackVolts(float level) {
  int32_t code = static_cast<int32_t>(level * -32263.0f + 32768.0f);
  if (code < 0) code = 0;
  if (code > 65531) code = 65531;
  return (static_cast<float>(code) - 32768.0f) / -32263.0f * 8.0f;
}

enum Kind { NORMAL, FOLLOWER, SYNC_LFO };

// One segment of the module, alone, in a segment generator mode.
class Segment {
 public:
  Segment(MultiMode mode, uint16_t config, Kind kind, bool patched)
      : mode_(mode), config_(config), kind_(kind), patched_(patched) {
    chosen_ = five_ = 0;
    primary_ = secondary_ = cv_ = slider_ = follow_in_ = 0.0f;
    gate_period_ = 0;
  }

  // Hold the button, turn the pot, release.
  void TurnPot(float pot) {
    SetVoltageRangeFromPot(pot, 0, &config_, &chosen_, &five_);
  }

  void set_parameters(float primary, float secondary) {
    primary_ = primary;
    secondary_ = secondary;
  }
  void set_cv_and_slider(float cv, float slider) { cv_ = cv; slider_ = slider; }
  void set_follow_input(float level) { follow_in_ = level; }
  void set_gate_period(size_t samples) { gate_period_ = samples; }  // 0: none
  void set_square_follow_input(float level) { follow_square_ = level; }

  // Configures a fresh generator from the configuration word (as
  // chain_state.cc does when it changes), runs it, and returns the lowest
  // and highest voltage at the jack over the last `seconds`.
  void Measure(float settle, float seconds, float* low, float* high) {
    SegmentGenerator g;
    memset(static_cast<void*>(&g), 0, sizeof(g));  // a global on the module
    HysteresisQuantizer2 q;
    q.Init(13, 0.03f, false);
    g.Init(mode_, &q);
    g.SetMode(mode_);
    segment::Configuration c;
    c.type = segment::Type(config_ & 0x03);
    c.loop = config_ & 0x04;
    c.bipolar = config_ & 0x08;
    c.range = segment::FreqRange((config_ >> 8) & 0x03);
    c.quant_scale = (config_ >> 12) & 0x03;
    c.reset_on_gate = config_ & 0x80;
    if (kind_ == SYNC_LFO) {
      g.ConfigureSyncLFO(&g, c.bipolar, (config_ >> 8) & 0x03);
    } else if (kind_ == FOLLOWER) {
      g.ConfigureFollower(c);
    } else if (patched_) {
      g.Configure(true, &c, 1);
    } else {
      g.ConfigureSingleSegment(false, c);
    }

    *low = 1e9f;
    *high = -1e9f;
    const size_t settle_samples = static_cast<size_t>(settle * kSampleRate);
    const size_t total = settle_samples +
        static_cast<size_t>(seconds * kSampleRate);
    GateFlags previous = GATE_FLAG_LOW;
    for (size_t t = 0; t < total; t += kBlockSize) {
      g.set_segment_parameters(0, primary_, secondary_, cv_, slider_);
      if (kind_ == FOLLOWER) {
        // A square wave at about 100 Hz, read once per block like cv_raw.
        const bool up = (t / 160) & 1;
        g.set_follow_input(follow_square_ != 0.0f
            ? (up ? follow_square_ : -follow_square_)
            : follow_in_);
      }
      GateFlags flags[kBlockSize];
      for (size_t i = 0; i < kBlockSize; ++i) {
        const bool high = gate_period_ &&
            ((t + i) % gate_period_) < gate_period_ / 2;
        flags[i] = patched_ ? ExtractGateFlags(previous, high) : GATE_FLAG_LOW;
        previous = flags[i];
      }
      SegmentGenerator::Output out[kBlockSize];
      memset(static_cast<void*>(out), 0, sizeof(out));
      g.Process(flags, out, kBlockSize);
      const float gain = VoltageRangeGainForSegment(
          config_, chosen_, five_, 0, g.voltage_range_kind());
      if (t < settle_samples) continue;
      for (size_t i = 0; i < kBlockSize; ++i) {
        const float v = JackVolts(out[i].value * gain);
        if (v < *low) *low = v;
        if (v > *high) *high = v;
      }
    }
  }

 private:
  MultiMode mode_;
  uint16_t config_;
  Kind kind_;
  bool patched_;
  uint8_t chosen_;
  uint8_t five_;
  float primary_, secondary_, cv_, slider_, follow_in_;
  float follow_square_ = 0.0f;
  size_t gate_period_;
};

bool Near(float a, float b, float tolerance) {
  return fabsf(a - b) <= tolerance;
}

// Turns the pot through the four zones on a fresh copy of `s` and checks that
// the output spans the zone's range (within `tolerance` volts).
void CheckAllZones(const char* name, Segment s, float tolerance,
                   float settle = 0.5f, float seconds = 2.0f) {
  printf("%s\n", name);
  for (int z = 0; z < 4; ++z) {
    Segment t = s;
    t.TurnPot(kPot[z]);
    float low, high;
    t.Measure(settle, seconds, &low, &high);
    char what[160];
    snprintf(what, sizeof(what), "%-9s -> %+.2f .. %+.2f V",
             kZoneName[z], low, high);
    Check(Near(low, kLow[z], tolerance) && Near(high, kHigh[z], tolerance),
          what);
  }
}

}  // namespace

int main() {
  // Pipeline sanity: the DAC really reaches +-8 V.
  printf("DAC\n");
  Check(JackVolts(1.0f) >= 8.0f && JackVolts(-1.0f) <= -8.0f,
        "+-1.0 reaches +-8 V at the jack");

  {
    // Green looping, nothing patched: the free-running LFO (triangle).
    Segment lfo(MULTI_MODE_STAGES, 0x0004, NORMAL, false);
    lfo.set_parameters(0.5f, 0.5f);
    CheckAllZones("LFO (green, looping)", lfo, 0.05f);
  }
  {
    // Green looping in the advanced mode with a square shape: the clocked
    // LFO would need a clock, the free one is enough here.
    Segment square(MULTI_MODE_STAGES_ADVANCED, 0x0004, NORMAL, false);
    square.set_parameters(0.5f, 1.0f);
    CheckAllZones("LFO, square (advanced)", square, 0.05f);
  }
  {
    // Yellow looping, nothing patched: a slewed level. Its slider is the
    // level; ChainState maps it to 0..1 unipolar, -1..+1 bipolar. Two runs:
    // slider at the top, then at the bottom.
    printf("Step (yellow, looping): slider at the top and at the bottom\n");
    for (int z = 0; z < 4; ++z) {
      float top_low, top_high, bottom_low, bottom_high;
      Segment top(MULTI_MODE_STAGES, 0x0005, NORMAL, false);
      top.TurnPot(kPot[z]);
      const bool bipolar = z >= 2;
      top.set_parameters(1.0f, 0.0f);
      top.Measure(0.5f, 0.2f, &top_low, &top_high);
      Segment bottom(MULTI_MODE_STAGES, 0x0005, NORMAL, false);
      bottom.TurnPot(kPot[z]);
      bottom.set_parameters(bipolar ? -1.0f : 0.0f, 0.0f);
      bottom.Measure(0.5f, 0.2f, &bottom_low, &bottom_high);
      char what[160];
      snprintf(what, sizeof(what), "%-9s -> bottom %+.2f, top %+.2f V",
               kZoneName[z], bottom_low, top_high);
      Check(Near(bottom_low, kLow[z], 0.02f) && Near(top_high, kHigh[z], 0.02f),
            what);
    }
  }
  {
    // Random type, looping, nothing patched (advanced): the random LFO.
    // Random levels: check it stays inside the zone and uses most of it.
    printf("Random LFO (advanced)\n");
    for (int z = 0; z < 4; ++z) {
      Random::Seed(5);
      Segment rnd(MULTI_MODE_STAGES_ADVANCED, 0x0007, NORMAL, false);
      rnd.set_parameters(0.8f, 0.0f);
      rnd.TurnPot(kPot[z]);
      float low, high;
      rnd.Measure(0.2f, 20.0f, &low, &high);
      const float span = kHigh[z] - kLow[z];
      char what[160];
      snprintf(what, sizeof(what), "%-9s -> %+.2f .. %+.2f V",
               kZoneName[z], low, high);
      Check(low >= kLow[z] - 0.02f && high <= kHigh[z] + 0.02f &&
            high - low > 0.8f * span, what);
    }
  }
  {
    // Green, patched, not looping: the decay envelope. The bipolar zones mean
    // "no re-trigger" for it: still 0 V upwards, just 5 or 8 V at the top.
    printf("Decay envelope (green, gated)\n");
    const float top[4] = { 8.0f, 5.0f, 5.0f, 8.0f };
    for (int z = 0; z < 4; ++z) {
      Segment env(MULTI_MODE_STAGES, 0x0000, NORMAL, true);
      env.set_parameters(0.5f, 0.5f);
      env.set_gate_period(static_cast<size_t>(kSampleRate));
      env.TurnPot(kPot[z]);
      float low, high;
      env.Measure(0.1f, 3.0f, &low, &high);
      char what[160];
      snprintf(what, sizeof(what), "%-9s -> %+.2f .. %+.2f V",
               kZoneName[z], low, high);
      Check(Near(low, 0.0f, 0.02f) && Near(high, top[z], 0.05f), what);
    }
  }
  {
    // Follow: a loud square into the CV jack, gain x2. The bipolar zones mean
    // "inverted": 0 V down to -5 or -8 V.
    printf("Follow (envelope follower)\n");
    // Peak level: 8 or 5 V, upwards or (inverted) downwards.
    const float peak[4] = { 8.0f, 5.0f, -5.0f, -8.0f };
    for (int z = 0; z < 4; ++z) {
      Segment follow(MULTI_MODE_STAGES, 0x4000 | 0x0100, FOLLOWER, false);
      follow.set_square_follow_input(0.625f);
      follow.set_cv_and_slider(0.0f, 0.5f);
      follow.TurnPot(kPot[z]);
      float l, h;
      follow.Measure(1.0f, 1.0f, &l, &h);
      char what[160];
      snprintf(what, sizeof(what), "%-9s -> %+.2f .. %+.2f V",
               kZoneName[z], l, h);
      const bool inverted = z >= 2;
      Check(inverted
                ? Near(l, peak[z], 0.05f) && h <= 0.02f
                : Near(h, peak[z], 0.05f) && l >= -0.02f,
            what);
    }
  }
  {
    // Sync LFO with no clock: it runs at 120 BPM by itself (triangle).
    Segment sync(MULTI_MODE_STAGES, 0x4000 | 0x0001, SYNC_LFO, false);
    sync.set_parameters(0.5f, 0.3f);
    CheckAllZones("Sync LFO", sync, 0.05f);
  }
  {
    // Point 6: the CV followers are never scaled. Rise and fall slew and the
    // attenuverter (advanced) pass a +3.2 V input through in every zone
    // (the bipolar zones only change rectification).
    printf("CV followers stay unscaled\n");
    struct { const char* name; uint16_t config; } followers[] = {
      { "rise and fall slew", 0x0000 },
      { "attenuverter", 0x0005 },
    };
    for (const auto& f : followers) {
      for (int z = 0; z < 4; ++z) {
        Segment s(MULTI_MODE_STAGES_ADVANCED, f.config, NORMAL, false);
        s.set_parameters(0.4f, 0.0f);
        s.set_cv_and_slider(0.4f, 0.0f);
        s.TurnPot(kPot[z]);
        float low, high;
        s.Measure(1.0f, 0.2f, &low, &high);
        char what[160];
        snprintf(what, sizeof(what), "%s, %-9s -> %+.2f V",
                 f.name, kZoneName[z], high);
        Check(Near(high, 3.2f, 0.02f), what);
      }
    }
  }
  {
    // A quantized step (scale 1: semitones) is never scaled: 1 V/oct.
    printf("Quantized step stays unscaled\n");
    for (int z = 0; z < 4; ++z) {
      Segment s(MULTI_MODE_STAGES, 0x1000 | 0x0005, NORMAL, false);
      s.set_parameters(0.5f, 0.0f);
      s.TurnPot(kPot[z]);
      float low, high;
      s.Measure(0.5f, 0.2f, &low, &high);
      char what[160];
      snprintf(what, sizeof(what), "%-9s -> %+.2f V", kZoneName[z], high);
      Check(Near(high, 4.0f, 0.02f), what);
    }
  }
  {
    // Settings from before the feature (never chosen) keep the type's range.
    printf("Never chosen: the type's own range\n");
    float low, high;
    Segment lfo(MULTI_MODE_STAGES, 0x0004 | 0x0008, NORMAL, false);
    lfo.set_parameters(0.5f, 0.5f);
    lfo.Measure(0.5f, 2.0f, &low, &high);
    Check(Near(low, -5.0f, 0.05f) && Near(high, 5.0f, 0.05f),
          "bipolar LFO: -5..+5 V");
    Segment step(MULTI_MODE_STAGES, 0x0005 | 0x0008, NORMAL, false);
    step.set_parameters(-1.0f, 0.0f);
    step.Measure(0.5f, 0.2f, &low, &high);
    Check(Near(low, -8.0f, 0.02f), "bipolar step, slider down: -8 V");
  }
  {
    // Known limit: the bipolar double scroll is off-centre (-4..+6 V); at
    // -8..+8 V its top is cut at the DAC's ceiling.
    printf("Double scroll (known limit)\n");
    Random::Seed(3);
    Segment ds(MULTI_MODE_STAGES_ADVANCED, 0x0003, NORMAL, false);
    ds.set_parameters(0.7f, 0.5f);
    ds.TurnPot(kPot[3]);
    float low, high;
    ds.Measure(0.2f, 30.0f, &low, &high);
    char what[160];
    snprintf(what, sizeof(what),
             "-8..+8 V -> %+.2f .. %+.2f V (top clipped near +8.1 V)",
             low, high);
    Check(low > -8.0f && high > 8.0f && high < 8.2f, what);
  }

  printf("\n%s: %d failure%s\n", failures ? "FAILED" : "PASSED", failures,
         failures == 1 ? "" : "s");
  return failures ? 1 : 0;
}
