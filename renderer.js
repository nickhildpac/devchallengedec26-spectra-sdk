// renderer.js - Mindful Moments Meditation App
// Real-time biofeedback using SmartSpectra SDK

'use strict';

const {
    SmartSpectraSDK,
    ProcessingStatus,
    ValidationCode,
    breathingMetrics,
    cardioMetrics,
    faceMetrics,
} = require('@smartspectra/node-sdk/renderer');

const { decodeMetrics } = require('@smartspectra/node-sdk/messages');
const { Chart } = require('chart.js/auto');

// ============================================================================
// CONFIGURATION
// ============================================================================

// Replace with your API key from https://physiology.presagetech.com/
const API_KEY = 'YOUR_API_KEY_HERE';

if (API_KEY === 'YOUR_API_KEY_HERE') {
    console.warn(
        '[Mindful Moments] API_KEY placeholder detected. ' +
        'Get your key from https://physiology.presagetech.com/ and update renderer.js'
    );
}

// Breathing exercise patterns (in seconds)
const BREATHING_PATTERNS = {
    guided: { inhale: 4, hold1: 0, exhale: 6, hold2: 0, name: 'Relaxing Breath' },
    box: { inhale: 4, hold1: 4, exhale: 4, hold2: 4, name: 'Box Breathing' },
    free: null,
};

// Expression emoji mapping
const EXPRESSION_MAP = {
    happiness: { emoji: '😊', label: 'Happy' },
    sadness: { emoji: '😢', label: 'Sad' },
    anger: { emoji: '😠', label: 'Tense' },
    fear: { emoji: '😰', label: 'Anxious' },
    surprise: { emoji: '😮', label: 'Surprised' },
    disgust: { emoji: '😒', label: 'Uncomfortable' },
    contempt: { emoji: '😏', label: 'Skeptical' },
    neutral: { emoji: '😐', label: 'Neutral' },
};

// ============================================================================
// DOM ELEMENTS
// ============================================================================

const $ = (id) => document.getElementById(id);

const els = {
    consentBanner: $('consent-banner'),
    btnConsent: $('btn-consent'),
    mainContent: $('main-content'),
    preview: $('preview'),
    validationHint: $('validation-hint'),
    expressionEmoji: $('expression-emoji'),
    expressionLabel: $('expression-label'),
    breathingCircle: $('breathing-circle'),
    breathingText: $('breathing-text'),
    breathingInstruction: $('breathing-instruction'),
    pulseValue: $('pulse-value'),
    breathingValue: $('breathing-value'),
    stressValue: $('stress-value'),
    rmssdValue: $('rmssd-value'),
    sdnnValue: $('sdnn-value'),
    meannnValue: $('meannn-value'),
    btnStart: $('btn-start'),
    btnStop: $('btn-stop'),
    btnInsight: $('btn-insight'),
    insightsContent: $('insights-content'),
    sessionSummary: $('session-summary'),
    summaryDuration: $('summary-duration'),
    summaryPulse: $('summary-pulse'),
    summaryBreathing: $('summary-breathing'),
    summaryStress: $('summary-stress'),
    errorBanner: $('error-banner'),
    errorCode: $('error-code'),
    errorMessage: $('error-message'),
    errorDismiss: $('error-dismiss'),
    timerDisplay: $('timer-display'),
    statusDot: $('status-dot'),
    statusText: $('status-text'),
};

// ============================================================================
// STATUS MAPPINGS
// ============================================================================

const STATUS_NAMES = Object.fromEntries(
    Object.entries(ProcessingStatus).map(([k, v]) => [v, k.replace(/^k/, '')])
);

const VALIDATION_NAMES = Object.fromEntries(
    Object.entries(ValidationCode).map(([k, v]) => [v, k.replace(/^k/, '')])
);

// ============================================================================
// CHART SETUP
// ============================================================================

