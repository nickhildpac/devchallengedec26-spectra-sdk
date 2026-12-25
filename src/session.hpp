#pragma once

#include <memory>
#include <mutex>
#include <string>

#include <smartspectra/smartspectra.h>

#include "app_state.hpp"

namespace mindful {

class Session {
public:
    Session(std::string api_key, std::string video_path, bool enable_telemetry);
    ~Session();

    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    bool Start(std::string* error);
    void Stop();
    bool RequestInsight(const std::string& prompt, std::string* error);
    bool IsRunning() const;
    bool HasFailed() const;

    AppState Snapshot() const;
    void SetScreen(AppScreen screen);
    void SetMode(BreathingMode mode);
    void TickClock();
    void ClearError();
    void SetError(const std::string& error);

private:
    void BindCallbacks();
    void ApplyMetrics(const presage::smartspectra::Metrics& metrics);
    static void PushTrace(std::deque<TracePoint>& dest, int64_t ts, float value, size_t max_points);

    std::string api_key_;
    std::string video_path_;
    bool enable_telemetry_ = true;
    std::unique_ptr<presage::smartspectra::SmartSpectra> sdk_;

    mutable std::mutex mutex_;
    AppState state_;
    bool failed_ = false;
};

}  // namespace mindful
