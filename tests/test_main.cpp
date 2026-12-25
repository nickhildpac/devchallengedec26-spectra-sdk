#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#include <smartspectra/messages/insights.pb.h>
#include <smartspectra/messages/metrics.pb.h>

#include "breathing.hpp"
#include "cli.hpp"
#include "metrics.hpp"
#include "session.hpp"
#include "ui.hpp"

namespace {

int g_failures = 0;

void Check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++g_failures;
    }
}

void TestParseArgs() {
    const auto unknown = mindful::ParseArgs({"--nope"}, nullptr);
    Check(!unknown.ok, "unknown argument is rejected");

    const auto accept = mindful::ParseArgs({"--accept-consent"}, nullptr);
    Check(!accept.ok, "--accept-consent without --headless is rejected");

    const auto headless = mindful::ParseArgs({"--headless", "--accept-consent"}, "env-key");
    Check(headless.ok && headless.accept_consent && headless.api_key == "env-key",
          "headless consent skip keeps the environment key");

    const auto positional = mindful::ParseArgs({"cli-key"}, "env-key");
    Check(positional.ok && positional.api_key == "cli-key",
          "positional API key overrides the environment");

    const auto missing = mindful::ParseArgs({"--api-key"}, nullptr);
    Check(!missing.ok, "missing --api-key value is rejected");
}

void TestCueFor() {
    const auto start = mindful::CueFor(mindful::BreathingMode::kGuided, 0);
    Check(std::string(start.label) == "Inhale", "guided cue starts on inhale");
    Check(std::abs(start.scale - 1.0f) < 0.001f, "inhale starts at the resting scale");

    const auto mid = mindful::CueFor(mindful::BreathingMode::kGuided, 2000);
    Check(std::string(mid.label) == "Inhale", "mid-inhale stays on inhale");
    Check(mid.scale > start.scale + 0.05f, "breathing circle grows within the first second");

    const auto half = mindful::CueFor(mindful::BreathingMode::kGuided, 500);
    Check(half.scale > start.scale && half.scale < mid.scale,
          "breathing phase is computed in milliseconds");

    const auto exhale = mindful::CueFor(mindful::BreathingMode::kGuided, 4000);
    Check(std::string(exhale.label) == "Exhale", "guided cue switches to exhale at 4 seconds");

    const auto free = mindful::CueFor(mindful::BreathingMode::kFree, 1234);
    Check(std::string(free.label) == "Follow your breath", "free mode has no timed cue");
}

void TestWrapAndAscii() {
    const std::string fancy = "It\xE2\x80\x99s calm \xE2\x80\x94 breathe\xE2\x80\xA6";
    const std::string ascii = mindful::ToDisplayText(fancy);
    Check(ascii.find('?') == std::string::npos, "common punctuation becomes ASCII");
    Check(ascii.find("It's calm - breathe...") != std::string::npos,
          "curly quotes, dashes, and ellipsis are readable");

    bool truncated = false;
    const auto lines = mindful::WrapLines(
        "one two three four five six seven eight nine ten eleven twelve", 12, 2, &truncated);
    Check(truncated, "wrapped text reports truncation");
    Check(lines.size() == 2, "wrapped text keeps the requested line count");
    Check(lines.back().find("...") != std::string::npos, "truncated text ends with an ellipsis");
}

