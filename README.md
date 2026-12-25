# Mindful Moments (C++)

A native C++ meditation and breathing coach with real-time camera biofeedback from the [SmartSpectra SDK](https://github.com/Presage-Security/SmartSpectra). Built for the DEV `#presagechallenge`.

The app opens the camera only after you consent, then shows live Presage signals while you follow a guided breath, box breath, or free meditation.

## Live Presage signals

| Signal | How the app uses it |
| --- | --- |
| Breathing rate and chest waveform | Guides the session and draws a live breathing trace |
| Pulse rate | Shows cardiovascular response during the session |
| HRV (RMSSD, SDNN, Mean NN) | Tracks variability after the 60-second window fills |
| Baevsky index | Relative relaxation cue from start to finish of a session |
| Facial expressions, blink, talk | Shows the current expression and whether talking may affect breathing estimates |
| LLM Insights | Optional natural-language check-in from buffered numeric vitals |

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

```bash
brew install smartspectra opencv cmake
```

See the [macOS quickstart](https://github.com/Presage-Security/SmartSpectra/blob/main/cpp/docs/macos.md) for signing notes. The SDK stores a device key in the Keychain.

### Windows

Install the SmartSpectra ZIP from the SDK docs and point CMake at it with `-DCMAKE_PREFIX_PATH`.

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

The binary is `build/mindful_moments`.

## Run

```bash
export SMARTSPECTRA_API_KEY="YOUR_API_KEY"
./build/mindful_moments
```

Useful options:

```bash
./build/mindful_moments --list-cameras
./build/mindful_moments --api-key=YOUR_API_KEY --disable-telemetry
./build/mindful_moments --api-key=YOUR_API_KEY --video=/path/to/face.mp4
./build/mindful_moments --api-key=YOUR_API_KEY --headless --accept-consent
```

### Controls

| Key | Action |
| --- | --- |
| `Y` | Accept camera consent |
| `N` / `Q` | Decline consent or quit |
| `1` / `2` / `3` | Relaxing breath, box breathing, or free meditation |
| `Space` | Start or end a session |
| `I` | Request an LLM Insight |
| `Q` or `Esc` | Quit |

Sit still, keep your face and upper chest visible, and use even lighting. Pulse rate usually appears after about 12 seconds. Breathing rate needs about 30 seconds. HRV needs about 60 seconds.

## Project layout

```
src/main.cpp       CLI, consent, and the session loop
src/session.cpp    SmartSpectra C++ SDK integration
src/ui.cpp         OpenCV dashboard
CMakeLists.txt     Links SmartSpectra::SDK and OpenCV
```

The integration requests `BreathingMetrics()`, `CardioMetrics()`, and `FaceMetrics()`, then reads pulse, breathing, HRV, and expressions from `SetOnMetrics`. Preview frames come from `SetOnVideoOutput`. Insights use `RequestInsight` and `SetOnInsight`.

## Consent and Data Handling

### Camera consent

The camera does not start until you accept the on-screen consent prompt (`Y`) or, in headless mode, type `YES` / pass `--accept-consent`. Declining exits without opening the camera.

### What stays on the device

- Raw camera frames
- Derived pulse, breathing, HRV, and expression values shown in the UI
- Session averages held in memory for the summary screen

The app does not write video, vitals, or session history to disk. Closing the app discards in-memory session data.

The SDK may cache device-key material under `~/.cache/mindful-moments` because C++ apps must call `Preconfigure()` before requesting cardio metrics that use encrypted models.

### Optional sharing

**LLM Insights** are off until you press `I`. When requested, the SDK sends buffered numeric metrics (pulse rate, HRV, breathing rate) and the prompt to Presage, which forwards them to a language model. Raw video and face images are not sent. Insights can be wrong; treat them as general wellness comments.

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
| Empty HRV values | Wait for the 60-second HRV window |
| Talking disrupts breathing | Stay quiet during guided breathing |

## License

MIT. See [LICENSE](LICENSE).

SmartSpectra is provided by Presage Technologies under its own license.
