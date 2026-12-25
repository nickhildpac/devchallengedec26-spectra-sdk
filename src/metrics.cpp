#include "metrics.hpp"

namespace mindful {
namespace spectra = presage::smartspectra;

namespace {

constexpr size_t kMaxTracePoints = 360;

void PushTrace(std::deque<TracePoint>& dest, int64_t ts, float value) {
    dest.push_back(TracePoint{ts, value});
    while (dest.size() > kMaxTracePoints) {
        dest.pop_front();
    }
}

const char* ExpressionName(spectra::ExpressionType type) {
    switch (type) {
        case spectra::ExpressionType::ANGRY:
            return "Tense";
        case spectra::ExpressionType::CONTEMPT:
            return "Skeptical";
        case spectra::ExpressionType::DISGUST:
            return "Uncomfortable";
        case spectra::ExpressionType::FEAR:
            return "Anxious";
        case spectra::ExpressionType::HAPPY:
            return "Calm / Happy";
        case spectra::ExpressionType::SAD:
            return "Low";
        case spectra::ExpressionType::SURPRISE:
            return "Surprised";
        case spectra::ExpressionType::NEUTRAL:
        case spectra::ExpressionType::UNSPECIFIED:
        default:
            return "Neutral";
    }
}

}  // namespace

void ResetSessionState(AppState& state) {
    const BreathingMode mode = state.mode;
    state.screen = AppScreen::kStarting;
    state.status_text = "Starting SmartSpectra";
    state.validation_text = "Sit facing the camera with your face and chest visible";
    state.validation_ok = false;
    state.error_text.clear();
    state.insight_text =
        "Automatic vitals check-ins may appear here. Press I to ask for a wellness insight.";
    state.insight_pending = false;
    state.pending_insight_id = 0;
    state.insight_user_reply = false;
    state.pulse_bpm.reset();
    state.breathing_rate.reset();
    state.rmssd.reset();
    state.sdnn.reset();
    state.mean_nn.reset();
    state.baevsky.reset();
    state.expression_label = "--";
    state.expression_confidence = 0.0f;
    state.blinking = false;
    state.talking = false;
    state.breathing_trace.clear();
    state.pulse_trace.clear();
    state.pulse_samples.clear();
    state.breathing_samples.clear();
    state.initial_baevsky.reset();
    state.final_baevsky.reset();
    state.preview_bgr.release();
    state.session_start_ms = 0;
    state.session_elapsed_ms = 0;
    state.mode = mode;
}

void ApplyMetricsToState(AppState& state, const spectra::Metrics& metrics) {
    if (metrics.has_breathing()) {
        const auto& breathing = metrics.breathing();
        if (breathing.rate_size() > 0) {
            const auto& rate = breathing.rate(breathing.rate_size() - 1);
            state.breathing_rate = rate.value();
            if (rate.stable()) {
                state.breathing_samples.push_back(rate.value());
            }
        }
        for (const auto& sample : breathing.upper_trace()) {
            PushTrace(state.breathing_trace, sample.timestamp(), sample.value());
        }
    }

    if (metrics.has_cardio()) {
        const auto& cardio = metrics.cardio();
        if (cardio.pulse_rate_size() > 0) {
            const auto& pulse = cardio.pulse_rate(cardio.pulse_rate_size() - 1);
            state.pulse_bpm = pulse.value();
            if (pulse.stable()) {
                state.pulse_samples.push_back(pulse.value());
            }
            PushTrace(state.pulse_trace, pulse.timestamp(), pulse.value());
        }
        if (cardio.hrv_size() > 0) {
            const auto& hrv = cardio.hrv(cardio.hrv_size() - 1);
            if (hrv.stable()) {
                state.rmssd = hrv.rmssd();
                state.sdnn = hrv.sdnn();
                state.mean_nn = hrv.mean_nn();
                state.baevsky = hrv.baevsky();
                if (!state.initial_baevsky.has_value()) {
                    state.initial_baevsky = hrv.baevsky();
                }
                state.final_baevsky = hrv.baevsky();
            }
        }
    }

    if (metrics.has_face()) {
        const auto& face = metrics.face();
        if (face.expression_size() > 0) {
            const auto& expression = face.expression(face.expression_size() - 1);
            spectra::ExpressionType best = spectra::ExpressionType::NEUTRAL;
            float best_score = -1.0f;
            for (const auto& score : expression.scores()) {
                if (score.confidence() > best_score) {
                    best_score = score.confidence();
                    best = score.type();
                }
            }
            state.expression_label = ExpressionName(best);
            state.expression_confidence = best_score;
        }
        if (face.blinking_size() > 0) {
            state.blinking = face.blinking(face.blinking_size() - 1).detected();
        }
        if (face.talking_size() > 0) {
            state.talking = face.talking(face.talking_size() - 1).detected();
        }
    }
}

}  // namespace mindful
