#pragma once

#include <memory>
#include <mutex>
#include <string>

#include <smartspectra/messages/insights.pb.h>
#include <smartspectra/smartspectra.h>

#include "app_state.hpp"

namespace mindful {

void ApplyInsightToState(AppState& state, const presage::smartspectra::Insight& insight);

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
    void SetInsightText(const std::string& text);

private:
    void BindCallbacks(presage::smartspectra::SmartSpectra& sdk);
    std::shared_ptr<presage::smartspectra::SmartSpectra> CopySdk() const;
    void ReleaseSdk();

    std::string api_key_;
    std::string video_path_;
    bool enable_telemetry_ = true;

    mutable std::mutex sdk_mutex_;
    std::shared_ptr<presage::smartspectra::SmartSpectra> sdk_;

    mutable std::mutex mutex_;
    AppState state_;
    bool failed_ = false;
};

}  // namespace mindful
