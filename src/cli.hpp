#pragma once

#include <string>
#include <vector>

namespace mindful {

struct Options {
    std::string api_key;
    std::string video_path;
    std::string dump_ui;
    bool headless = false;
    bool list_cameras = false;
    bool enable_telemetry = true;
    bool accept_consent = false;
    bool help = false;
    bool ok = true;
    std::string error;
};

Options ParseArgs(const std::vector<std::string>& args, const char* env_api_key);
void PrintHelp();

}  // namespace mindful
