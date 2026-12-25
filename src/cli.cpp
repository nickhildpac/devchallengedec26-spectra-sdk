#include "cli.hpp"

#include <iostream>

namespace mindful {
namespace {

bool StartsWith(const std::string& value, const std::string& prefix) {
    return value.rfind(prefix, 0) == 0;
}

Options Fail(Options options, std::string message) {
    options.ok = false;
    options.error = std::move(message);
    options.help = true;
    return options;
}

}  // namespace

void PrintHelp() {
    std::cout
        << "Mindful Moments — C++ meditation coach using SmartSpectra\n\n"
        << "Usage:\n"
        << "  SMARTSPECTRA_API_KEY=KEY mindful_moments [options]\n\n"
        << "Options:\n"
        << "  --api-key=KEY           Presage Physiology API key (prefer the environment variable)\n"
        << "  --video=PATH            Replay a video file instead of the camera\n"
        << "  --headless              Run without an OpenCV window\n"
        << "  --list-cameras          Print discovered cameras and exit\n"
        << "  --disable-telemetry     Opt out of SmartSpectra SDK telemetry\n"
        << "  --accept-consent        Skip the consent prompt; requires --headless\n"
        << "  --dump-ui=DIR           Write consent/ready/session screens to DIR and exit\n"
        << "  --help                  Show this help\n";
}

Options ParseArgs(const std::vector<std::string>& args, const char* env_api_key) {
    Options options;
    if (env_api_key != nullptr && env_api_key[0] != '\0') {
        options.api_key = env_api_key;
    }

    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];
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
        } else if (arg == "--api-key") {
            if (i + 1 >= args.size()) {
                return Fail(options, "Missing value for --api-key");
            }
            options.api_key = args[++i];
        } else if (arg == "--video") {
            if (i + 1 >= args.size()) {
                return Fail(options, "Missing value for --video");
            }
            options.video_path = args[++i];
        } else if (!StartsWith(arg, "-")) {
            options.api_key = arg;
        } else {
            return Fail(options, "Unknown argument: " + arg);
        }
    }

    if (options.accept_consent && !options.headless) {
        return Fail(options, "--accept-consent requires --headless");
    }
    return options;
}

}  // namespace mindful
