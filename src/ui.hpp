#pragma once

#include <opencv2/core.hpp>

#include "app_state.hpp"

namespace mindful {

cv::Mat RenderFrame(const AppState& state, int width = 1400, int height = 860);
cv::Mat RenderConsent(int width = 1100, int height = 720);
cv::Mat RenderReady(const AppState& state, int width = 1100, int height = 640);

}  // namespace mindful
