#!/usr/bin/env bash
# Run the signed macOS app. Asks for the API key without echoing or saving it.
set -euo pipefail
cd "$(dirname "$0")/.."

app="build-macos/Release/mindful_moments.app/Contents/MacOS/mindful_moments"
[[ -x "$app" ]] || { echo "Build it first: scripts/build-macos.sh" >&2; exit 1; }
if [[ -z "${SMARTSPECTRA_API_KEY:-}" ]]; then
  read -rsp "Presage API key: " SMARTSPECTRA_API_KEY
  echo
fi
export SMARTSPECTRA_API_KEY
exec "$app" "$@"
