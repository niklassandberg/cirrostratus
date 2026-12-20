// Voltage range of the segment generator modes (stages/voltage_range.h): the
// pot zones, the bits the gesture stores, and the gain for each kind of
// segment. Output levels: 1.0 is 8 V. (The real segment generator, end to
// end, is tested in stages/test/voltage_range_test.cc.)

#include "stages/voltage_range.h"
#include "stages/test/unit/unit_test.h"

using namespace stages;

namespace {

const float kVolt = 1.0f / 8.0f;

// What a function puts out at full scale, before the voltage range.
float Full(bool bipolar, VoltageRangeKind kind) {
  return bipolar && kind == VOLTAGE_RANGE_KIND_BIPOLAR_5V
      ? 5.0f * kVolt
      : 8.0f * kVolt;
}

// Peak output after choosing `range` on a function.
float Peak(VoltageRange range, VoltageRangeKind kind) {
  const bool bipolar = voltage_range_bipolar(range);
  return Full(bipolar, kind) * VoltageRangeGain(
      true, voltage_range_5v(range), bipolar, kind, false);
}

}  // namespace

UT_TEST(PotZonesFromLeftToRight) {
  UT_ASSERT_EQ(VoltageRangeForPot(0.0f), VOLTAGE_RANGE_UNIPOLAR_8V);
  UT_ASSERT_EQ(VoltageRangeForPot(0.24f), VOLTAGE_RANGE_UNIPOLAR_8V);
  UT_ASSERT_EQ(VoltageRangeForPot(0.26f), VOLTAGE_RANGE_UNIPOLAR_5V);
  UT_ASSERT_EQ(VoltageRangeForPot(0.49f), VOLTAGE_RANGE_UNIPOLAR_5V);
  UT_ASSERT_EQ(VoltageRangeForPot(0.51f), VOLTAGE_RANGE_BIPOLAR_5V);
  UT_ASSERT_EQ(VoltageRangeForPot(0.74f), VOLTAGE_RANGE_BIPOLAR_5V);
  UT_ASSERT_EQ(VoltageRangeForPot(0.76f), VOLTAGE_RANGE_BIPOLAR_8V);
  // The pot never quite reaches 1.0 (65535 / 65536), but be safe anyway.
  UT_ASSERT_EQ(VoltageRangeForPot(65535.0f / 65536.0f),
               VOLTAGE_RANGE_BIPOLAR_8V);
  UT_ASSERT_EQ(VoltageRangeForPot(1.0f), VOLTAGE_RANGE_BIPOLAR_8V);
  UT_ASSERT_EQ(VoltageRangeForPot(-0.01f), VOLTAGE_RANGE_UNIPOLAR_8V);
  return 0;
}

UT_TEST(EveryKindOfSegmentReachesTheChosenVoltage) {
  // LFOs, random, Sync LFO swing +-5 V when bipolar; step, hold, envelopes
  // reach 8 V. Whatever the kind, the chosen range is what comes out.
  VoltageRangeKind kinds[] = {
    VOLTAGE_RANGE_KIND_BIPOLAR_5V, VOLTAGE_RANGE_KIND_8V };
  for (VoltageRangeKind kind : kinds) {
    UT_ASSERT_FLOAT_EQ(Peak(VOLTAGE_RANGE_UNIPOLAR_8V, kind),
                       8.0f * kVolt, 1e-6f);
    UT_ASSERT_FLOAT_EQ(Peak(VOLTAGE_RANGE_UNIPOLAR_5V, kind),
                       5.0f * kVolt, 1e-6f);
    UT_ASSERT_FLOAT_EQ(Peak(VOLTAGE_RANGE_BIPOLAR_5V, kind),
                       5.0f * kVolt, 1e-6f);
    UT_ASSERT_FLOAT_EQ(Peak(VOLTAGE_RANGE_BIPOLAR_8V, kind),
                       8.0f * kVolt, 1e-6f);
  }
  return 0;
}

UT_TEST(NeverChosenKeepsTheTypesOwnRange) {
  // Settings saved before this feature: the range bits are 0.
  bool flags[] = { false, true };
  VoltageRangeKind kinds[] = {
    VOLTAGE_RANGE_KIND_8V, VOLTAGE_RANGE_KIND_BIPOLAR_5V,
    VOLTAGE_RANGE_KIND_FOLLOWS_CV };
  for (bool want_5v : flags)
  for (bool bipolar : flags)
  for (VoltageRangeKind kind : kinds) {
    UT_ASSERT_EQ(VoltageRangeGain(false, want_5v, bipolar, kind, false), 1.0f);
  }
  return 0;
}