void TestApplyMetrics() {
    mindful::AppState state;
    presage::smartspectra::Metrics metrics;

    auto* unstable_pulse = metrics.mutable_cardio()->add_pulse_rate();
    unstable_pulse->set_value(90.0f);
    unstable_pulse->set_stable(false);
    unstable_pulse->set_timestamp(1000);

    auto* unstable_hrv = metrics.mutable_cardio()->add_hrv();
    unstable_hrv->set_baevsky(120.0);
    unstable_hrv->set_rmssd(10.0);
    unstable_hrv->set_stable(false);

    auto* unstable_breath = metrics.mutable_breathing()->add_rate();
    unstable_breath->set_value(18.0f);
    unstable_breath->set_stable(false);

    mindful::ApplyMetricsToState(state, metrics);
    Check(state.pulse_bpm.has_value() && *state.pulse_bpm == 90.0f, "live pulse still shows");
    Check(state.pulse_samples.empty(), "unstable pulse is excluded from the summary");
    Check(state.breathing_samples.empty(), "unstable breathing is excluded from the summary");
    Check(!state.initial_baevsky.has_value(), "unstable HRV does not set the baseline");

    auto* stable_pulse = metrics.mutable_cardio()->add_pulse_rate();
    stable_pulse->set_value(68.0f);
    stable_pulse->set_stable(true);
    stable_pulse->set_timestamp(2000);
    auto* stable_hrv = metrics.mutable_cardio()->add_hrv();
    stable_hrv->set_baevsky(80.0);
    stable_hrv->set_rmssd(42.0);
    stable_hrv->set_sdnn(50.0);
    stable_hrv->set_mean_nn(880.0);
    stable_hrv->set_stable(true);
    auto* stable_breath = metrics.mutable_breathing()->add_rate();
    stable_breath->set_value(8.0f);
    stable_breath->set_stable(true);

    mindful::ApplyMetricsToState(state, metrics);
    Check(state.pulse_samples.size() == 1 && state.pulse_samples.front() == 68.0f,
          "stable pulse is kept for the summary");
    Check(state.breathing_samples.size() == 1, "stable breathing is kept for the summary");
    Check(state.initial_baevsky.has_value() && *state.initial_baevsky == 80.0,
          "first stable Baevsky value becomes the baseline");
    Check(state.rmssd.has_value() && *state.rmssd == 42.0, "stable HRV updates the live reading");
}

void TestInsights() {
    mindful::AppState state;
    state.insight_text = "Waiting";
    state.insight_pending = true;
    state.pending_insight_id = 7;

    presage::smartspectra::Insight automatic;
    automatic.set_request_id(1);
    automatic.set_analysis("Automatic check-in");
    mindful::ApplyInsightToState(state, automatic);
    Check(state.insight_text == "Waiting", "automatic insight does not replace a pending reply");

    presage::smartspectra::Insight reply;
    reply.set_request_id(7);
    reply.set_analysis("Requested check-in");
    mindful::ApplyInsightToState(state, reply);
    Check(state.insight_text == "Requested check-in", "matching insight fills the panel");
    Check(!state.insight_pending && state.insight_user_reply, "user reply is marked complete");

    presage::smartspectra::Insight later;
    later.set_request_id(2);
    later.set_analysis("Later automatic check-in");
    mindful::ApplyInsightToState(state, later);
    Check(state.insight_text == "Requested check-in",
          "later automatic insight does not overwrite the user reply");
}

void TestReset() {
    mindful::AppState state;
    state.mode = mindful::BreathingMode::kBox;
    state.insight_text = "Old insight";
    state.insight_pending = true;
    state.pending_insight_id = 4;
    state.insight_user_reply = true;
    state.expression_label = "Low";
    state.blinking = true;
    state.talking = true;
    state.validation_ok = true;
    state.validation_text = "Old hint";
    state.session_start_ms = 1234;
    mindful::ResetSessionState(state);
    Check(state.mode == mindful::BreathingMode::kBox, "reset keeps the selected mode");
    Check(state.expression_label == "--", "reset clears the previous expression");
    Check(!state.blinking && !state.talking && !state.validation_ok, "reset clears face flags");
    Check(!state.insight_pending && state.pending_insight_id == 0 && !state.insight_user_reply,
          "reset clears insight request state");
    Check(state.session_start_ms == 0, "reset clears the session clock until running");
}

}  // namespace

int main() {
    TestParseArgs();
    TestCueFor();
    TestWrapAndAscii();
    TestApplyMetrics();
    TestInsights();
    TestReset();
    if (g_failures != 0) {
        std::cerr << g_failures << " checks failed\n";
        return 1;
    }
    std::cout << "All checks passed\n";
    return 0;
}
