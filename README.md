# Mindful Moments (C++)

A native C++ meditation and breathing coach with real-time camera biofeedback from the [SmartSpectra SDK](https://github.com/Presage-Security/SmartSpectra). Built for the DEV `#presagechallenge`.

The app opens the camera only after you consent, then shows live Presage signals while you follow a guided breath, box breath, or free meditation.

## Live Presage signals

| Signal | How the app uses it |
| --- | --- |
| Breathing rate and chest waveform | Guides the session and draws a live breathing trace |
| Pulse rate | Shows cardiovascular response during the session |
| HRV (RMSSD, SDNN, Mean NN) | Tracks variability after the 60-second window fills |
| Baevsky index | Relative relaxation cue from the first stable reading to the last |
| Facial expressions, blink, talk | Shows the current expression and whether talking may affect breathing estimates |
| LLM Insights | Natural-language check-ins from buffered numeric vitals |

These metrics are for general wellness only. They are not FDA-cleared and must not be used for diagnosis, treatment, or medical decisions.

## Demo

Record a short screen capture that shows:

1. The consent screen
2. The camera preview starting after you press `Y`
3. Live pulse, breathing, HRV, and expression values changing
4. The breathing waveform and pulse trend

Judges need to see SmartSpectra integration and at least one live Presage signal in both the public repository and the demo video.

## Requirements

- CMake 3.22.1+
- C++20 compiler
- OpenCV development package
- X11 development headers on Linux (`libx11-dev`), used to detect when the window is closed
- SmartSpectra C++ SDK 3.5+
- A Presage API key from [physiology.presagetech.com](https://physiology.presagetech.com/auth/login)
- A webcam, or a well-lit face video for `--video`

Linux desktop inference uses Vulkan. The SDK package installs the loader; the machine still needs a working Vulkan driver.

### Ubuntu 24.04 / Mint 22

```bash
./scripts/install-linux.sh
```

Or follow the official [Ubuntu 24.04 guide](https://github.com/Presage-Security/SmartSpectra/blob/main/cpp/docs/linux/ubuntu-24-04.md), then:

```bash
sudo apt install libopencv-dev
```

### macOS (Apple Silicon)

Install [Xcode](https://apps.apple.com/app/xcode/id497799835), open it once, and add your Apple ID under Xcode > Settings > Accounts. Select your team there and use Manage Certificates to add an Apple Development certificate. Then:

```bash
brew tap presage/smartspectra https://github.com/Presage-Security/homebrew-smartspectra
brew trust --formula presage/smartspectra/smartspectra
brew install presage/smartspectra/smartspectra opencv cmake
./scripts/build-macos.sh
./scripts/run-macos.sh
```

The SDK stores a device key in the Keychain, so sessions only start from an app signed with an Apple Development identity and a provisioning profile. `build-macos.sh` builds and signs that app. If it cannot find your team, pass the team ID as an argument. `run-macos.sh` asks for the API key without saving it and accepts the options listed under [Run](#run).

A plain CMake build works for the unit checks, but its unsigned binary cannot run a session. See the [macOS quickstart](https://github.com/Presage-Security/SmartSpectra/blob/main/cpp/docs/macos.md) for background.

### Windows

Install the SmartSpectra ZIP from the SDK docs and point CMake at it with `-DCMAKE_PREFIX_PATH`.

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

The binary is `build/mindful_moments`. Unit checks that do not need a camera live in `build/mindful_tests`.

## Run

```bash
export SMARTSPECTRA_API_KEY="YOUR_API_KEY"
./build/mindful_moments
```

Prefer the environment variable so the key is not written into shell history or process listings.

Useful options:

```bash
./build/mindful_moments --list-cameras
./build/mindful_moments --disable-telemetry
./build/mindful_moments --video=/path/to/face.mp4
./build/mindful_moments --headless --accept-consent
```

`--accept-consent` is rejected unless `--headless` is also set.

### Controls

| Key | Action |
| --- | --- |
| `Y` | Accept camera consent |
| `N` / `Q` | Decline consent or quit |
| `1` / `2` / `3` | Relaxing breath, box breathing, or free meditation |
| `Space` | Start or end a session |
| `I` | Request an extra LLM Insight |
| `Q` or `Esc` | Quit |

Sit still, keep your face and upper chest visible, and use even lighting. Pulse rate usually appears after about 12 seconds. Breathing rate needs about 30 seconds. HRV needs about 60 seconds. Session summaries use only readings the SDK marks stable.

## Project layout

```
src/main.cpp       CLI, consent, and the session loop
src/cli.cpp        Argument parsing
src/session.cpp    SmartSpectra C++ SDK integration
src/metrics.cpp    Metric and insight application to session state
src/ui.cpp         OpenCV dashboard
src/breathing.cpp  Guided breathing cues
tests/test_main.cpp Camera-free checks for CLI, cues, wrapping, and metrics
CMakeLists.txt     Links SmartSpectra::SDK and OpenCV
```

The integration requests `BreathingMetrics()`, `CardioMetrics()`, and `FaceMetrics()`, then reads pulse, breathing, HRV, and expressions from `SetOnMetrics`. Preview frames come from `SetOnVideoOutput`. Insights, both automatic and on-demand, arrive through `SetOnInsight`.

## Consent and Data Handling

### Camera consent

The camera does not start until you accept the on-screen consent prompt (`Y`) or, in headless mode, type `YES` / pass `--headless --accept-consent`. Declining exits without opening the camera. Closing the consent window also declines.

### What stays on the device

- Raw camera frames
- Facial expression labels shown in the UI
- Session averages held in memory for the summary screen

The app does not write video, vitals, or session history to disk. Closing the app discards in-memory session data.

The SDK may cache device-key material under `~/.cache/mindful-moments` because C++ apps must call `Preconfigure()` before requesting cardio metrics that use encrypted models.

### What leaves the device

**LLM Insights** run during every live session. The SDK automatically sends buffered pulse, HRV, and breathing numbers to Presage when those signals stabilize, and again about every 60 seconds. Pressing `I` requests an extra check-in and also sends those buffered numbers plus the prompt. Raw video and face images are not sent. The published SDK docs do not describe a switch that turns the automatic uploads off. Insights can be wrong; treat them as general wellness comments. See [LLM Insights](https://github.com/Presage-Security/SmartSpectra/blob/main/docs/llm-insights/index.md).

**SDK telemetry** is on by default. It sends session summaries and device-readiness diagnostics to Presage. Reports can include platform context and free-text diagnostics, and authenticated requests can be correlated with an account or device. Telemetry does not include raw video or measured vitals. Disable it with `--disable-telemetry`, which sets `enable_telemetry = false`. Details: [SDK Telemetry & Privacy](https://github.com/Presage-Security/SmartSpectra/blob/main/docs/telemetry-and-privacy.md).

### Retention and deletion

- App session data: deleted when the process exits
- SDK cache: remove `~/.cache/mindful-moments` to delete local SDK cache files
- Telemetry and insight retention: governed by [Presage's privacy policy](https://api.physiology.presagetech.com/privacypolicy)

### Not allowed uses

This project does not diagnose, treat, or make medical decisions. It does not run hidden or non-consensual monitoring.

## Troubleshooting

| Symptom | What to try |
| --- | --- |
| CMake cannot find SmartSpectra | Confirm `pkg-config --modversion SmartSpectra` and that the SDK installed under `/usr/local` |
| Authentication failed | Check the API key and network access |
| Linux keyring prompt on first start | Unlock or create the login keyring so the SDK can store its device key |
| No camera | Run `--list-cameras`, or pass `--video` |
| Empty HRV values | Wait for the 60-second HRV window and a stable reading |
| Talking disrupts breathing | Stay quiet during guided breathing |

## License

Apache License 2.0. See [LICENSE](LICENSE). This matches the license already on the default branch.

SmartSpectra is provided by Presage Technologies under its own license.