function createChart(canvasId, color, yLabel) {
    const ctx = document.getElementById(canvasId).getContext('2d');
    return new Chart(ctx, {
        type: 'line',
        data: {
            datasets: [{
                data: [],
                borderColor: color,
                backgroundColor: color + '20',
                borderWidth: 2,
                pointRadius: 0,
                tension: 0.3,
                fill: true,
            }],
        },
        options: {
            animation: false,
            parsing: false,
            responsive: true,
            maintainAspectRatio: false,
            plugins: {
                legend: { display: false },
                tooltip: { enabled: false },
            },
            scales: {
                x: {
                    type: 'linear',
                    display: true,
                    title: { display: false },
                    ticks: { color: '#5a6a7a', maxTicksLimit: 6 },
                    grid: { color: '#2a3649' },
                },
                y: {
                    display: true,
                    title: { display: true, text: yLabel, color: '#5a6a7a' },
                    ticks: { color: '#5a6a7a' },
                    grid: { color: '#2a3649' },
                },
            },
        },
    });
}

const charts = {
    breathing: createChart('chart-breathing', '#81c784', 'Amplitude'),
    pulse: createChart('chart-pulse', '#ef5350', 'BPM'),
};

// ============================================================================
// STATE
// ============================================================================

let sdk = null;
let sessionStartTime = null;
let sessionTimerInterval = null;
let breathingInterval = null;
let breathingPhase = 'ready';
let currentMode = 'guided';

const accumulated = {
    breathingTrace: [],
    pulseRate: [],
    stressIndex: [],
};

const sessionStats = {
    pulseReadings: [],
    breathingReadings: [],
    stressReadings: [],
    initialStress: null,
    finalStress: null,
};

let timeOriginUs = null;

// ============================================================================
// UTILITY FUNCTIONS
// ============================================================================

function tsToNumber(ts) {
    if (ts == null) return 0;
    if (typeof ts === 'number') return ts;
    if (typeof ts === 'bigint') return Number(ts);
    if (typeof ts.toNumber === 'function') return ts.toNumber();
    return Number(ts);
}

function formatTime(seconds) {
    const mins = Math.floor(seconds / 60);
    const secs = Math.floor(seconds % 60);
    return `${mins.toString().padStart(2, '0')}:${secs.toString().padStart(2, '0')}`;
}

function average(arr) {
    if (arr.length === 0) return 0;
    return arr.reduce((a, b) => a + b, 0) / arr.length;
}

function clearAccumulated() {
    accumulated.breathingTrace.length = 0;
    accumulated.pulseRate.length = 0;
    accumulated.stressIndex.length = 0;
    timeOriginUs = null;
}

function clearSessionStats() {
    sessionStats.pulseReadings.length = 0;
    sessionStats.breathingReadings.length = 0;
    sessionStats.stressReadings.length = 0;
    sessionStats.initialStress = null;
    sessionStats.finalStress = null;
}

function clearCharts() {
    for (const chart of Object.values(charts)) {
        chart.data.datasets[0].data = [];
        chart.update('none');
    }
}

function resetUI() {
    els.pulseValue.textContent = '--';
    els.breathingValue.textContent = '--';
    els.stressValue.textContent = '--';
    els.rmssdValue.textContent = '--';
    els.sdnnValue.textContent = '--';
    els.meannnValue.textContent = '--';
    els.timerDisplay.textContent = '00:00';
    els.expressionEmoji.textContent = '😐';
    els.expressionLabel.textContent = 'Neutral';
    els.validationHint.textContent = 'Position your face in the frame';
    els.validationHint.className = 'validation-hint';
    els.insightsContent.innerHTML = '<p class="insights-placeholder">Start a session to receive personalized insights about your meditation practice.</p>';
    els.sessionSummary.style.display = 'none';
    clearCharts();
}

// ============================================================================
// BREATHING GUIDE
// ============================================================================

