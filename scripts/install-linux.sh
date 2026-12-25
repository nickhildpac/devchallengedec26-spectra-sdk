#!/usr/bin/env bash
# Install the SmartSpectra C++ SDK and build tools on Ubuntu 24.04 / Mint 22.
set -euo pipefail

codename="$(. /etc/os-release && echo "${UBUNTU_CODENAME:-}")"
if [[ "$codename" != "noble" ]]; then
  echo "This helper targets Ubuntu 24.04 / Mint 22 (Ubuntu codename noble)."
  echo "Detected UBUNTU_CODENAME='${codename:-unknown}'."
  echo "See https://github.com/Presage-Security/SmartSpectra/blob/main/cpp/docs/linux/index.md"
  exit 1
fi

sudo apt-get update
sudo apt-get install -y cmake curl gpg pkg-config g++ libopencv-dev libx11-dev

sudo install -d -m 0755 /etc/apt/keyrings
curl -fsSL https://packages.presagetech.com/KEY.gpg \
  | sudo gpg --dearmor --yes -o /etc/apt/keyrings/presage-archive-keyring.gpg
sudo chmod 644 /etc/apt/keyrings/presage-archive-keyring.gpg

echo "deb [signed-by=/etc/apt/keyrings/presage-archive-keyring.gpg] https://packages.presagetech.com/apt/ubuntu noble main" \
  | sudo tee /etc/apt/sources.list.d/presage-technologies.list

sudo apt-get update
sudo apt-get install -y libsmartspectra-dev

pkg-config --modversion SmartSpectra
echo "SDK installed. Build with: cmake -S . -B build && cmake --build build"
