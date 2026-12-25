#include "session.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <utility>

#include <opencv2/imgproc.hpp>
#include <smartspectra/smartspectra_config.h>

#include "metrics.hpp"

namespace mindful {
namespace spectra = presage::smartspectra;

namespace {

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
      enable_telemetry_(enable_telemetry) {
    state_.expression_label = "--";
}

Session::~Session() {
    ReleaseSdk();
}

void Session::ReleaseSdk() {
    std::shared_ptr<spectra::SmartSpectra> sdk;
    {
        std::lock_guard<std::mutex> lock(sdk_mutex_);
        sdk = std::move(sdk_);
        sdk_.reset();
    }
    if (sdk) {
        (void)sdk->Stop();
    }
}

std::shared_ptr<spectra::SmartSpectra> Session::CopySdk() const {
    std::lock_guard<std::mutex> lock(sdk_mutex_);
    return sdk_;
}

void Session::BindCallbacks(spectra::SmartSpectra& sdk) {
    sdk.SetOnProcessingStatusChanged([this](spectra::ProcessingStatus status) {
        std::lock_guard<std::mutex> lock(mutex_);
        state_.status_text = spectra::ToString(status);
        if (status == spectra::ProcessingStatus::kRunning) {
            state_.screen = AppScreen::kRunning;
            if (state_.session_start_ms == 0) {
                state_.session_start_ms = NowMs();
            }
        } else if (status == spectra::ProcessingStatus::kError) {
            failed_ = true;
        }
    });

    sdk.SetOnValidationStatusChanged([this](const spectra::ValidationStatus& status, int64_t) {
        std::lock_guard<std::mutex> lock(mutex_);
        state_.validation_ok = status.code == spectra::ValidationCode::kOk;
        state_.validation_text = status.hint.empty() ? spectra::ToString(status.code) : status.hint;
    });

    sdk.SetOnMetrics([this](const spectra::Metrics& metrics, int64_t) {
        std::lock_guard<std::mutex> lock(mutex_);
        ApplyMetricsToState(state_, metrics);
    });

    sdk.SetOnVideoOutput([this](const spectra::FrameBuffer& frame, int64_t) {
        cv::Mat bgr = FrameToBgr(frame);
        if (bgr.empty()) {
            return;
        }
        cv::Mat mirrored;
        cv::flip(bgr, mirrored, 1);
        std::lock_guard<std::mutex> lock(mutex_);
        state_.preview_bgr = std::move(mirrored);
    });

    sdk.SetOnInsight([this](const spectra::Insight& insight) {
        std::lock_guard<std::mutex> lock(mutex_);
        ApplyInsightToState(state_, insight);
    });

    sdk.SetOnError([this](const spectra::SmartSpectraError& error) {
        std::lock_guard<std::mutex> lock(mutex_);
        failed_ = true;
        state_.error_text = error.FullMessage();
        std::cerr << error.FullMessage() << '\n';
    });
}

void ApplyInsightToState(AppState& state, const spectra::Insight& insight) {
    const bool matches_request =
        state.pending_insight_id != 0 && insight.request_id() == state.pending_insight_id;
    if (state.insight_pending && !matches_request) {
        return;
    }
    if (!state.insight_pending && state.insight_user_reply && !matches_request) {
        return;
    }
    if (insight.has_analysis()) {
        state.insight_text = insight.analysis();
    } else if (insight.has_error()) {
        state.insight_text = "Insight unavailable: " + insight.error();
    }
    if (matches_request) {
        state.insight_pending = false;
        state.pending_insight_id = 0;
        state.insight_user_reply = true;
    }
}

bool Session::Start(std::string* error) {
    ReleaseSdk();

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

    auto sdk = std::make_shared<spectra::SmartSpectra>(config);
    BindCallbacks(*sdk);

    spectra::SmartSpectraError source_error;
    if (!video_path_.empty()) {
        source_error = sdk->UseFile(video_path_).Build();
    } else {
        source_error = sdk->UseCamera(spectra::CameraSelection::Default())
                           .SetResolution(1280, 720)
                           .SetFps(30)
                           .Build();
    }
    if (!source_error.ok()) {
        if (error) {
            *error = source_error.FullMessage();
        }
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        ResetSessionState(state_);
        failed_ = false;
    }
    {
        std::lock_guard<std::mutex> lock(sdk_mutex_);
        sdk_ = sdk;
    }

    if (const auto err = sdk->Start(); !err.ok()) {
        if (error) {
            *error = err.FullMessage();
        }
        (void)sdk->Stop();
        std::lock_guard<std::mutex> lock(sdk_mutex_);
        if (sdk_ == sdk) {
            sdk_.reset();
        }
        return false;
    }
    return true;
}

void Session::Stop() {
    ReleaseSdk();

    std::lock_guard<std::mutex> lock(mutex_);
    if (state_.insight_pending) {
        state_.insight_pending = false;
        state_.pending_insight_id = 0;
        state_.insight_text = "Session ended before the insight arrived.";
    }
    if (state_.screen == AppScreen::kRunning || state_.screen == AppScreen::kStarting) {
        state_.screen = AppScreen::kSummary;
        state_.status_text = "Session complete";
    }
    state_.preview_bgr.release();
}

bool Session::RequestInsight(const std::string& prompt, std::string* error) {
    auto sdk = CopySdk();
    if (!sdk) {
        if (error) {
            *error = "No active session";
        }
        return false;
    }
    int32_t request_id = 0;
    if (const auto err = sdk->RequestInsight(prompt, &request_id); !err.ok()) {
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
    auto sdk = CopySdk();
    return sdk && sdk->GetStatus() == spectra::ProcessingStatus::kRunning;
}

bool Session::HasFailed() const {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (failed_) {
            return true;
        }
    }
    auto sdk = CopySdk();
    return sdk && sdk->GetStatus() == spectra::ProcessingStatus::kError;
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

void Session::SetInsightText(const std::string& text) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.insight_text = text;
    state_.insight_pending = false;
    state_.pending_insight_id = 0;
    state_.insight_user_reply = false;
}

}  // namespace mindful
