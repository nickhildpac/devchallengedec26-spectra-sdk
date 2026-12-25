#include <atomic>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include <opencv2/highgui.hpp>
#include <opencv2/imgcodecs.hpp>
#include <smartspectra/smartspectra.h>

#include "session.hpp"
#include "ui.hpp"

namespace {

std::atomic<bool> g_stop{false};

void HandleSignal(int) {
    g_stop = true;
}

struct Options {
    std::string api_key;
    std::string video_path;
    bool headless = false;
    bool list_cameras = false;
    bool enable_telemetry = true;
    bool accept_consent = false;
    bool help = false;
    std::string dump_ui;
};

void PrintHelp() {
    std::cout
        << "Mindful Moments — C++ meditation coach using SmartSpectra\n\n"
        << "Usage:\n"
        << "  mindful_moments --api-key=KEY [options]\n"
        << "  SMARTSPECTRA_API_KEY=KEY mindful_moments [options]\n\n"
        << "Options:\n"
        << "  --api-key=KEY           Presage Physiology API key\n"
        << "  --video=PATH            Replay a video file instead of the camera\n"
        << "  --headless              Run without an OpenCV window\n"
        << "  --list-cameras          Print discovered cameras and exit\n"
        << "  --disable-telemetry     Opt out of SmartSpectra SDK telemetry\n"
        << "  --accept-consent        Skip the on-screen consent prompt (headless)\n"
        << "  --dump-ui=DIR           Write consent/ready/session screens to DIR and exit\n"
        << "  --help                  Show this help\n";
}

bool StartsWith(const std::string& value, const std::string& prefix) {
    return value.rfind(prefix, 0) == 0;
}

Options ParseArgs(int argc, char** argv) {
    Options options;
    if (const char* env = std::getenv("SMARTSPECTRA_API_KEY")) {
        options.api_key = env;
    }
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            options.help = true;
        } else if (arg == "--headless") {
            options.headless = true;
        } else if (arg == "--list-cameras") {
            options.list_cameras = true;
        } else if (arg == "--disable-telemetry") {
            options.enable_telemetry = false;
        } else if (arg == "--accept-consent") {
            options.accept_consent = true;
        } else if (StartsWith(arg, "--api-key=")) {
            options.api_key = arg.substr(std::string("--api-key=").size());
        } else if (StartsWith(arg, "--video=")) {
            options.video_path = arg.substr(std::string("--video=").size());
        } else if (StartsWith(arg, "--dump-ui=")) {
            options.dump_ui = arg.substr(std::string("--dump-ui=").size());
        } else if (arg == "--api-key" && i + 1 < argc) {
            options.api_key = argv[++i];
        } else if (arg == "--video" && i + 1 < argc) {
            options.video_path = argv[++i];
        } else if (!StartsWith(arg, "-") && options.api_key.empty()) {
            options.api_key = arg;
        } else {
            std::cerr << "Unknown argument: " << arg << '\n';
            options.help = true;
        }
    }
    return options;
}

void PrintConsent() {
    std::cout
        << "\nMindful Moments uses your camera to estimate pulse, breathing, HRV,\n"
        << "and facial expression for a wellness session.\n"
        << "- Video is processed on this device and is not stored by the app.\n"
        << "- Session numbers stay in memory and are discarded on exit.\n"
        << "- Optional LLM Insights send numeric vitals and your prompt to Presage.\n"
        << "- SDK telemetry is on unless you pass --disable-telemetry.\n"
        << "- This is not a medical device and does not diagnose or treat.\n\n";
}

int ListCameras() {
    std::vector<presage::smartspectra::CameraInfo> cameras;
    if (const auto err = presage::smartspectra::SmartSpectra::AvailableCameras(cameras); !err.ok()) {
        std::cerr << err.FullMessage() << '\n';
        return 1;
    }
    if (cameras.empty()) {
        std::cout << "No cameras discovered.\n";
        return 0;
    }
    for (const auto& camera : cameras) {
        std::cout << camera.id << '\t' << camera.name.value_or("Unnamed camera") << '\n';
    }
    return 0;
}

