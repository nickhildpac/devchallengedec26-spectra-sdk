#include "session.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <utility>

#include <opencv2/imgproc.hpp>
#include <smartspectra/smartspectra_config.h>

namespace mindful {
namespace spectra = presage::smartspectra;

namespace {

constexpr size_t kMaxTracePoints = 360;

int64_t NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

std::string CacheDirectory() {
    const char* home = std::getenv("HOME");
#ifdef _WIN32
    home = std::getenv("USERPROFILE");
#endif
    std::filesystem::path dir =
        home ? std::filesystem::path(home) / ".cache" / "mindful-moments"
             : std::filesystem::temp_directory_path() / "mindful-moments";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir.string();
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

cv::Mat FrameToBgr(const spectra::FrameBuffer& frame) {
    if (frame.data == nullptr || frame.width <= 0 || frame.height <= 0) {
        return {};
    }

    cv::Mat bgr;
    switch (frame.format) {
        case spectra::PixelFormat::kRGB: {
            cv::Mat rgb(frame.height, frame.width, CV_8UC3,
                        const_cast<uint8_t*>(frame.data), frame.stride_bytes);
            cv::cvtColor(rgb, bgr, cv::COLOR_RGB2BGR);
            break;
        }
        case spectra::PixelFormat::kBGR: {
            cv::Mat src(frame.height, frame.width, CV_8UC3,
                        const_cast<uint8_t*>(frame.data), frame.stride_bytes);
            bgr = src.clone();
            break;
        }
        case spectra::PixelFormat::kRGBA: {
            cv::Mat rgba(frame.height, frame.width, CV_8UC4,
                         const_cast<uint8_t*>(frame.data), frame.stride_bytes);
            cv::cvtColor(rgba, bgr, cv::COLOR_RGBA2BGR);
            break;
        }
        case spectra::PixelFormat::kBGRA: {
            cv::Mat bgra(frame.height, frame.width, CV_8UC4,
                         const_cast<uint8_t*>(frame.data), frame.stride_bytes);
            cv::cvtColor(bgra, bgr, cv::COLOR_BGRA2BGR);
            break;
        }
        default:
            return {};
    }
    return bgr;
}

}  // namespace

Session::Session(std::string api_key, std::string video_path, bool enable_telemetry)
    : api_key_(std::move(api_key)),
      video_path_(std::move(video_path)),
      enable_telemetry_(enable_telemetry) {}

Session::~Session() {
    Stop();
}

void Session::PushTrace(std::deque<TracePoint>& dest, int64_t ts, float value, size_t max_points) {
    dest.push_back(TracePoint{ts, value});
    while (dest.size() > max_points) {
        dest.pop_front();
    }
}

void Session::BindCallbacks() {
    sdk_->SetOnProcessingStatusChanged([this](spectra::ProcessingStatus status) {
        std::lock_guard<std::mutex> lock(mutex_);
        state_.status_text = spectra::ToString(status);
        if (status == spectra::ProcessingStatus::kRunning) {
            state_.screen = AppScreen::kRunning;
        } else if (status == spectra::ProcessingStatus::kError) {
            failed_ = true;
        }
    });

    sdk_->SetOnValidationStatusChanged([this](const spectra::ValidationStatus& status, int64_t) {
        std::lock_guard<std::mutex> lock(mutex_);
        state_.validation_ok = status.code == spectra::ValidationCode::kOk;
        state_.validation_text = status.hint.empty() ? spectra::ToString(status.code) : status.hint;
    });

    sdk_->SetOnMetrics([this](const spectra::Metrics& metrics, int64_t) { ApplyMetrics(metrics); });

    sdk_->SetOnVideoOutput([this](const spectra::FrameBuffer& frame, int64_t) {
        cv::Mat bgr = FrameToBgr(frame);
        if (bgr.empty()) {
            return;
        }
        cv::Mat mirrored;
        cv::flip(bgr, mirrored, 1);
        std::lock_guard<std::mutex> lock(mutex_);
        state_.preview_bgr = std::move(mirrored);
    });

    sdk_->SetOnInsight([this](const spectra::Insight& insight) {
        std::lock_guard<std::mutex> lock(mutex_);
        const bool matches_request =
            state_.pending_insight_id != 0 && insight.request_id() == state_.pending_insight_id;
        if (insight.has_analysis()) {
            state_.insight_text = insight.analysis();
        } else if (insight.has_error()) {
            state_.insight_text = "Insight unavailable: " + insight.error();
        }
        if (matches_request) {
            state_.insight_pending = false;
            state_.pending_insight_id = 0;
        }
    });

    sdk_->SetOnError([this](const spectra::SmartSpectraError& error) {
        std::lock_guard<std::mutex> lock(mutex_);
        failed_ = true;
        state_.error_text = error.FullMessage();
        std::cerr << error.FullMessage() << '\n';
    });
}

void Session::ApplyMetrics(const spectra::Metrics& metrics) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (metrics.has_breathing()) {
        const auto& breathing = metrics.breathing();
        if (breathing.rate_size() > 0) {
            const auto& rate = breathing.rate(breathing.rate_size() - 1);
            state_.breathing_rate = rate.value();
            state_.breathing_samples.push_back(rate.value());
        }
        for (const auto& sample : breathing.upper_trace()) {
            PushTrace(state_.breathing_trace, sample.timestamp(), sample.value(), kMaxTracePoints);
        }
    }

