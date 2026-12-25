// main.js - Main process for Mindful Moments
// Meditation and breathing coach with SmartSpectra biofeedback

'use strict';

const { app, BrowserWindow, session } = require('electron');
const path = require('path');
const { bindSmartSpectraIpc } = require('@smartspectra/node-sdk/main');

let mainWindow = null;

function setNativeShimPath() {
    if (!app.isPackaged) return;
    const resourcesPath = process.resourcesPath;
    const shimDir = path.join(resourcesPath, 'smartspectra');
    process.env.SMARTSPECTRA_CAPI_PATH = shimDir;
}

function createWindow() {
    setNativeShimPath();

    mainWindow = new BrowserWindow({
        width: 1400,
        height: 900,
        minWidth: 1000,
        minHeight: 700,
        backgroundColor: '#0f1419',
        webPreferences: {
            preload: require.resolve('@smartspectra/node-sdk/preload'),
            contextIsolation: true,
            sandbox: true,
            nodeIntegration: false,
        },
        titleBarStyle: 'hiddenInset',
        show: false,
    });

    bindSmartSpectraIpc(mainWindow);

    mainWindow.loadFile('index.html');

    mainWindow.once('ready-to-show', () => {
        mainWindow.show();
    });

    mainWindow.on('closed', () => {
        mainWindow = null;
    });
}

app.whenReady().then(() => {
    session.defaultSession.setPermissionRequestHandler(
        (webContents, permission, callback, details) => {
            const url = (details && details.requestingUrl) || 
                       (webContents && webContents.getURL()) || '';
            
            if (permission === 'media' && url.startsWith('file://')) {
                console.log('[main] Granting camera permission for meditation session');
                callback(true);
            } else {
                callback(false);
            }
        }
    );

    createWindow();

    app.on('activate', () => {
        if (BrowserWindow.getAllWindows().length === 0) {
            createWindow();
        }
    });
});

app.on('window-all-closed', () => {
    if (process.platform !== 'darwin') {
        app.quit();
    }
});
