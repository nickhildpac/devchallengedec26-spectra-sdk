#pragma once

#include <cstdint>

#include "app_state.hpp"

namespace mindful {

struct BreathCue {
    const char* label = "Ready";
    float scale = 1.0f;
};

BreathCue CueFor(BreathingMode mode, int64_t elapsed_ms);

}  // namespace mindful
