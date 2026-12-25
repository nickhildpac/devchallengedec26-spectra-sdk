#include "ui.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

#include <opencv2/imgproc.hpp>

#include "breathing.hpp"

namespace mindful {
namespace {

const cv::Scalar kBg(25, 20, 15);
const cv::Scalar kPanel(50, 40, 32);
const cv::Scalar kText(244, 237, 232);
const cv::Scalar kMuted(169, 152, 139);
const cv::Scalar kCalm(246, 181, 100);
const cv::Scalar kBreath(132, 199, 129);
const cv::Scalar kPulse(80, 83, 239);
const cv::Scalar kWarn(77, 183, 255);

void Put(cv::Mat& canvas, const std::string& text, cv::Point origin, double scale,
         const cv::Scalar& color, int thickness = 1) {
    cv::putText(canvas, ToDisplayText(text), origin, cv::FONT_HERSHEY_SIMPLEX, scale, color,
                thickness, cv::LINE_AA);
}

std::string FormatNumber(double value, int decimals) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(decimals) << value;
    return out.str();
}

std::string FormatOptional(const std::optional<float>& value, int decimals) {
    return value.has_value() ? FormatNumber(*value, decimals) : "--";
}

std::string FormatOptional(const std::optional<double>& value, int decimals) {
    return value.has_value() ? FormatNumber(*value, decimals) : "--";
}

std::string FormatDuration(int64_t ms) {
    const int total = static_cast<int>(ms / 1000);
    std::ostringstream out;
    out << std::setw(2) << std::setfill('0') << (total / 60) << ':' << std::setw(2)
        << std::setfill('0') << (total % 60);
    return out.str();
}

void DrawPanel(cv::Mat& canvas, cv::Rect rect) {
    cv::rectangle(canvas, rect, kPanel, cv::FILLED);
}

void DrawWrapped(cv::Mat& canvas, const std::string& text, cv::Rect box, double scale,
                 const cv::Scalar& color) {
    const int max_chars = std::max(18, box.width / 9);
    const int line_height = std::max(16, static_cast<int>(28 * scale / 0.5));
    const int max_lines = std::max(1, (box.height - 8) / line_height);
    bool truncated = false;
    const auto lines = WrapLines(text, max_chars, max_lines, &truncated);
    int y = box.y + 22;
    for (const auto& line : lines) {
        Put(canvas, line, {box.x, y}, scale, color);
        y += line_height;
    }
}

void DrawTrace(cv::Mat& canvas, cv::Rect box, const std::deque<TracePoint>& trace,
               const cv::Scalar& color) {
    cv::rectangle(canvas, box, cv::Scalar(38, 30, 24), cv::FILLED);
    if (trace.size() < 2) {
        Put(canvas, "Waiting for samples", {box.x + 12, box.y + box.height / 2}, 0.45, kMuted);
        return;
    }

    float min_v = trace.front().value;
    float max_v = trace.front().value;
    for (const auto& p : trace) {
        min_v = std::min(min_v, p.value);
        max_v = std::max(max_v, p.value);
    }
    if (std::abs(max_v - min_v) < 1e-3f) {
        max_v += 1.0f;
        min_v -= 1.0f;
    }

    std::vector<cv::Point> pts;
    pts.reserve(trace.size());
    for (size_t i = 0; i < trace.size(); ++i) {
        const float x = box.x + (static_cast<float>(i) / static_cast<float>(trace.size() - 1)) *
                                    static_cast<float>(box.width - 1);
        const float norm = (trace[i].value - min_v) / (max_v - min_v);
        const float y = box.y + box.height - 4 - norm * static_cast<float>(box.height - 8);
        pts.emplace_back(static_cast<int>(x), static_cast<int>(y));
    }
    cv::polylines(canvas, pts, false, color, 2, cv::LINE_AA);
}

void DrawLetterboxed(cv::Mat& canvas, cv::Rect box, const cv::Mat& frame) {
    if (frame.empty() || box.width <= 0 || box.height <= 0) {
        return;
    }
    const double scale = std::min(static_cast<double>(box.width) / frame.cols,
                                  static_cast<double>(box.height) / frame.rows);
    const int fitted_w = std::max(1, static_cast<int>(std::lround(frame.cols * scale)));
    const int fitted_h = std::max(1, static_cast<int>(std::lround(frame.rows * scale)));
    cv::Mat fitted;
    cv::resize(frame, fitted, {fitted_w, fitted_h});
    const int x = box.x + (box.width - fitted_w) / 2;
    const int y = box.y + (box.height - fitted_h) / 2;
    fitted.copyTo(canvas(cv::Rect(x, y, fitted_w, fitted_h)));
}

float Average(const std::vector<float>& values) {
    if (values.empty()) {
        return 0.0f;
    }
    float sum = 0.0f;
    for (float v : values) {
        sum += v;
    }
    return sum / static_cast<float>(values.size());
}

void ReplaceAll(std::string& text, const std::string& from, const std::string& to) {
    size_t pos = 0;
    while ((pos = text.find(from, pos)) != std::string::npos) {
        text.replace(pos, from.size(), to);
        pos += to.size();
    }
}

}  // namespace

