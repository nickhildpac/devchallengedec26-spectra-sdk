#pragma once

#include <smartspectra/messages/metrics.pb.h>

#include "app_state.hpp"

namespace mindful {

void ApplyMetricsToState(AppState& state, const presage::smartspectra::Metrics& metrics);
void ResetSessionState(AppState& state);

}  // namespace mindful