bool WaitForGuiConsent() {
    const std::string window = "Mindful Moments";
    cv::namedWindow(window, cv::WINDOW_NORMAL);
    cv::resizeWindow(window, 1100, 720);
    while (!g_stop) {
        cv::imshow(window, mindful::RenderConsent());
        const int key = cv::waitKey(30) & 0xFF;
        if (key == 'y' || key == 'Y') {
            return true;
        }
        if (key == 'n' || key == 'N' || key == 'q' || key == 'Q' || key == 27) {
            return false;
        }
    }
    return false;
}

bool WaitForCliConsent() {
    PrintConsent();
    std::cout << "Type YES to consent: " << std::flush;
    std::string answer;
    if (!std::getline(std::cin, answer)) {
        return false;
    }
    return answer == "YES" || answer == "yes" || answer == "Y" || answer == "y";
}

int RunHeadless(mindful::Session& session) {
    std::string error;
    if (!session.Start(&error)) {
        std::cerr << "Failed to start: " << error << '\n';
        return 1;
    }
    std::cout << "Measuring. Press Ctrl+C to stop.\n";
    while (!g_stop && !session.HasFailed()) {
        session.TickClock();
        const auto state = session.Snapshot();
        std::cout << "pulse=" << (state.pulse_bpm ? std::to_string(*state.pulse_bpm) : "--")
                  << " breath=" << (state.breathing_rate ? std::to_string(*state.breathing_rate) : "--")
                  << " expr=" << state.expression_label
                  << " hint=" << state.validation_text << '\n';
        if (!session.IsRunning() && state.screen == mindful::AppScreen::kStarting) {
            // Keep waiting while the SDK authenticates and warms up.
        } else if (!session.IsRunning() && state.session_elapsed_ms > 1500) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    }
    session.Stop();
    const auto summary = session.Snapshot();
    std::cout << "Session ended. pulse samples=" << summary.pulse_samples.size()
              << " breathing samples=" << summary.breathing_samples.size() << '\n';
    return session.HasFailed() ? 1 : 0;
}