function startBreathingGuide() {
    const mode = document.querySelector('input[name="mode"]:checked').value;
    currentMode = mode;
    
    if (mode === 'free') {
        els.breathingText.textContent = 'Breathe';
        els.breathingInstruction.textContent = 'Follow your natural rhythm';
        els.breathingCircle.className = 'breathing-circle';
        return;
    }
    
    const pattern = BREATHING_PATTERNS[mode];
    els.breathingInstruction.textContent = pattern.name;
    
    let phase = 0;
    const phases = [];
    
    if (pattern.inhale > 0) phases.push({ name: 'Inhale', duration: pattern.inhale, class: 'inhale' });
    if (pattern.hold1 > 0) phases.push({ name: 'Hold', duration: pattern.hold1, class: 'hold' });
    if (pattern.exhale > 0) phases.push({ name: 'Exhale', duration: pattern.exhale, class: 'exhale' });
    if (pattern.hold2 > 0) phases.push({ name: 'Hold', duration: pattern.hold2, class: 'hold' });
    
    function nextPhase() {
        const current = phases[phase];
        els.breathingText.textContent = current.name;
        els.breathingCircle.className = `breathing-circle ${current.class}`;
        
        phase = (phase + 1) % phases.length;
    }
    
    nextPhase();
    
    let elapsed = 0;
    breathingInterval = setInterval(() => {
        elapsed++;
        const currentPhase = phases[(phase + phases.length - 1) % phases.length];
        if (elapsed >= currentPhase.duration) {
            elapsed = 0;
            nextPhase();
        }
    }, 1000);
}

function stopBreathingGuide() {
    if (breathingInterval) {
        clearInterval(breathingInterval);
        breathingInterval = null;
    }
    els.breathingText.textContent = 'Ready';
    els.breathingCircle.className = 'breathing-circle';
    els.breathingInstruction.textContent = 'Start a session to begin guided breathing';
}

// ============================================================================
// SESSION TIMER
// ============================================================================

function startSessionTimer() {
    sessionStartTime = Date.now();
    sessionTimerInterval = setInterval(() => {
        const elapsed = Math.floor((Date.now() - sessionStartTime) / 1000);
        els.timerDisplay.textContent = formatTime(elapsed);
    }, 1000);
}

function stopSessionTimer() {
    if (sessionTimerInterval) {
        clearInterval(sessionTimerInterval);
        sessionTimerInterval = null;
    }
}

function getSessionDuration() {
    if (!sessionStartTime) return 0;
    return Math.floor((Date.now() - sessionStartTime) / 1000);
}

// ============================================================================
// METRICS HANDLING
// ============================================================================

function appendAndRedraw(buffer, chart, newMeasurements, t0Us) {
    if (!newMeasurements || newMeasurements.length === 0) return;
    
    for (const m of newMeasurements) {
        buffer.push(m);
    }
    
    const points = buffer.map(m => ({
        x: (tsToNumber(m.timestamp) - t0Us) / 1_000_000,
        y: m.value
    }));
    
    chart.data.datasets[0].data = points;
    chart.update('none');
}

function handleMetrics(metrics) {
    const firstTs = (
        metrics.breathing?.upperTrace?.[0]?.timestamp ??
        metrics.cardio?.pulseRate?.[0]?.timestamp
    );
    
    if (timeOriginUs === null && firstTs != null) {
        timeOriginUs = tsToNumber(firstTs);
    }
    const t0 = timeOriginUs ?? 0;
    
    appendAndRedraw(accumulated.breathingTrace, charts.breathing, metrics.breathing?.upperTrace, t0);
    appendAndRedraw(accumulated.pulseRate, charts.pulse, metrics.cardio?.pulseRate, t0);
    
    // Update live values
    const lastBreathing = metrics.breathing?.rate?.slice(-1)[0];
    if (lastBreathing) {
        const br = lastBreathing.value.toFixed(0);
        els.breathingValue.textContent = br;
        sessionStats.breathingReadings.push(lastBreathing.value);
    }
    
    const lastPulse = metrics.cardio?.pulseRate?.slice(-1)[0];
    if (lastPulse) {
        const pr = lastPulse.value.toFixed(0);
        els.pulseValue.textContent = pr;
        sessionStats.pulseReadings.push(lastPulse.value);
    }
    
    // HRV metrics
    const hrv = metrics.cardio?.hrv;
    if (hrv) {
        const lastRmssd = hrv.rmssd?.slice(-1)[0];
        const lastSdnn = hrv.sdnn?.slice(-1)[0];
        const lastMeanNn = hrv.meanNn?.slice(-1)[0];
        const lastStress = hrv.baevskySi?.slice(-1)[0];
        
        if (lastRmssd) els.rmssdValue.textContent = lastRmssd.value.toFixed(1);
        if (lastSdnn) els.sdnnValue.textContent = lastSdnn.value.toFixed(1);
        if (lastMeanNn) els.meannnValue.textContent = lastMeanNn.value.toFixed(0);
        
        if (lastStress) {
            const stressVal = lastStress.value;
            els.stressValue.textContent = stressVal.toFixed(0);
            sessionStats.stressReadings.push(stressVal);
            
            if (sessionStats.initialStress === null) {
                sessionStats.initialStress = stressVal;
            }
            sessionStats.finalStress = stressVal;
        }
    }
    
    // Face analysis - expressions
    const face = metrics.face;
    if (face?.expressions && face.expressions.length > 0) {
        const expr = face.expressions[face.expressions.length - 1];
        if (expr.probabilities) {
            let maxProb = 0;
            let dominantExpr = 'neutral';
            
            for (const [emotion, prob] of Object.entries(expr.probabilities)) {
                if (prob > maxProb) {
                    maxProb = prob;
                    dominantExpr = emotion;
                }
            }
            
            const mapping = EXPRESSION_MAP[dominantExpr] || EXPRESSION_MAP.neutral;
            els.expressionEmoji.textContent = mapping.emoji;
            els.expressionLabel.textContent = mapping.label;
        }
    }
}

