#pragma once

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <vector>

#include <opencv2/core.hpp>

namespace mindful {

enum class BreathingMode {
    kGuided = 0,  // inhale 4s, exhale 6s
    kBox = 1,     // 4-4-4-4
    kFree = 2,
};

enum class AppScreen {
    kConsent,
    kReady,
    kStarting,
    kRunning,
    kSummary,
};

struct TracePoint {
    int64_t timestamp_us = 0;
    float value = 0.0f;
};

struct AppState {
    AppScreen screen = AppScreen::kConsent;
    BreathingMode mode = BreathingMode::kGuided;

    std::string status_text = "Waiting for consent";
    std::string validation_text = "Sit facing the camera with your face and chest visible";
    bool validation_ok = false;
    std::string error_text;
    std::string insight_text =
        "Automatic vitals check-ins may appear here. Press I to ask for a wellness insight.";
    bool insight_pending = false;
    int32_t pending_insight_id = 0;
    bool insight_user_reply = false;

    std::optional<float> pulse_bpm;
    std::optional<float> breathing_rate;
    std::optional<double> rmssd;
    std::optional<double> sdnn;
    std::optional<double> mean_nn;
    std::optional<double> baevsky;
    std::string expression_label = "--";
    float expression_confidence = 0.0f;
    bool blinking = false;
    bool talking = false;

    std::deque<TracePoint> breathing_trace;
    std::deque<TracePoint> pulse_trace;

    std::vector<float> pulse_samples;
    std::vector<float> breathing_samples;
    std::optional<double> initial_baevsky;
    std::optional<double> final_baevsky;

    cv::Mat preview_bgr;
    int64_t session_start_ms = 0;
    int64_t session_elapsed_ms = 0;
};

inline const char* ModeName(BreathingMode mode) {
    switch (mode) {
        case BreathingMode::kGuided:
            return "Relaxing Breath 4-6";
        case BreathingMode::kBox:
            return "Box Breathing 4-4-4-4";
        case BreathingMode::kFree:
            return "Free Meditation";
    }
    return "Unknown";
}

}  // namespace mindful
