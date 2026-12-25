# Mindful Moments 🧘

A meditation and breathing coach with real-time biofeedback powered by the [SmartSpectra SDK](https://github.com/Presage-Security/SmartSpectra). Get personalized guidance based on your physiological signals - no wearables required, just your camera.

![Mindful Moments Screenshot](assets/screenshot.png)

## Features

### Real-Time Biofeedback
- **Breathing Waveform Visualization** - See your breathing patterns in real-time and sync with guided exercises
- **Heart Rate Monitoring** - Track your pulse rate throughout your meditation session
- **HRV Metrics** - Monitor RMSSD, SDNN, Mean NN, and Baevsky Stress Index to gauge relaxation progress
- **Facial Expression Detection** - The app recognizes your emotional state to help track your meditation journey

### Guided Breathing Exercises
- **Relaxing Breath (4-6)** - Inhale for 4 seconds, exhale for 6 seconds - proven to activate the parasympathetic nervous system
- **Box Breathing (4-4-4-4)** - Used by Navy SEALs for stress management
- **Free Meditation** - Follow your natural rhythm while monitoring your vitals

### AI-Powered Insights
- Request personalized insights during your session
- Get natural language analysis of your physiological metrics
- Receive tips for deeper relaxation based on your current state

### Session Summaries
- Track session duration
- View average pulse and breathing rates
- See your stress reduction percentage from start to finish

## Demo Video

[Watch the demo video on YouTube](https://youtube.com/your-demo-link)

## Screenshots

### Main Interface
The three-panel layout shows your camera feed with breathing guide, vital metrics with live charts, and session controls.

### Guided Breathing
The animated breathing circle expands and contracts to guide your breath, with real-time feedback from your actual breathing waveform.

### Session Summary
After each session, see your progress including stress reduction metrics.

## Installation

### Prerequisites

| Requirement | Notes |
|-------------|-------|
| Node.js | v20 or higher (v24 LTS recommended) |
| npm | v10 or higher |
| SmartSpectra API Key | Get one free at [physiology.presagetech.com](https://physiology.presagetech.com/) |

### Quick Start

1. **Clone the repository**
   ```bash
   git clone https://github.com/YOUR_USERNAME/mindful-moments.git
   cd mindful-moments
   ```

2. **Install dependencies**
   ```bash
   npm install
   ```
   > Note: This downloads the SmartSpectra native runtime for all supported platforms (~500MB). Only your platform's runtime is loaded at runtime.

3. **Add your API key**
   
   Open `renderer.js` and replace the placeholder:
   ```javascript
   const API_KEY = 'YOUR_API_KEY_HERE';  // Replace with your actual key
   ```

4. **Run the app**
   ```bash
   npm start
   ```

### VS Code Users
If using VS Code's integrated terminal, you may need to run:
```bash
env -u ELECTRON_RUN_AS_NODE npm start
```

## Building for Distribution

### macOS
```bash
npm run dist:mac
```
Output: `dist/Mindful Moments-*.dmg`

### Windows
```bash
npm run dist:win
```
Output: `dist/*.exe`

### Linux
```bash
npm run dist:linux
```
Output: `dist/*.AppImage` (requires Ubuntu 22.04+ or equivalent glibc 2.35+)

## How It Works

Mindful Moments uses the SmartSpectra SDK to extract physiological signals from your camera feed:

1. **Video Capture** - Your webcam captures video of your face and upper body
2. **On-Device Processing** - The SmartSpectra SDK analyzes subtle color changes in your skin and chest movements
3. **Signal Extraction** - Pulse rate, breathing patterns, and facial expressions are computed locally
4. **Biofeedback Display** - Real-time visualization helps you sync with breathing exercises
5. **AI Insights** (Optional) - Numeric metrics can be sent to an LLM for natural language analysis

### Presage Signals Used

| Signal | Use in App |
|--------|-----------|
| **Breathing Rate** | Guides breathing exercises, tracks progress |
| **Breathing Waveform** | Real-time biofeedback visualization |
| **Pulse Rate** | Monitors cardiovascular response to meditation |
| **HRV (RMSSD, SDNN, Mean NN)** | Tracks parasympathetic activation |
| **Baevsky Stress Index** | Measures stress reduction over session |
| **Facial Expressions** | Detects emotional state changes |

## Consent and Data Handling

### What Data is Collected

**Processed Locally (never leaves your device):**
- Raw video frames from your camera
- Computed physiological signals (pulse, breathing, HRV)
- Facial landmark coordinates
- Session statistics

**SDK Telemetry (sent to Presage, opt-out available):**
- Session performance summaries (no raw video or vitals values)
- Device readiness diagnostic reports
- SDK version and platform information
- See [SmartSpectra Telemetry & Privacy](https://github.com/Presage-Security/SmartSpectra/blob/main/docs/telemetry-and-privacy.md) for full details

**LLM Insights (optional, user-initiated):**
- When you click "Ask for Insight", numeric metrics (not video) are sent to Presage's analytics gateway
- The gateway forwards metrics to an LLM for natural language analysis
- No raw video or images are ever transmitted

### How to Disable Telemetry

To disable SDK telemetry, modify `renderer.js`:
```javascript
sdk = new SmartSpectraSDK({
    apiKey: API_KEY,
    requestedMetrics: [...],
    enableTelemetry: false,  // Add this line
});
```

### Data Storage and Retention

- **Local Storage**: Session data is kept only in memory and cleared when you close the app
- **No Cloud Storage**: This app does not store any data to cloud services
- **No Account Required**: The app works offline (except for LLM Insights)
- **SDK Telemetry Retention**: Governed by [Presage's Privacy Policy](https://api.physiology.presagetech.com/privacypolicy)

### Camera Permission

- The app requests camera permission on first launch
- On macOS, the system shows a permission dialog
- Permission can be revoked at any time in System Settings
- The app displays a consent banner explaining data usage before accessing the camera

### Important Disclaimers

> **This app is for general wellness and informational purposes only.**
> 
> - The measurements are NOT medical devices and have NOT been cleared by the FDA
> - Do NOT use this app for medical diagnosis or treatment decisions
> - The app does NOT make health claims or diagnoses
> - LLM Insights are AI-generated and may be inaccurate - always consult healthcare professionals for medical advice
> - This app does NOT perform covert or non-consensual monitoring

## Technical Architecture

```
┌─────────────────────────────────────────────────────────┐
│                    Electron App                          │
├──────────────────┬──────────────────┬───────────────────┤
│   Main Process   │     Preload      │  Renderer Process │
│                  │                  │                   │
│  - Window mgmt   │  - IPC bridge    │  - UI/Charts      │
│  - Permissions   │  - Security      │  - SDK control    │
│  - SDK binding   │                  │  - Biofeedback    │
└────────┬─────────┴────────┬─────────┴─────────┬─────────┘
         │                  │                   │
         └──────────────────┴───────────────────┘
                            │
              ┌─────────────▼─────────────┐
              │   @smartspectra/node-sdk  │
              │                           │
              │  - Video frame processing │
              │  - Vitals extraction      │
              │  - Face analysis          │
              │  - LLM Insights           │
              └───────────────────────────┘
```

## Project Structure

```
mindful-moments/
├── main.js           # Electron main process
├── renderer.js       # Renderer logic & SDK integration
├── index.html        # UI structure
├── styles.css        # Styling
├── package.json      # Dependencies & build config
├── build/
│   └── entitlements.mac.plist  # macOS permissions
├── dist/             # Build output
└── assets/           # Screenshots & media
```

## Troubleshooting

| Issue | Solution |
|-------|----------|
| App exits immediately | Run with `env -u ELECTRON_RUN_AS_NODE npm start` |
| "Authentication failed" | Check your API key in `renderer.js` |
| Camera not working | Grant camera permission in system settings |
| No HRV metrics | Wait 60 seconds - HRV requires a full analysis window |
| Charts empty | Ensure your face and upper chest are visible |

## Contributing

Contributions are welcome! Please feel free to submit a Pull Request.

## License

MIT License - see [LICENSE](LICENSE) file for details.

## Acknowledgments

- [SmartSpectra SDK](https://github.com/Presage-Security/SmartSpectra) by Presage Technologies
- Built for the [DEV Presage Challenge](https://dev.to/challenges/presage)

---

**Built with ❤️ for the #presagechallenge**
