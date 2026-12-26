#!/usr/bin/env bash
# Build and sign build-macos/Release/mindful_moments.app.
# Usage: scripts/build-macos.sh [TEAM_ID]
set -euo pipefail
cd "$(dirname "$0")/.."

team="${1:-${DEVELOPMENT_TEAM:-}}"
if [[ -z "$team" ]]; then
  # The team ID is the certificate's OU, not the ID in the identity's name.
  team="$(security find-certificate -c "Apple Development" -p 2>/dev/null \
    | openssl x509 -noout -subject -nameopt multiline 2>/dev/null \
    | sed -n 's/^ *organizationalUnitName *= //p' | head -1 || true)"
fi
if [[ -z "$team" ]]; then
  echo "No Apple Development team found. In Xcode > Settings > Accounts," >&2
  echo "add your Apple ID, then add an Apple Development certificate under Manage" >&2
  echo "Certificates. Or pass your team ID: scripts/build-macos.sh TEAM_ID" >&2
  exit 1
fi
bundle_id="${MINDFUL_BUNDLE_ID:-dev.mindful-moments.$(tr '[:upper:]' '[:lower:]' <<<"$team")}"

cmake -S . -B build-macos -G Xcode -DCMAKE_XCODE_GENERATE_SCHEME=ON \
  -DCMAKE_PREFIX_PATH="$(brew --prefix)" \
  -DMINDFUL_TEAM_ID="$team" -DMINDFUL_BUNDLE_ID="$bundle_id"
# Creates the provisioning profile, which registers this Mac with the team.
xcodebuild -project build-macos/MindfulMoments.xcodeproj -scheme mindful_moments \
  -configuration Release -destination "platform=macOS,arch=arm64" \
  -allowProvisioningUpdates -allowProvisioningDeviceRegistration build
codesign --verify --verbose build-macos/Release/mindful_moments.app
echo "Built build-macos/Release/mindful_moments.app. Start it with scripts/run-macos.sh"
