// Voltage range of a segment in the segment generator modes (1 to 3).
//
// Hold the segment's button and turn its pot. The pot position picks one of
// four ranges, from fully left to fully right:
//
//   | 0 to 8 V | 0 to 5 V | -5 to +5 V | -8 to +8 V |
//
// Bipolar sets the segment's bipolar bit, as qiemem's hold + pot toggle did
// (for a ramp envelope that bit means "no re-trigger", for Follow "inverted").
// 5 V / 8 V is stored in Cirrostratus' own settings, with a second bit that
// says the range was chosen: a segment whose range was never chosen keeps its
// type's own range (0 to 8 V; -5 to +5 V for LFOs and random; -8 to +8 V for
// step and hold), so settings saved by older firmware sound the same.
//
// The gesture (ui.cc) and the output gain (stages.cc) both go through the
// functions at the bottom, so the tests run the same code as the module.

#ifndef STAGES_VOLTAGE_RANGE_H_
#define STAGES_VOLTAGE_RANGE_H_

#include <stdint.h>

namespace stages {

enum VoltageRange {
  VOLTAGE_RANGE_UNIPOLAR_8V,
  VOLTAGE_RANGE_UNIPOLAR_5V,
  VOLTAGE_RANGE_BIPOLAR_5V,
  VOLTAGE_RANGE_BIPOLAR_8V,
};

// What a segment generator function puts out at full scale.
enum VoltageRangeKind {
  VOLTAGE_RANGE_KIND_8V,            // 0 to 8 V, or -8 to +8 V (step, hold...)
  VOLTAGE_RANGE_KIND_BIPOLAR_5V,    // -5 to +5 V when bipolar (LFOs, random)
  VOLTAGE_RANGE_KIND_FOLLOWS_CV,    // passes the CV input through: unscaled
};

// The segment configuration bits used here (see settings.h).
const uint16_t kVoltageRangeBipolarBit = 0x0008;
const uint16_t kVoltageRangeFollowBit = 0x4000;  // kFollowBit: Follow, Sync LFO

inline VoltageRange VoltageRangeForPot(float pot) {
  int zone = static_cast<int>(pot * 4.0f);
  if (zone < 0) zone = 0;
  if (zone > 3) zone = 3;
  return static_cast<VoltageRange>(zone);
}

inline bool voltage_range_bipolar(VoltageRange r) {
  return r == VOLTAGE_RANGE_BIPOLAR_5V || r == VOLTAGE_RANGE_BIPOLAR_8V;
}

inline bool voltage_range_5v(VoltageRange r) {
  return r == VOLTAGE_RANGE_UNIPOLAR_5V || r == VOLTAGE_RANGE_BIPOLAR_5V;
}

// Gain for a segment generator's output.
//  chosen: the range was set with hold + pot (otherwise: the type's own range).
//  want_5v: 5 V rather than 8 V.
//  bipolar: the segment's bipolar bit.
//  kind: what the function puts out at full scale.
//  quantized: a quantized pitch is never scaled, or 1 V/oct would break.
inline float VoltageRangeGain(
    bool chosen,
    bool want_5v,
    bool bipolar,
    VoltageRangeKind kind,
    bool quantized) {
  if (!chosen || quantized || kind == VOLTAGE_RANGE_KIND_FOLLOWS_CV) {
    return 1.0f;
  }
  const bool full_scale_5v = bipolar && kind == VOLTAGE_RANGE_KIND_BIPOLAR_5V;
  if (want_5v) {
    return full_scale_5v ? 1.0f : 5.0f / 8.0f;
  }
  return full_scale_5v ? 8.0f / 5.0f : 1.0f;
}

// The gesture: the button of `segment` is held and its pot is at `pot`. Sets
// the segment's bipolar bit in `config` and its bits in `chosen` and `five`.
// Returns true when the voltage range bits changed (they need saving).
inline bool SetVoltageRangeFromPot(
    float pot,
    int segment,
    uint16_t* config,
    uint8_t* chosen,
    uint8_t* five) {
  const VoltageRange range = VoltageRangeForPot(pot);
  if (voltage_range_bipolar(range)) {
    *config |= kVoltageRangeBipolarBit;
  } else {
    *config &= ~kVoltageRangeBipolarBit;
  }
  const uint8_t bit = 1 << segment;
  const uint8_t five_bit = voltage_range_5v(range) ? bit : 0;
  if ((*chosen & bit) && (*five & bit) == five_bit) {
    return false;
  }
  *chosen |= bit;
  *five = (*five & ~bit) | five_bit;
  return true;
}

// The gain for `segment`'s output, from its configuration and its voltage
// range bits. Quantized: step, hold or random with a scale (bits 12-13).
inline float VoltageRangeGainForSegment(
    uint16_t config,
    uint8_t chosen,
    uint8_t five,
    int segment,
    VoltageRangeKind kind) {
  const bool special = config & kVoltageRangeFollowBit;
  const bool quantized = !special && (config & 0x03) != 0 &&
      ((config >> 12) & 0x03) != 0;
  return VoltageRangeGain(
      (chosen >> segment) & 1,
      (five >> segment) & 1,
      config & kVoltageRangeBipolarBit,
      kind,
      quantized);
}

}  // namespace stages

#endif  // STAGES_VOLTAGE_RANGE_H_