UT_TEST(QuantizedPitchIsNeverScaled) {
  // 1 V/oct must stay 1 V/oct: a quantized step at 0-5 V is still 0-8 V.
  bool flags[] = { false, true };
  for (bool want_5v : flags)
  for (bool bipolar : flags) {
    UT_ASSERT_EQ(
        VoltageRangeGain(true, want_5v, bipolar, VOLTAGE_RANGE_KIND_8V, true),
        1.0f);
  }
  return 0;
}

UT_TEST(CvFollowersAreNeverScaled) {
  // Rise and fall slew and the attenuverters pass the CV input through.
  bool flags[] = { false, true };
  for (bool want_5v : flags)
  for (bool bipolar : flags) {
    UT_ASSERT_EQ(VoltageRangeGain(true, want_5v, bipolar,
                                  VOLTAGE_RANGE_KIND_FOLLOWS_CV, false),
                 1.0f);
  }
  return 0;
}

UT_TEST(UnchangedRangesHaveUnityGain) {
  // Choosing the range a function already has changes nothing.
  // LFO 0-8 V, LFO +-5 V, step +-8 V, envelope 0-8 V.
  const VoltageRangeKind lfo = VOLTAGE_RANGE_KIND_BIPOLAR_5V;
  const VoltageRangeKind step = VOLTAGE_RANGE_KIND_8V;
  UT_ASSERT_EQ(VoltageRangeGain(true, false, false, lfo, false), 1.0f);
  UT_ASSERT_EQ(VoltageRangeGain(true, true, true, lfo, false), 1.0f);
  UT_ASSERT_EQ(VoltageRangeGain(true, false, true, step, false), 1.0f);
  UT_ASSERT_EQ(VoltageRangeGain(true, false, false, step, false), 1.0f);
  return 0;
}

UT_TEST(GestureStoresTheZoneAndOnlyAsksToSaveChanges) {
  uint16_t config[6] = { 0, 0, 0, 0, 0, 0x0001 };  // segment 6: a step
  uint8_t chosen = 0;
  uint8_t five = 0;

  // Segment 3, pot in the -5..+5 V zone.
  UT_ASSERT_TRUE(SetVoltageRangeFromPot(0.6f, 2, &config[2], &chosen, &five));
  UT_ASSERT_TRUE(config[2] & kVoltageRangeBipolarBit);
  UT_ASSERT_EQ(chosen, 1 << 2);
  UT_ASSERT_EQ(five, 1 << 2);

  // Still in the same zone: nothing new to save.
  UT_ASSERT_TRUE(!SetVoltageRangeFromPot(0.7f, 2, &config[2], &chosen, &five));

  // Fully left: 0..8 V, unipolar, and the bit stays "chosen".
  UT_ASSERT_TRUE(SetVoltageRangeFromPot(0.0f, 2, &config[2], &chosen, &five));
  UT_ASSERT_TRUE(!(config[2] & kVoltageRangeBipolarBit));
  UT_ASSERT_EQ(chosen, 1 << 2);
  UT_ASSERT_EQ(five, 0);

  // Another segment doesn't touch segment 3, nor the other config bits.
  UT_ASSERT_TRUE(SetVoltageRangeFromPot(0.9f, 5, &config[5], &chosen, &five));
  UT_ASSERT_EQ(config[5], 0x0001 | kVoltageRangeBipolarBit);
  UT_ASSERT_EQ(chosen, (1 << 2) | (1 << 5));
  UT_ASSERT_EQ(five, 0);
  UT_ASSERT_EQ(config[2], 0);

  // Choosing 0..8 V on a never-chosen unipolar segment is a change too: from
  // now on its range is fixed, whatever its type.
  UT_ASSERT_TRUE(SetVoltageRangeFromPot(0.1f, 0, &config[0], &chosen, &five));
  UT_ASSERT_EQ(chosen, (1 << 0) | (1 << 2) | (1 << 5));
  return 0;
}

int main() {
  UT_RUN_TEST(PotZonesFromLeftToRight);
  UT_RUN_TEST(EveryKindOfSegmentReachesTheChosenVoltage);
  UT_RUN_TEST(NeverChosenKeepsTheTypesOwnRange);
  UT_RUN_TEST(QuantizedPitchIsNeverScaled);
  UT_RUN_TEST(CvFollowersAreNeverScaled);
  UT_RUN_TEST(UnchangedRangesHaveUnityGain);
  UT_RUN_TEST(GestureStoresTheZoneAndOnlyAsksToSaveChanges);
  return 0;
}