std::string ToDisplayText(const std::string& text) {
    std::string out = text;
    ReplaceAll(out, "\xE2\x80\x98", "'");
    ReplaceAll(out, "\xE2\x80\x99", "'");
    ReplaceAll(out, "\xE2\x80\x9C", "\"");
    ReplaceAll(out, "\xE2\x80\x9D", "\"");
    ReplaceAll(out, "\xE2\x80\x93", "-");
    ReplaceAll(out, "\xE2\x80\x94", "-");
    ReplaceAll(out, "\xE2\x80\xA6", "...");
    ReplaceAll(out, "\xC2\xA0", " ");
    std::string ascii;
    ascii.reserve(out.size());
    for (unsigned char ch : out) {
        ascii.push_back(ch < 128 ? static_cast<char>(ch) : '?');
    }
    return ascii;
}

std::vector<std::string> WrapLines(const std::string& text, int max_chars, int max_lines,
                                   bool* truncated) {
    std::vector<std::string> lines;
    if (truncated != nullptr) {
        *truncated = false;
    }
    if (max_chars < 1 || max_lines < 1) {
        if (truncated != nullptr) {
            *truncated = !text.empty();
        }
        return lines;
    }

    std::istringstream words(ToDisplayText(text));
    std::string word;
    std::string line;
    while (words >> word) {
        while (static_cast<int>(word.size()) > max_chars) {
            if (!line.empty()) {
                lines.push_back(line);
                line.clear();
                if (static_cast<int>(lines.size()) >= max_lines) {
                    if (truncated != nullptr) {
                        *truncated = true;
                    }
                    lines.back() = lines.back().substr(0, std::max(0, max_chars - 3)) + "...";
                    return lines;
                }
            }
            lines.push_back(word.substr(0, static_cast<size_t>(max_chars)));
            word.erase(0, static_cast<size_t>(max_chars));
            if (static_cast<int>(lines.size()) >= max_lines) {
                if (truncated != nullptr) {
                    *truncated = true;
                }
                lines.back() = lines.back().substr(0, std::max(0, max_chars - 3)) + "...";
                return lines;
            }
        }
        const std::string candidate = line.empty() ? word : line + " " + word;
        if (static_cast<int>(candidate.size()) > max_chars) {
            lines.push_back(line);
            line = word;
            if (static_cast<int>(lines.size()) >= max_lines) {
                if (truncated != nullptr) {
                    *truncated = true;
                }
                lines.back() = lines.back().substr(0, std::max(0, max_chars - 3)) + "...";
                return lines;
            }
        } else {
            line = candidate;
        }
    }
    if (!line.empty()) {
        if (static_cast<int>(lines.size()) >= max_lines) {
            if (truncated != nullptr) {
                *truncated = true;
            }
            if (!lines.empty()) {
                lines.back() = lines.back().substr(0, std::max(0, max_chars - 3)) + "...";
            }
            return lines;
        }
        lines.push_back(line);
    }
    return lines;
}

cv::Mat RenderConsent(int width, int height) {
    cv::Mat canvas(height, width, CV_8UC3, kBg);
    Put(canvas, "Mindful Moments", {40, 58}, 1.2, kCalm, 2);
    Put(canvas, "Camera consent and data handling", {40, 96}, 0.7, kText, 1);

    const std::vector<std::string> lines = {
        "This app uses your camera with SmartSpectra to estimate pulse, breathing,",
        "heart-rate variability, and facial expression for a wellness meditation session.",
        "",
        "Please review before the camera starts:",
        "  - Processing happens on this device. Raw video is not saved by the app.",
        "  - Derived numbers stay in memory for this session and are discarded on exit.",
        "  - While a session runs, SmartSpectra automatically sends pulse, HRV, and",
        "    breathing numbers to Presage for LLM Insights. Pressing I asks for an extra",
        "    check-in. There is no documented switch to turn those uploads off.",
        "  - Raw video and face images are not sent with insights.",
        "  - SDK telemetry is on by default and can be disabled with --disable-telemetry.",
        "  - Telemetry may include device diagnostics, not raw video or vitals values.",
        "  - This is general wellness software, not a medical device. No diagnosis.",
        "",
        "Press Y to consent and continue. Press N or Q to quit without using the camera.",
    };

    int y = 150;
    for (const auto& line : lines) {
        Put(canvas, line, {40, y}, 0.56, kText);
        y += 32;
    }
    return canvas;
}