int RunGui(mindful::Session& session) {
    const std::string window = "Mindful Moments";
    cv::namedWindow(window, cv::WINDOW_NORMAL);
    cv::resizeWindow(window, 1400, 860);
    session.SetScreen(mindful::AppScreen::kReady);

    bool running_loop = true;
    std::atomic<bool> start_in_progress{false};
    std::thread start_thread;

    auto join_start = [&]() {
        if (start_thread.joinable()) {
            start_thread.join();
        }
    };

    while (running_loop && !g_stop) {
        session.TickClock();
        auto state = session.Snapshot();

        if (state.screen == mindful::AppScreen::kReady) {
            cv::imshow(window, mindful::RenderReady(state));
        } else {
            cv::imshow(window, mindful::RenderFrame(state));
        }

        const int key = cv::waitKey(20) & 0xFF;
        if (key == 'q' || key == 'Q' || key == 27) {
            running_loop = false;
            break;
        }
        if (state.screen == mindful::AppScreen::kReady) {
            if (key == '1') {
                session.SetMode(mindful::BreathingMode::kGuided);
            } else if (key == '2') {
                session.SetMode(mindful::BreathingMode::kBox);
            } else if (key == '3') {
                session.SetMode(mindful::BreathingMode::kFree);
            } else if (key == ' ' && !start_in_progress.load()) {
                session.ClearError();
                session.SetScreen(mindful::AppScreen::kStarting);
                join_start();
                start_in_progress = true;
                start_thread = std::thread([&session, &start_in_progress]() {
                    std::string error;
                    if (!session.Start(&error)) {
                        session.SetScreen(mindful::AppScreen::kReady);
                        session.SetError(error);
                        std::cerr << error << '\n';
                    }
                    start_in_progress = false;
                });
            }
        } else if (state.screen == mindful::AppScreen::kRunning ||
                   state.screen == mindful::AppScreen::kStarting) {
            if (key == ' ' && !start_in_progress.load()) {
                session.Stop();
            } else if (key == 'i' || key == 'I') {
                std::string error;
                const std::string prompt =
                    "Give a short wellness check-in for this meditation session. "
                    "Comment on breathing pace, pulse steadiness, and relaxation cues. "
                    "Do not diagnose or give medical advice.";
                if (!session.RequestInsight(prompt, &error)) {
                    std::cerr << error << '\n';
                }
            }
            if (session.HasFailed()) {
                session.Stop();
            }
            if (!session.IsRunning() && state.screen == mindful::AppScreen::kRunning &&
                state.session_elapsed_ms > 2000) {
                session.Stop();
            }
        } else if (state.screen == mindful::AppScreen::kSummary) {
            if (key == ' ') {
                session.SetScreen(mindful::AppScreen::kReady);
            }
        }
    }

    join_start();
    session.Stop();
    cv::destroyAllWindows();
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::signal(SIGINT, HandleSignal);
    const Options options = ParseArgs(argc, argv);
    if (options.help) {
        PrintHelp();
        return 0;
    }
    if (options.list_cameras) {
        return ListCameras();
    }
    if (!options.dump_ui.empty()) {
        std::filesystem::create_directories(options.dump_ui);
        cv::imwrite(options.dump_ui + "/consent.png", mindful::RenderConsent());
        mindful::AppState ready;
        ready.screen = mindful::AppScreen::kReady;
        cv::imwrite(options.dump_ui + "/ready.png", mindful::RenderReady(ready));
        mindful::AppState live;
        live.screen = mindful::AppScreen::kRunning;
        live.status_text = "kRunning";
        live.validation_ok = true;
        live.validation_text = "Ready to measure";
        live.pulse_bpm = 68.0f;
        live.breathing_rate = 8.0f;
        live.rmssd = 42.5;
        live.sdnn = 51.0;
        live.mean_nn = 880.0;
        live.baevsky = 72.0;
        live.expression_label = "Calm / Happy";
        live.session_elapsed_ms = 45000;
        for (int i = 0; i < 80; ++i) {
            live.breathing_trace.push_back({i * 33000, std::sin(i / 6.0f)});
            live.pulse_trace.push_back({i * 250000, 66.0f + std::sin(i / 8.0f)});
        }
        cv::imwrite(options.dump_ui + "/session.png", mindful::RenderFrame(live));
        live.screen = mindful::AppScreen::kSummary;
        live.pulse_samples = {66, 67, 68, 69};
        live.breathing_samples = {8, 9, 8};
        live.initial_baevsky = 90;
        live.final_baevsky = 70;
        live.insight_text = "Breathing looks slower and steadier than at the start of the session.";
        cv::imwrite(options.dump_ui + "/summary.png", mindful::RenderFrame(live));
        std::cout << "Wrote UI screens to " << options.dump_ui << '\n';
        return 0;
    }

    std::cout << "SmartSpectra SDK " << presage::smartspectra::SmartSpectra::version << '\n';

    if (options.api_key.empty()) {
        std::cerr << "Missing API key. Pass --api-key=KEY or set SMARTSPECTRA_API_KEY.\n";
        PrintHelp();
        return 1;
    }

    const bool consented =
        options.accept_consent || (options.headless ? WaitForCliConsent() : WaitForGuiConsent());
    if (!consented) {
        std::cout << "Consent declined. Camera was not started.\n";
        cv::destroyAllWindows();
        return 0;
    }

    mindful::Session session(options.api_key, options.video_path, options.enable_telemetry);
    if (options.headless) {
        return RunHeadless(session);
    }
    return RunGui(session);
}