    if (metrics.has_cardio()) {
        const auto& cardio = metrics.cardio();
        if (cardio.pulse_rate_size() > 0) {
            const auto& pulse = cardio.pulse_rate(cardio.pulse_rate_size() - 1);
            state_.pulse_bpm = pulse.value();
            state_.pulse_samples.push_back(pulse.value());
            PushTrace(state_.pulse_trace, pulse.timestamp(), pulse.value(), kMaxTracePoints);
        }
        if (cardio.hrv_size() > 0) {
            const auto& hrv = cardio.hrv(cardio.hrv_size() - 1);
            state_.rmssd = hrv.rmssd();
            state_.sdnn = hrv.sdnn();
            state_.mean_nn = hrv.mean_nn();
            state_.baevsky = hrv.baevsky();
            if (!state_.initial_baevsky.has_value()) {
                state_.initial_baevsky = hrv.baevsky();
            }
            state_.final_baevsky = hrv.baevsky();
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
            state_.expression_label = ExpressionName(best);
            state_.expression_confidence = best_score;
        }
        if (face.blinking_size() > 0) {
            state_.blinking = face.blinking(face.blinking_size() - 1).detected();
        }
        if (face.talking_size() > 0) {
            state_.talking = face.talking(face.talking_size() - 1).detected();
        }
    }
}

bool Session::Start(std::string* error) {
    if (const auto err = spectra::Preconfigure(CacheDirectory()); !err.ok()) {
        if (error) {
            *error = err.FullMessage();
        }
        return false;
    }

    spectra::SmartSpectraConfig config;
    config.api_key = api_key_;
    config.enable_telemetry = enable_telemetry_;
    config.requested_metrics = spectra::SmartSpectraConfig::BreathingMetrics();
    config.AddMetrics(spectra::SmartSpectraConfig::CardioMetrics());
    config.AddMetrics(spectra::SmartSpectraConfig::FaceMetrics());

    sdk_ = std::make_unique<spectra::SmartSpectra>(config);
    BindCallbacks();

    spectra::SmartSpectraError source_error;
    if (!video_path_.empty()) {
        source_error = sdk_->UseFile(video_path_).Build();
    } else {
        source_error = sdk_->UseCamera(spectra::CameraSelection::Default())
                           .SetResolution(1280, 720)
                           .SetFps(30)
                           .Build();
    }
    if (!source_error.ok()) {
        if (error) {
            *error = source_error.FullMessage();
        }
        sdk_.reset();
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        state_.screen = AppScreen::kStarting;
        state_.status_text = "Starting SmartSpectra";
        state_.error_text.clear();
        state_.session_start_ms = NowMs();
        state_.session_elapsed_ms = 0;
        failed_ = false;
        state_.pulse_samples.clear();
        state_.breathing_samples.clear();
        state_.breathing_trace.clear();
        state_.pulse_trace.clear();
        state_.initial_baevsky.reset();
        state_.final_baevsky.reset();
        state_.pulse_bpm.reset();
        state_.breathing_rate.reset();
        state_.rmssd.reset();
        state_.sdnn.reset();
        state_.mean_nn.reset();
        state_.baevsky.reset();
    }

    if (const auto err = sdk_->Start(); !err.ok()) {
        if (error) {
            *error = err.FullMessage();
        }
        sdk_.reset();
        return false;
    }
    return true;
}

void Session::Stop() {
    if (!sdk_) {
        return;
    }
    (void)sdk_->Stop();
    sdk_.reset();
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_.screen == AppScreen::kRunning || state_.screen == AppScreen::kStarting) {
        state_.screen = AppScreen::kSummary;
        state_.status_text = "Session complete";
    }
    state_.preview_bgr.release();
}

bool Session::RequestInsight(const std::string& prompt, std::string* error) {
    if (!sdk_) {
        if (error) {
            *error = "No active session";
        }
        return false;
    }
    int32_t request_id = 0;
    if (const auto err = sdk_->RequestInsight(prompt, &request_id); !err.ok()) {
        if (error) {
            *error = err.FullMessage();
        }
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    state_.insight_pending = true;
    state_.pending_insight_id = request_id;
    state_.insight_text = "Analyzing your current breathing, pulse, and HRV...";
    return true;
}

bool Session::IsRunning() const {
    return sdk_ && sdk_->GetStatus() == spectra::ProcessingStatus::kRunning;
}

bool Session::HasFailed() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return failed_ || (sdk_ && sdk_->GetStatus() == spectra::ProcessingStatus::kError);
}

AppState Session::Snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

void Session::SetScreen(AppScreen screen) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.screen = screen;
}

void Session::SetMode(BreathingMode mode) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.mode = mode;
}

void Session::TickClock() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_.session_start_ms > 0 &&
        (state_.screen == AppScreen::kRunning || state_.screen == AppScreen::kStarting)) {
        state_.session_elapsed_ms = NowMs() - state_.session_start_ms;
    }
}

void Session::ClearError() {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.error_text.clear();
    failed_ = false;
}

void Session::SetError(const std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.error_text = error;
}

}  // namespace mindful