cv::Mat RenderReady(const AppState& state, int width, int height) {
    cv::Mat canvas(height, width, CV_8UC3, kBg);
    Put(canvas, "Mindful Moments", {40, 58}, 1.15, kCalm, 2);
    Put(canvas, "Choose a session, then start when you are ready.", {40, 96}, 0.62, kText);

    Put(canvas, "1  Relaxing Breath (inhale 4, exhale 6)", {40, 170}, 0.65,
        state.mode == BreathingMode::kGuided ? kBreath : kMuted, 1);
    Put(canvas, "2  Box Breathing (4-4-4-4)", {40, 210}, 0.65,
        state.mode == BreathingMode::kBox ? kBreath : kMuted, 1);
    Put(canvas, "3  Free Meditation", {40, 250}, 0.65,
        state.mode == BreathingMode::kFree ? kBreath : kMuted, 1);

    Put(canvas, std::string("Selected: ") + ModeName(state.mode), {40, 310}, 0.7, kText, 1);
    Put(canvas, "SPACE  Start session     Q  Quit", {40, 370}, 0.65, kCalm, 1);
    Put(canvas, "Sit still, keep your face and upper chest in frame, and use even lighting.",
        {40, 430}, 0.52, kMuted);
    if (!state.error_text.empty()) {
        DrawWrapped(canvas, state.error_text, {40, 470, width - 80, 140}, 0.55, kPulse);
    }
    return canvas;
}