// ============================================================================
// SDK SETUP
// ============================================================================

function buildSdk() {
    sdk = new SmartSpectraSDK({
        apiKey: API_KEY,
        requestedMetrics: [...breathingMetrics, ...cardioMetrics, ...faceMetrics],
        enableAccumulatedOutput: false,
    });
    
    sdk.on('processingStatus', (status) => {
        const label = STATUS_NAMES[status] || `Status(${status})`;
        console.log(`[Mindful Moments] processingStatus: ${label}`);
        
        els.statusText.textContent = label;
        
        if (status === ProcessingStatus.kRunning) {
            els.statusDot.className = 'status-dot running';
            els.btnStart.disabled = true;
            els.btnStop.disabled = false;
            els.btnInsight.disabled = false;
        } else if (status === ProcessingStatus.kIdle || status === ProcessingStatus.kUninitialized) {
            els.statusDot.className = 'status-dot ready';
            els.btnStart.disabled = false;
            els.btnStop.disabled = true;
        } else if (status === ProcessingStatus.kError) {
            els.statusDot.className = 'status-dot error';
            els.btnStart.disabled = true;
            els.btnStop.disabled = true;
        } else {
            els.statusDot.className = 'status-dot';
        }
    });
    
    sdk.on('validationStatus', (code, timestampUs, hint) => {
        const name = VALIDATION_NAMES[code] || `Code(${code})`;
        console.log(`[Mindful Moments] validation: ${name} - ${hint || ''}`);
        
        els.validationHint.textContent = hint || name;
        
        if (code === ValidationCode.kOk) {
            els.validationHint.className = 'validation-hint hint-ok';
        } else if (code === ValidationCode.kCameraTuning) {
            els.validationHint.className = 'validation-hint hint-warn';
        } else {
            els.validationHint.className = 'validation-hint hint-err';
        }
    });
    
    sdk.on('metrics', (buf, timestampUs) => {
        try {
            const decoded = decodeMetrics(buf);
            handleMetrics(decoded);
        } catch (e) {
            console.error('[Mindful Moments] Failed to decode metrics:', e);
        }
    });
    
    sdk.on('insight', (insight) => {
        console.log('[Mindful Moments] Received insight:', insight);
        
        if (insight.error) {
            els.insightsContent.innerHTML = `<p class="insight-message" style="color: #ef5350;">Unable to generate insight: ${insight.error}</p>`;
        } else if (insight.analysis) {
            els.insightsContent.innerHTML = `<p class="insight-message">${insight.analysis}</p>`;
        }
    });
    
    sdk.on('error', (code, message, retryable) => {
        console.error(`[Mindful Moments] Error: ${code} - ${message}`);
        els.errorBanner.hidden = false;
        els.errorCode.textContent = code;
        els.errorMessage.textContent = retryable ? `${message} (retryable)` : message;
    });
    
    sdk.on('streamAvailable', (stream) => {
        els.preview.srcObject = stream;
        els.preview.play().catch(() => {});
    });
}

// ============================================================================
// SESSION CONTROLS
// ============================================================================

