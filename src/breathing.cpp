#include "breathing.hpp"

namespace mindful {

BreathCue CueFor(BreathingMode mode, int64_t elapsed_ms) {
    if (mode == BreathingMode::kFree) {
        return {"Follow your breath", 1.0f};
    }

    struct Phase {
        const char* label;
        int duration_ms;
        float from;
        float to;
    };

    const Phase guided[] = {{"Inhale", 4000, 1.0f, 1.28f}, {"Exhale", 6000, 1.28f, 1.0f}};
    const Phase box[] = {{"Inhale", 4000, 1.0f, 1.28f},
                         {"Hold", 4000, 1.28f, 1.28f},
                         {"Exhale", 4000, 1.28f, 1.0f},
                         {"Hold", 4000, 1.0f, 1.0f}};

    const Phase* phases = mode == BreathingMode::kBox ? box : guided;
    const int count = mode == BreathingMode::kBox ? 4 : 2;
    int cycle_ms = 0;
    for (int i = 0; i < count; ++i) {
        cycle_ms += phases[i].duration_ms;
    }
    if (cycle_ms <= 0) {
        return {"Breathe", 1.0f};
    }

    int t = static_cast<int>(elapsed_ms % cycle_ms);
    if (t < 0) {
        t += cycle_ms;
    }
    for (int i = 0; i < count; ++i) {
        if (t < phases[i].duration_ms) {
            const float u = static_cast<float>(t) / static_cast<float>(phases[i].duration_ms);
            return {phases[i].label, phases[i].from + (phases[i].to - phases[i].from) * u};
        }
        t -= phases[i].duration_ms;
    }
    return {"Breathe", 1.0f};
}

}  // namespace mindful