cv::Mat RenderFrame(const AppState& state, int width, int height) {
    if (state.screen == AppScreen::kSummary) {
        cv::Mat canvas(height, width, CV_8UC3, kBg);
        Put(canvas, "Session summary", {40, 58}, 1.15, kBreath, 2);
        Put(canvas, "Duration  " + FormatDuration(state.session_elapsed_ms), {40, 120}, 0.7, kText);
        Put(canvas,
            "Average pulse  " +
                (state.pulse_samples.empty() ? std::string("--")
                                             : FormatNumber(Average(state.pulse_samples), 0) + " BPM"),
            {40, 160}, 0.7, kText);
        Put(canvas,
            "Average breathing  " +
                (state.breathing_samples.empty()
                     ? std::string("--")
                     : FormatNumber(Average(state.breathing_samples), 0) + " / min"),
            {40, 200}, 0.7, kText);

        std::string cue = "Relaxation cue change  --";
        if (state.initial_baevsky && state.final_baevsky && *state.initial_baevsky != 0.0) {
            const double delta = *state.initial_baevsky - *state.final_baevsky;
            const double pct = (delta / *state.initial_baevsky) * 100.0;
            std::ostringstream out;
            out << "Relaxation cue change  " << std::showpos << std::fixed << std::setprecision(0)
                << pct << "%  (relative Baevsky index, wellness only)";
            cue = out.str();
        }
        Put(canvas, cue, {40, 240}, 0.62, kCalm);
        Put(canvas, "These numbers are informational wellness signals, not medical results.",
            {40, 290}, 0.55, kMuted);
        if (!state.error_text.empty()) {
            DrawWrapped(canvas, state.error_text, {40, 320, width - 80, 90}, 0.52, kPulse);
            DrawWrapped(canvas, state.insight_text, {40, 420, width - 80, 280}, 0.55, kText);
        } else {
            DrawWrapped(canvas, state.insight_text, {40, 330, width - 80, 360}, 0.55, kText);
        }
        Put(canvas, "SPACE  New session     Q  Quit", {40, height - 40}, 0.65, kCalm, 1);
        return canvas;
    }

    cv::Mat canvas(height, width, CV_8UC3, kBg);
    Put(canvas, "Mindful Moments", {24, 36}, 0.85, kCalm, 2);
    Put(canvas, FormatDuration(state.session_elapsed_ms), {width - 140, 36}, 0.85, kText, 2);
    Put(canvas, state.status_text, {280, 36}, 0.55, kMuted);

    const cv::Rect preview_rect(24, 56, 700, 440);
    DrawPanel(canvas, preview_rect);
    if (!state.preview_bgr.empty()) {
        DrawLetterboxed(canvas, preview_rect, state.preview_bgr);
    } else {
        Put(canvas, "Waiting for camera frames", {preview_rect.x + 190, preview_rect.y + 220}, 0.7,
            kMuted);
    }

    const auto cue = CueFor(state.mode, state.session_elapsed_ms);
    const cv::Point center(preview_rect.x + preview_rect.width / 2,
                           preview_rect.y + preview_rect.height - 78);
    cv::circle(canvas, center, static_cast<int>(46 * cue.scale), kBreath, 3, cv::LINE_AA);
    Put(canvas, cue.label, {center.x - 40, center.y + 6}, 0.6, kText, 1);

    const cv::Scalar banner = state.validation_ok ? cv::Scalar(40, 90, 40) : cv::Scalar(30, 40, 140);
    cv::rectangle(canvas, cv::Rect(preview_rect.x, preview_rect.y, preview_rect.width, 36), banner,
                  cv::FILLED);
    std::string hint = state.validation_text;
    if (hint.size() > 62) {
        hint = hint.substr(0, 59) + "...";
    }
    Put(canvas, hint, {preview_rect.x + 10, preview_rect.y + 24}, 0.5, kText);

    const int right = 744;
    DrawPanel(canvas, {right, 56, 632, 268});
    Put(canvas, "Live Presage signals", {right + 20, 86}, 0.6, kMuted);
    Put(canvas, "Pulse", {right + 20, 122}, 0.5, kMuted);
    Put(canvas, FormatOptional(state.pulse_bpm, 0) + " BPM", {right + 20, 156}, 0.9, kPulse, 2);
    Put(canvas, "Breathing", {right + 230, 122}, 0.5, kMuted);
    Put(canvas, FormatOptional(state.breathing_rate, 0) + " /min", {right + 230, 156}, 0.9, kBreath, 2);
    Put(canvas, "Expression", {right + 430, 122}, 0.5, kMuted);
    Put(canvas, state.expression_label, {right + 430, 156}, 0.62, kCalm, 1);

    Put(canvas, "HRV RMSSD  " + FormatOptional(state.rmssd, 1) + " ms", {right + 20, 200}, 0.55, kText);
    Put(canvas, "SDNN  " + FormatOptional(state.sdnn, 1) + " ms", {right + 250, 200}, 0.55, kText);
    Put(canvas, "Mean NN  " + FormatOptional(state.mean_nn, 0) + " ms", {right + 430, 200}, 0.55, kText);
    Put(canvas, "Baevsky cue  " + FormatOptional(state.baevsky, 0), {right + 20, 236}, 0.55, kWarn);
    Put(canvas, std::string("Blink ") + (state.blinking ? "yes" : "no") + "    Talk " +
                    (state.talking ? "yes" : "no"),
        {right + 250, 236}, 0.55, kMuted);
    Put(canvas, ModeName(state.mode), {right + 20, 276}, 0.52, kMuted);
    Put(canvas, "Wellness signals only. Not a medical measurement.", {right + 20, 304}, 0.48, kMuted);

    DrawPanel(canvas, {right, 340, 632, 156});
    Put(canvas, "Breathing waveform", {right + 20, 366}, 0.5, kMuted);
    DrawTrace(canvas, {right + 20, 378, 592, 102}, state.breathing_trace, kBreath);

    DrawPanel(canvas, {24, 512, 700, 200});
    Put(canvas, "Pulse rate trend", {44, 538}, 0.5, kMuted);
    DrawTrace(canvas, {44, 550, 660, 144}, state.pulse_trace, kPulse);

    DrawPanel(canvas, {right, 512, 632, 200});
    Put(canvas, "LLM Insight", {right + 20, 538}, 0.5, kMuted);
    DrawWrapped(canvas, state.insight_text, {right + 20, 548, 592, 148}, 0.48, kText);

    if (!state.error_text.empty()) {
        cv::rectangle(canvas, cv::Rect(24, 720, width - 48, 52), cv::Scalar(40, 40, 160), cv::FILLED);
        DrawWrapped(canvas, state.error_text, {36, 716, width - 72, 52}, 0.48, kText);
    } else {
        Put(canvas, "SPACE end session    I insight    Q quit     Wellness use only, not medical advice",
            {24, 754}, 0.52, kMuted);
    }
    Put(canvas,
        "Camera frames stay on this device. Sessions upload pulse, HRV, and breathing for insights.",
        {24, 800}, 0.48, kMuted);
    return canvas;
}

}  // namespace mindful
