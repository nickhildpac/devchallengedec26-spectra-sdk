#pragma once

#include <string>
#include <vector>

#include <opencv2/core.hpp>

#include "app_state.hpp"

namespace mindful {

std::string ToDisplayText(const std::string& text);
std::vector<std::string> WrapLines(const std::string& text, int max_chars, int max_lines,
                                   bool* truncated = nullptr);

cv::Mat RenderFrame(const AppState& state, int width = 1400, int height = 860);
cv::Mat RenderConsent(int width = 1100, int height = 760);
cv::Mat RenderReady(const AppState& state, int width = 1100, int height = 640);

}  // namespace mindful