async function startSession() {
    console.log('[Mindful Moments] Starting meditation session...');
    
    els.btnStart.disabled = true;
    els.errorBanner.hidden = true;
    els.sessionSummary.style.display = 'none';
    
    clearAccumulated();
    clearSessionStats();
    resetUI();
    
    try {
        if (!sdk) buildSdk();
        await sdk.start();
        startSessionTimer();
        startBreathingGuide();
    } catch (err) {
        console.error('[Mindful Moments] Failed to start:', err);
        els.errorBanner.hidden = false;
        els.errorCode.textContent = err.code ?? 'ERROR';
        els.errorMessage.textContent = err.message;
        els.btnStart.disabled = false;
    }
}

async function stopSession() {
    console.log('[Mindful Moments] Ending meditation session...');
    
    els.btnStop.disabled = true;
    els.btnInsight.disabled = true;
    
    stopSessionTimer();
    stopBreathingGuide();
    
    try {
        if (sdk) await sdk.stop();
    } catch (err) {
        console.error('[Mindful Moments] Error stopping:', err);
    }
    
    els.preview.srcObject = null;
    
    if (sdk) {
        try { sdk.destroy(); } catch {}
        sdk = null;
    }
    
    showSessionSummary();
    els.btnStart.disabled = false;
}

function showSessionSummary() {
    const duration = getSessionDuration();
    els.summaryDuration.textContent = formatTime(duration);
    
    if (sessionStats.pulseReadings.length > 0) {
        els.summaryPulse.textContent = `${average(sessionStats.pulseReadings).toFixed(0)} BPM`;
    } else {
        els.summaryPulse.textContent = '--';
    }
    
    if (sessionStats.breathingReadings.length > 0) {
        els.summaryBreathing.textContent = `${average(sessionStats.breathingReadings).toFixed(0)} /min`;
    } else {
        els.summaryBreathing.textContent = '--';
    }
    
    if (sessionStats.initialStress !== null && sessionStats.finalStress !== null) {
        const reduction = sessionStats.initialStress - sessionStats.finalStress;
        const percent = ((reduction / sessionStats.initialStress) * 100).toFixed(0);
        if (reduction > 0) {
            els.summaryStress.textContent = `↓ ${percent}%`;
            els.summaryStress.style.color = '#81c784';
        } else if (reduction < 0) {
            els.summaryStress.textContent = `↑ ${Math.abs(percent)}%`;
            els.summaryStress.style.color = '#ffb74d';
        } else {
            els.summaryStress.textContent = 'No change';
            els.summaryStress.style.color = '';
        }
    } else {
        els.summaryStress.textContent = '--';
    }
    
    els.sessionSummary.style.display = 'block';
}

async function requestInsight() {
    if (!sdk) return;
    
    els.insightsContent.innerHTML = '<p class="insight-message loading">Analyzing your meditation session...</p>';
    
    try {
        const duration = getSessionDuration();
        const prompt = `I've been meditating for ${formatTime(duration)} using ${currentMode === 'box' ? 'box breathing' : currentMode === 'guided' ? 'relaxing breath (4-6)' : 'free meditation'}. How is my session going? Any tips for deeper relaxation?`;
        
        await sdk.requestInsight(prompt);
    } catch (err) {
        console.error('[Mindful Moments] Failed to request insight:', err);
        els.insightsContent.innerHTML = `<p class="insight-message" style="color: #ef5350;">Failed to request insight: ${err.message}</p>`;
    }
}

// ============================================================================
// EVENT LISTENERS
// ============================================================================

els.btnConsent.addEventListener('click', () => {
    els.consentBanner.style.display = 'none';
    els.mainContent.style.display = 'block';
});

els.btnStart.addEventListener('click', startSession);
els.btnStop.addEventListener('click', stopSession);
els.btnInsight.addEventListener('click', requestInsight);

els.errorDismiss.addEventListener('click', () => {
    els.errorBanner.hidden = true;
});

window.addEventListener('beforeunload', () => {
    if (sdk) {
        try { sdk.destroy(); } catch {}
    }
});

// ============================================================================
// INITIALIZATION
// ============================================================================

console.log('[Mindful Moments] Renderer initialized. Waiting for user consent...');
