// Copyright 2017 Emilie Gillet.
//
// Author: Emilie Gillet (emilie.o.gillet@gmail.com)
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
//
// See http://creativecommons.org/licenses/MIT/ for more information.
//
// -----------------------------------------------------------------------------
//
// User interface.

#ifndef STAGES_UI_H_
#define STAGES_UI_H_

#include "stages/cv_reader.h"
#include "stmlib/stmlib.h"

#include "stmlib/ui/event_queue.h"

#include "stages/drivers/leds.h"
#include "stages/drivers/switches.h"

#include "stages/settings.h"

const int32_t kLongPressDurationForMultiModeToggle = 5000;
const int32_t kDiscreteStateBrightDur = 4000;
const int32_t kDiscreteStateBlinkDur = 120;
const uint32_t kDiscreteStatePreBlinkDur = 30;
const int32_t kSaveBlinkMs = 120;

namespace stages {

enum UiMode {
  UI_MODE_NORMAL,
  UI_MODE_FACTORY_TEST
};

class ChainState;
class EnvelopeMode;

class Ui {
 public:
  Ui() { }
  ~Ui() { }

  void Init(Settings* settings, ChainState* chain_state, CvReader* cv_reader, EnvelopeMode* eg_mode);
  void Poll();
  void DoEvents();

  void set_led(int i, LedColor color) {
    led_color_[i] = color;
  }

  void set_slider_led(int i, bool value, int duration) {
    if (value) {
      slider_led_counter_[i] = duration;
    }
  }

  // Envelope follower level (0 to 1) and output (-1 to 1), for the LEDs.
  void set_sync_lfo(int i, float level, bool new_cycle, int ratio_class) {
    sync_level_[i] = static_cast<uint8_t>(level * 15.0f + 0.5f);
    sync_class_[i] = static_cast<int8_t>(ratio_class);
    if (new_cycle) {
      sync_flash_[i] = kSyncFlashDuration;
    }
  }

  void set_follow_level(int i, float level, float output) {
    follow_level_[i] = static_cast<uint8_t>(level * 15.0f + 0.5f);
    follow_output_[i] = static_cast<uint8_t>(fabsf(output) * 15.0f + 0.5f);
  }

  // Cirrostratus Stages: output level (0-1) and a tick / hit, for the LEDs.
  void set_dobbel(int i, float level, bool event) {
    const float l = level < 0.0f ? 0.0f : (level > 1.0f ? 1.0f : level);
    dobbel_level_[i] = static_cast<uint8_t>(l * 15.0f + 0.5f);
    if (event) dobbel_flash_[i] = kDobbelFlashDuration;
  }

  // The share of the chip's time the engine used, 96 = all of it.
  void set_dobbel_load(uint8_t load) { dobbel_load_ = load; }

  void set_discrete_change(int segment) {
    discrete_change_time_[segment] = stmlib::system_clock.milliseconds();
  }

  inline void set_factory_test(bool factory_test) {
    mode_ = factory_test ? UI_MODE_FACTORY_TEST : UI_MODE_NORMAL;
  }

  inline const Switches& switches() const { return switches_; }

 private:
  void OnSwitchPressed(const stmlib::Event& e);
  void OnSwitchReleased(const stmlib::Event& e);

  void MultiModeToggle(const uint8_t i);
  bool PollDobbel(uint8_t pressed);
  void UpdateDobbelLEDs(uint32_t ms);

  void UpdateLEDs();
  uint8_t FadePattern(uint8_t shift, uint8_t phase) const;
  uint8_t RampPattern(uint8_t shift, uint8_t phase) const;

  void show_mode() {
    for (size_t i = 0; i < kNumChannels; ++i) {
      const uint8_t m = settings_->state().multimode == MULTI_MODE_OUROBOROS_ALTERNATE
          ? (uint8_t) MULTI_MODE_OUROBOROS : settings_->state().multimode;
      if (multimodes_[i] == m) {
        leds_.set(i, LED_COLOR_RED);
      }
    }
  }

  Leds leds_;
  Switches switches_;
  float lp_slider_[kNumChannels];
  uint8_t changing_slider_prop_;
  uint8_t changing_pot_prop_;
  uint8_t changing_gate_prop_;
  uint8_t not_patched_when_pressed_;

  LedColor led_color_[kNumLEDs];
  int slider_led_counter_[kNumLEDs];
  int press_time_[kNumSwitches];
  int press_time_multimode_toggle_[kNumSwitches];
  uint8_t tracking_multimode_;

  uint32_t discrete_change_time_[kNumChannels];
  uint8_t follow_level_[kNumChannels];
  uint8_t follow_output_[kNumChannels];
  static const uint8_t kSyncFlashDuration = 40;  // ms
  uint8_t sync_level_[kNumChannels];
  int8_t sync_class_[kNumChannels];
  volatile uint8_t sync_flash_[kNumChannels];

  static const uint8_t kDobbelFlashDuration = 30;  // ms
  uint8_t dobbel_level_[kNumChannels];
  volatile uint8_t dobbel_flash_[kNumChannels];
  uint8_t dobbel_changed_;   // bit per segment: hold + slider/pot used
  bool dobbel_dirty_;
  int32_t drift_hold_;       // buttons 1 and 2 held together, ms
  int32_t drift_flash_;      // ms left of the dream-drift on/off flash
  bool drift_flash_on_;
  volatile uint8_t dobbel_load_;    // 96 = all of the chip's time
  int32_t load_hold_;               // buttons 5 and 6 held together, ms

  int32_t save_blink_counter_ = 0;

  Settings* settings_;
  ChainState* chain_state_;
  CvReader* cv_reader_;
  EnvelopeMode* eg_mode_;

  bool dirty_;
  bool voltage_range_dirty_;  // voltage range chosen: save on release

  uint8_t last_link_flash_id_;
  uint32_t link_flash_start_;
  bool link_flashing_;

  UiMode mode_;

  static const MultiMode multimodes_[6];
  static const LedColor palette_[4];

  DISALLOW_COPY_AND_ASSIGN(Ui);
};

}  // namespace stages

#endif  // STAGES_UI_H_
