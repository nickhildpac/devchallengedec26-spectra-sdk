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

#ifdef MINDFUL_USE_X11
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#endif

#include "cli.hpp"
#include "session.hpp"
#include "ui.hpp"

namespace {

std::atomic<bool> g_stop{false};

void HandleSignal(int) {
    g_stop = true;
}

void InstallSignalHandlers() {
    struct sigaction action {};
    action.sa_handler = HandleSignal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;
    sigaction(SIGINT, &action, nullptr);
    sigaction(SIGTERM, &action, nullptr);
}

void PrintConsent() {
    std::cout
        << "\nMindful Moments uses your camera to estimate pulse, breathing, HRV,\n"
        << "and facial expression for a wellness session.\n"
        << "- Video is processed on this device and is not stored by the app.\n"
        << "- Session numbers stay in memory and are discarded on exit.\n"
        << "- While a session runs, SmartSpectra automatically sends pulse, HRV,\n"
        << "  and breathing numbers to Presage for LLM Insights. Pressing I asks\n"
        << "  for an extra check-in. There is no documented switch to turn those\n"
        << "  uploads off. Raw video and face images are not sent.\n"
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

#ifdef MINDFUL_USE_X11
bool FindNamedWindow(Display* display, Window window, const std::string& title, bool* viewable) {
    char* name = nullptr;
    if (XFetchName(display, window, &name) && name != nullptr) {
        const bool match = title == name;
        XFree(name);
        if (match) {
            XWindowAttributes attrs{};
            if (XGetWindowAttributes(display, window, &attrs) != 0) {
                *viewable = attrs.map_state == IsViewable;
            }
            return true;
        }
    }

    Window root = 0;
    Window parent = 0;
    Window* children = nullptr;
    unsigned int child_count = 0;
    if (XQueryTree(display, window, &root, &parent, &children, &child_count) == 0) {
        return false;
    }
    bool found = false;
    for (unsigned int i = 0; i < child_count && !found; ++i) {
        found = FindNamedWindow(display, children[i], title, viewable);
    }
    if (children != nullptr) {
        XFree(children);
    }
    return found;
}

bool LinuxWindowViewable(const std::string& title) {
    Display* display = XOpenDisplay(nullptr);
    if (display == nullptr) {
        return true;
    }
    bool viewable = false;
    const bool found = FindNamedWindow(display, DefaultRootWindow(display), title, &viewable);
    XCloseDisplay(display);
    return found && viewable;
}
#endif

bool WindowClosed(const std::string& window, bool* seen_visible) {
    if (cv::getWindowProperty(window, cv::WND_PROP_VISIBLE) < 1) {
        return *seen_visible;
    }
#ifdef MINDFUL_USE_X11
    // OpenCV's Qt backend can keep reporting a closed window as visible, and the
    // next imshow call does not bring that window back.
    if (LinuxWindowViewable(window)) {
        *seen_visible = true;
        return false;
    }
    return *seen_visible;
#else
    *seen_visible = true;
    return false;
#endif
}

bool WaitForGuiConsent() {
    const std::string window = "Mindful Moments";
    cv::namedWindow(window, cv::WINDOW_NORMAL);
    cv::resizeWindow(window, 1100, 760);
    bool seen_visible = false;
    while (!g_stop) {
        cv::imshow(window, mindful::RenderConsent());
        if (WindowClosed(window, &seen_visible)) {
            return false;
        }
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
    if (!std::getline(std::cin, answer) || g_stop) {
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
    bool seen_visible = false;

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
        if (WindowClosed(window, &seen_visible)) {
            running_loop = false;
            break;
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
            if (!start_in_progress.load()) {
                if (key == ' ') {
                    session.Stop();
                } else if (key == 'i' || key == 'I') {
                    std::string error;
                    const std::string prompt =
                        "Give a short wellness check-in for this meditation session. "
                        "Comment on breathing pace, pulse steadiness, and relaxation cues. "
                        "Do not diagnose or give medical advice.";
                    if (!session.RequestInsight(prompt, &error)) {
                        session.SetInsightText("Insight request failed: " + error);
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
    InstallSignalHandlers();

    std::vector<std::string> args;
    args.reserve(static_cast<size_t>(std::max(argc - 1, 0)));
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }
    const mindful::Options options = mindful::ParseArgs(args, std::getenv("SMARTSPECTRA_API_KEY"));
    if (!options.ok) {
        std::cerr << options.error << '\n';
        mindful::PrintHelp();
        return 1;
    }
    if (options.help) {
        mindful::PrintHelp();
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
        live.insight_text =
            "Breathing looks slower and steadier. This is a sample check-in with a long "
            "sentence so the panel can show wrapping and ASCII punctuation like quotes.";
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
        live.error_text = "Session stopped after a network error while measuring.";
        cv::imwrite(options.dump_ui + "/summary.png", mindful::RenderFrame(live));
        std::cout << "Wrote UI screens to " << options.dump_ui << '\n';
        return 0;
    }

    std::cout << "SmartSpectra SDK " << presage::smartspectra::SmartSpectra::version << '\n';

    if (options.api_key.empty()) {
        std::cerr << "Missing API key. Set SMARTSPECTRA_API_KEY.\n";
        mindful::PrintHelp();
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
