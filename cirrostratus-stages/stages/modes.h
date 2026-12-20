#ifndef STAGES_MULTIMODE_H
#define STAGES_MULTIMODE_H

namespace stages {
enum MultiMode {
  MULTI_MODE_STAGES = 0,
  MULTI_MODE_STAGES_ADVANCED = 5,
  MULTI_MODE_STAGES_SLOW_LFO = 2,
  MULTI_MODE_SIX_IDENTICAL_EGS = 3,
  MULTI_MODE_SIX_INDEPENDENT_EGS = 7,  // qiemem uses 6, which Cirrostratus gave to DOBBEL
  MULTI_MODE_OUROBOROS = 1,
  MULTI_MODE_OUROBOROS_ALTERNATE = 4,
  MULTI_MODE_DOBBEL = 6  // Cirrostratus Stages: every segment its own instrument
};
}

#endif
