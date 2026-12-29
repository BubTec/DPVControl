// Variables
const UPDATE_INTERVAL_MS = 10000; // Status and live chart refresh
const LIVE_DATA_POINTS = 500;     // RAM buffer points requested for the live session
let charts = {};
let allDataPoints = [];
let sessionMetadata = null; // Session metadata (real duration, total datapoints, ...)
let availableSessions = [];
let selectedSession = null;
let autoZoomEnabled = true; // Auto-zoom to recent data for live sessions
let chartUserZoomed = false; // User zoomed or panned; periodic updates keep the view
let lastStatus = null;      // Latest /api/status reply
let motorIsRunning = false; // Motor state as reported by the device
let lampLevelNow = 0;       // Lamp level as reported by the device
const REMOTE_KEEPALIVE_MS = 1000; // The device stops the motor after 5 s without keepalive
let remoteStartedHere = false;    // This page started the motor via remote control
let remoteKeepAliveTimer = null;
let remoteKeepAliveInFlight = false;

// Initialize the application
document.addEventListener('DOMContentLoaded', function() {
    if (typeof Chart === 'undefined') {
        console.error('Chart.js not loaded');
    } else {
        initCharts();
    }

    loadTabContent();
    loadStatus();
    loadSessionList();

    setInterval(periodicUpdate, UPDATE_INTERVAL_MS);
    document.addEventListener('visibilitychange', () => {
        if (!document.hidden) periodicUpdate();
    });

    const initialTab = (window.location.hash || '').replace('#', '');
    if (initialTab && document.getElementById(initialTab + '-tab')) {
        showTab(initialTab);
    }
});

// Fetch JSON and turn HTTP errors into exceptions
async function fetchJson(url, options) {
    const response = await fetch(url, options);
    let data = null;
    try {
        data = await response.json();
    } catch (e) {
        // Body is not JSON
    }
    if (!response.ok) {
        throw new Error((data && data.error) || ('HTTP ' + response.status));
    }
    return data;
}

function postJson(url, body) {
    return fetchJson(url, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: body === undefined ? undefined : JSON.stringify(body)
    });
}

function setText(id, text) {
    const el = document.getElementById(id);
    if (el) el.textContent = text;
}

function setStatusClass(id, text, alarm) {
    const el = document.getElementById(id);
    if (!el) return;
    el.textContent = text;
    el.className = 'status-value ' + (alarm ? 'status-alarm' : 'status-ok');
}

function downloadBlob(blob, filename) {
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = filename;
    document.body.appendChild(a);
    a.click();
    document.body.removeChild(a);
    setTimeout(() => URL.revokeObjectURL(url), 1000);
}

function isTabActive(tabName) {
    const tab = document.getElementById(tabName + '-tab');
    return !!tab && tab.classList.contains('active');
}

// Load additional tab content
function loadTabContent() {
    const tabs = [
        ['remote', 'Remote Control', () => {
            enableRemoteControlInterface();
            generateLampLevels();
        }],
        ['settings', 'Settings', loadDPVSettings],
        ['info', 'Info', loadVersionInfo]
    ];
    tabs.forEach(([name, title, init]) => {
        fetch('/' + name + '.html')
            .then(response => {
                if (!response.ok) throw new Error('HTTP ' + response.status);
                return response.text();
            })
            .then(html => {
                document.getElementById(name + '-tab').innerHTML = html;
                init();
                if (lastStatus) renderStatus(lastStatus);
            })
            .catch(error => {
                console.error('Error loading ' + name + ' tab:', error);
                document.getElementById(name + '-tab').innerHTML =
                    '<div class="section"><h2>' + title + '</h2><p>Error loading this page. Reload to retry.</p></div>';
            });
    });
}

function periodicUpdate() {
    if (document.hidden) return;
    loadStatus();
    if (isTabActive('charts')) {
        refreshSessionListQuietly();
        if (isLiveSessionSelected()) loadChartData();
    }
}

// Fallback CSV export (only used if the device CSV export fails)
function exportToCSV(data, filename) {
    if (!data || data.length === 0) {
        alert('No data to export');
        return;
    }

    let csv = 'Total Uptime (s),Motor Temperature (degC),MOSFET Temperature (degC),Battery Voltage (V),' +
        'Input Current (A),Motor Current (A),eRPM,Duty Cycle (%),Ambient Temperature (degC),Humidity (%),' +
        'Battery Level (%),Leak Sensor Front,Leak Sensor Back,Leak Alarm Persistent,LED Brightness (%),' +
        'Left Button,Right Button,Beeper Enabled,Beeper Active,VESC Fault Code\r\n';

    data.forEach(item => {
        csv += [
            (item.totalUptime || 0).toFixed(1),
            (item.tempMotor || 0).toFixed(1),
            (item.tempMosfet || 0).toFixed(1),
            (item.batteryVoltage || 0).toFixed(5),
            (item.current || 0).toFixed(2),
            (item.avgMotorCurrent || 0).toFixed(2),
            item.erpm || 0,
            ((item.dutyCycle || 0) * 100).toFixed(1),
            item.temperature == null ? '' : item.temperature.toFixed(1),
            item.humidity == null ? '' : item.humidity.toFixed(1),
            item.batteryLevel || 0,
            item.leakSensorFront ? 1 : 0,
            item.leakSensorBack ? 1 : 0,
            item.leakAlarmPersistent ? 1 : 0,
            item.ledBrightness || 0,
            item.leftButton ? 1 : 0,
            item.rightButton ? 1 : 0,
            item.beeperEnabled ? 1 : 0,
            item.beeperActive ? 1 : 0,
            item.vescFault || 0
        ].join(',') + '\r\n';
    });

    downloadBlob(new Blob([csv], { type: 'text/csv;charset=utf-8' }), filename);
}

// Chart datasets: label, color, axis, value accessor and line style
const chartSeries = [
    { label: 'Battery Voltage (V)', color: '0, 255, 255', axis: 'voltage', value: d => d.batteryVoltage },
    { label: 'Current (A)', color: '255, 100, 100', axis: 'current', value: d => d.current },
    { label: 'Motor Temp (°C)', color: '255, 165, 0', axis: 'temperature', value: d => d.tempMotor },
    { label: 'Ambient Temp (°C)', color: '255, 215, 0', axis: 'temperature', value: d => d.temperature },
    { label: 'Humidity (%)', color: '30, 144, 255', axis: 'percent', value: d => d.humidity },
    { label: 'eRPM', color: '255, 20, 147', axis: 'rpm', value: d => d.erpm },
    { label: 'Duty Cycle (%)', color: '150, 150, 150', axis: 'percent', value: d => (d.dutyCycle || 0) * 100 },
    { label: 'MOSFET Temp (°C)', color: '255, 140, 0', axis: 'temperature', value: d => d.tempMosfet },
    { label: 'Motor Current (A)', color: '220, 20, 60', axis: 'current', value: d => d.avgMotorCurrent },
    { label: 'Battery Level (%)', color: '50, 205, 50', axis: 'percent', value: d => d.batteryLevel },
    { label: 'Beeper Active', color: '255, 140, 0', axis: 'boolean', width: 3, value: d => d.beeperActive ? 1 : 0 },
    { label: 'Left Button', color: '34, 139, 34', axis: 'boolean', width: 3, value: d => d.leftButton ? 1 : 0 },
    { label: 'Right Button', color: '178, 34, 34', axis: 'boolean', width: 3, value: d => d.rightButton ? 1 : 0 },
    { label: 'Leak Sensor Front', color: '255, 69, 0', axis: 'boolean', width: 4, value: d => d.leakSensorFront ? 1 : 0 },
    { label: 'Leak Sensor Back', color: '255, 140, 0', axis: 'boolean', width: 4, value: d => d.leakSensorBack ? 1 : 0 },
    { label: 'Leak Alarm Persistent', color: '178, 34, 34', axis: 'boolean', width: 5, value: d => d.leakAlarmPersistent ? 1 : 0 },
    { label: 'LED Brightness (%)', color: '255, 255, 0', axis: 'percent', width: 3, stepped: true, value: d => d.ledBrightness || 0 },
    { label: 'VESC Fault', color: '255, 0, 0', axis: 'boolean', width: 4, value: d => d.vescFault ? 1 : 0 }
];

function formatAxisTime(value) {
    if (value < 1) return value.toFixed(3) + 's';
    if (value < 10) return value.toFixed(2) + 's';
    if (value < 60) return Math.floor(value) + 's';
    return formatTime(value * 1000);
}

// Initialize Charts
function initCharts() {
    const datasets = chartSeries.map(s => {
        const stepped = s.stepped || s.axis === 'boolean';
        return {
            label: s.label,
            borderColor: 'rgb(' + s.color + ')',
            backgroundColor: 'rgba(' + s.color + ', ' + (stepped ? 0.2 : 0.1) + ')',
            borderWidth: s.width || 2,
            pointRadius: 0,
            pointHitRadius: 6,
            data: [],
            tension: stepped ? 0 : 0.2,
            stepped: stepped,
            yAxisID: s.axis
        };
    });

    const axis = (title, color, position, extra) => Object.assign({
        type: 'linear',
        display: true,
        position: position,
        title: { display: true, text: title, color: color },
        grid: { display: false },
        ticks: { color: '#aaa' }
    }, extra || {});

    const ctx = document.getElementById('combinedChart').getContext('2d');
    charts.combinedChart = new Chart(ctx, {
        type: 'line',
        data: { datasets: datasets },
        options: {
            responsive: true,
            maintainAspectRatio: false,
            animation: false,
            normalized: true,
            interaction: { mode: 'nearest', intersect: true },
            scales: {
                x: {
                    type: 'linear',
                    title: { display: true, text: 'Runtime (hh:mm:ss)', color: '#aaa' },
                    grid: { color: 'rgba(255, 255, 255, 0.1)' },
                    ticks: { color: '#aaa', callback: formatAxisTime }
                },
                voltage: axis('Voltage (V)', 'rgb(0, 255, 255)', 'left', { grid: { color: 'rgba(0, 255, 255, 0.2)' } }),
                current: axis('Current (A)', 'rgb(255, 100, 100)', 'right'),
                temperature: axis('Temperature (°C)', 'rgb(255, 165, 0)', 'left'),
                percent: axis('Percent (%)', 'rgb(50, 205, 50)', 'right', { min: 0, max: 100 }),
                rpm: axis('eRPM', 'rgb(255, 20, 147)', 'right', { display: false }),
                boolean: axis('Boolean (0/1)', 'rgb(255, 255, 0)', 'right', {
                    min: -0.1,
                    max: 1.1,
                    ticks: {
                        color: '#aaa',
                        stepSize: 1,
                        callback: value => value === 0 ? 'OFF' : value === 1 ? 'ON' : ''
                    }
                })
            },
            plugins: {
                legend: {
                    position: 'top',
                    labels: { usePointStyle: true, boxWidth: 10, color: '#ddd' }
                },
                tooltip: {
                    backgroundColor: 'rgba(0, 0, 0, 0.8)',
                    titleColor: '#fff',
                    bodyColor: '#fff',
                    titleFont: { size: 14 },
                    bodyFont: { size: 13 },
                    padding: 10,
                    caretSize: 8,
                    cornerRadius: 4,
                    displayColors: true,
                    callbacks: {
                        title: items => items.length ? formatAxisTime(items[0].parsed.x) : ''
                    }
                },
                zoom: {
                    pan: {
                        enabled: true,
                        mode: 'x',
                        threshold: 5,
                        onPanComplete: () => { chartUserZoomed = true; }
                    },
                    zoom: {
                        wheel: { enabled: true },
                        pinch: { enabled: true },
                        mode: 'x',
                        onZoomComplete: () => { chartUserZoomed = true; }
                    }
                }
            }
        }
    });
}

// Tab Navigation
function showTab(tabName, event) {
    const tab = document.getElementById(tabName + '-tab');
    if (!tab) return;

    document.querySelectorAll('.tab-content').forEach(t => t.classList.remove('active'));
    tab.classList.add('active');

    document.querySelectorAll('.nav-tab').forEach(btn => {
        btn.classList.toggle('active', btn.dataset.tab === tabName);
    });

    if (window.history && window.history.replaceState) {
        window.history.replaceState(null, '', '#' + tabName);
    }

    if (tabName === 'charts') {
        refreshSessionListQuietly();
        if (isLiveSessionSelected()) loadChartData();
    }
}

// Load system status from the API and update all tabs
function loadStatus() {
    return fetchJson('/api/status')
        .then(data => {
            lastStatus = data;
            setConnectionState(true);
            renderStatus(data);
        })
        .catch(error => {
            console.error('Error fetching status:', error);
            setConnectionState(false);
        });
}

// Kept for callers of the old name
function loadData() {
    return loadStatus();
}

function setConnectionState(online) {
    const el = document.getElementById('connectionState');
    if (!el) return;
    if (online) {
        el.textContent = 'Connected – last update ' + new Date().toLocaleTimeString();
        el.className = 'connection-state online';
    } else {
        el.textContent = 'No connection to the device – retrying every ' + (UPDATE_INTERVAL_MS / 1000) + ' s';
        el.className = 'connection-state offline';
    }
}

function fixed(value, digits, unit) {
    const n = Number(value);
    return value == null || !isFinite(n) ? '–' : n.toFixed(digits) + unit;
}

function renderStatus(data) {
    setText('uptime', formatTime(data.uptime || 0));
    setText('totalUptime', formatTime((data.totalUptime || 0) * 1000));
    setText('dataPointCount', data.dataPoints || 0);

    setText('battery', fixed(data.batteryVoltage, 2, ' V'));
    setText('motorTemp', fixed(data.motorTemperature, 1, ' °C'));
    setText('mosfetTemp', fixed(data.mosfetTemperature, 1, ' °C'));
    setText('temperature', fixed(data.temperature, 1, ' °C'));
    setText('humidity', fixed(data.humidity, 1, ' %'));
    setText('current', fixed(data.current, 2, ' A'));
    setText('motorCurrent', fixed(data.motorCurrent, 2, ' A'));
    setText('rpm', (data.erpm || 0) + ' eRPM');
    // The VESC reports the duty cycle as a fraction (0..1)
    setText('dutyCycle', fixed((data.dutyCycle || 0) * 100, 1, ' %'));
    // The latest fault stays visible after it is gone, until the next restart
    const faultAvailable = data.vescLink === 'ok' || data.vescLink === 'noBattery';
    const lastFault = data.vescLastFault
        ? ', last: ' + data.vescLastFaultName + ' (' + data.vescLastFault + ')' : '';
    const faultText = faultAvailable && data.vescFault
        ? data.vescFaultName + ' (' + data.vescFault + ')'
        : (faultAvailable ? 'OK' : 'Unavailable') + lastFault;
    setStatusClass('vescFault', faultText, faultAvailable && !!data.vescFault);
    setText('batteryLevel', (data.batteryLevel || 0) + ' %');

    // Current wet state and stored (persistent) alarm are shown separately
    [['Front', data.waterSensorFront, data.leakAlarmFrontPersistent],
     ['Back', data.waterSensorBack, data.leakAlarmBackPersistent]].forEach(([side, wet, stored]) => {
        setStatusClass('waterSensor' + side, wet === true ? 'WET' : 'OK', wet === true);
        setStatusClass('leakStored' + side, stored === true ? 'LEAK' : 'OK', stored === true);
        const resetBtn = document.getElementById('reset' + side + 'AlarmBtn');
        if (resetBtn) resetBtn.style.display = stored === true ? 'inline-block' : 'none';
    });

    setStatusClass('humidityWarning', data.humidityWarning === true ? 'HIGH' : 'OK', data.humidityWarning === true);

    // Storage usage
    const storageRow = document.getElementById('storageRow');
    if (storageRow) {
        const total = Number(data.storageTotalBytes);
        if (total > 0) {
            const used = Math.min(Math.max(Number(data.storageUsedBytes) || 0, 0), total);
            const pct = Math.round(used / total * 100);
            const bar = document.getElementById('storageBar');
            if (bar) {
                bar.style.width = pct + '%';
                bar.style.backgroundColor = pct >= 90 ? '#f44336' : pct >= 75 ? '#ff9800' : '#4fc3f7';
            }
            setText('storageText', Math.round(used / 1024) + ' KB von ' + Math.round(total / 1024) + ' KB belegt (' + pct + ' %)');
            storageRow.style.display = '';
        } else {
            storageRow.style.display = 'none';
        }
    }

    setText('leftButton', data.leftButton === true ? 'PRESSED' : 'RELEASED');
    setText('rightButton', data.rightButton === true ? 'PRESSED' : 'RELEASED');
    setText('lampLevel', 'Level ' + (data.lampLevel || 0));
    setText('beeperStatus', data.beeperEnabled === true ? 'Enabled' : 'Disabled');

    // WiFi status (info tab)
    const dash = v => (v === undefined || v === null || v === '') ? '–' : v;
    setText('wifiMode', dash(data.wifiMode));
    setText('wifiAp', dash(data.apStatus) + ' (' + dash(data.apIP) + ')');
    setText('wifiSta', data.staSSID
        ? data.staSSID + ' – ' + dash(data.staStatus) + ' (' + dash(data.staIP) + ')'
        : 'Heimnetz nicht konfiguriert');
    setText('systemUptime', formatTime(data.uptime || 0));
    setText('totalRuntime', formatTime((data.totalUptime || 0) * 1000));

    renderAlerts(data);
    syncRemoteState(data);
}

// Alarm banner shown above all tabs
function renderAlerts(data) {
    const container = document.getElementById('alerts');
    if (!container) return;
    const alerts = [];
    if (data.waterSensorFront === true || data.waterSensorBack === true) {
        alerts.push(['alarm', 'LEAK: water detected ' +
            [data.waterSensorFront === true ? 'front' : '', data.waterSensorBack === true ? 'back' : '']
                .filter(Boolean).join(' and ') + '!']);
    } else if (data.leakAlarmFrontPersistent === true || data.leakAlarmBackPersistent === true) {
        alerts.push(['alarm', 'Stored leak alarm – check the housing, then reset it on the Status tab.']);
    }
    if (data.vescFault && (data.vescLink === 'ok' || data.vescLink === 'noBattery')) {
        alerts.push(['alarm', 'VESC fault: ' + data.vescFaultName + ' (' + data.vescFault + ')']);
    }
    if (data.humidityWarning === true) {
        alerts.push(['warn', 'High humidity in the tail.']);
    }
    if (data.loggingActive === false) {
        alerts.push(['warn', 'Aufzeichnung pausiert – Gerätespeicher voll oder nicht verfügbar. Alte Sessions löschen.']);
    }
    container.innerHTML = '';
    alerts.forEach(([level, text]) => {
        const div = document.createElement('div');
        div.className = 'alert alert-' + level;
        div.textContent = text;
        container.appendChild(div);
    });
}

// Format time in HH:MM:SS
function formatTime(milliseconds) {
    const totalSeconds = Math.floor(milliseconds / 1000);
    const hours = Math.floor(totalSeconds / 3600);
    const minutes = Math.floor((totalSeconds % 3600) / 60);
    const seconds = totalSeconds % 60;

    return String(hours).padStart(2, '0') + ':' + String(minutes).padStart(2, '0') + ':' + String(seconds).padStart(2, '0');
}

// Duration for the session list: "45 s", "12 min", "2 h 05 min"
function formatDuration(seconds) {
    if (seconds < 60) return seconds + ' s';
    const minutes = Math.floor(seconds / 60);
    if (minutes < 60) return minutes + ' min';
    return Math.floor(minutes / 60) + ' h ' + String(minutes % 60).padStart(2, '0') + ' min';
}

function partIndex(part) {
    return Number(part.splitInfo) || 0;
}

// The device stores long sessions in parts of 64 KiB; the UI shows every session as one entry
function groupSessions(files) {
    const groups = new Map();
    files.forEach(file => {
        const key = file.sessionNumber || file.filename;
        if (!groups.has(key)) {
            groups.set(key, { key: key, number: file.sessionNumber, parts: [], isCurrent: false });
        }
        const group = groups.get(key);
        group.parts.push(file);
        if (file.isCurrent) group.isCurrent = true;
    });
    const list = Array.from(groups.values());
    list.forEach(group => {
        group.parts.sort((a, b) => partIndex(a) - partIndex(b));
        const withData = group.parts.filter(p => p.datapoints > 0);
        group.startMs = withData.length ? Math.min(...withData.map(p => p.startMs)) : 0;
        group.endMs = withData.length ? Math.max(...withData.map(p => p.endMs)) : 0;
        group.durationSeconds = Math.max(0, Math.round((group.endMs - group.startMs) / 1000));
        group.datapoints = withData.reduce((sum, p) => sum + p.datapoints, 0);
        // When storage runs low the oldest parts are deleted first: part 0 missing = start cut off
        group.truncated = !!group.number && !group.parts.some(p => !p.splitInfo);
        if (group.number) {
            // A row is saved at least once a minute: a single row means less than a minute.
            // The live session is still growing, so it gets no duration.
            const duration = group.isCurrent ? ''
                : (group.datapoints > 1 ? formatDuration(group.durationSeconds)
                    : (group.datapoints === 1 ? '< 1 min' : ''));
            group.label = 'Session ' + group.number + (duration ? ' · ' + duration : '') +
                (group.isCurrent ? ' (Live)' : '') +
                (group.truncated ? ' (gekürzt)' : '');
        } else {
            group.label = group.parts[0].displayName || group.key;
        }
    });
    list.sort((a, b) => (b.isCurrent - a.isCurrent) || ((Number(b.number) || 0) - (Number(a.number) || 0)));
    return list;
}

function findSession(key) {
    return availableSessions.find(s => s.key === key);
}

function fillSessionSelect(sessions, wanted) {
    const select = document.getElementById('sessionSelect');
    if (!select) return false;
    select.innerHTML = '';
    let found = false;
    sessions.forEach(session => {
        const option = document.createElement('option');
        option.value = session.key;
        option.text = session.label;
        if (session.key === wanted) {
            option.selected = true;
            found = true;
        }
        select.appendChild(option);
    });
    return found;
}

function loadSessionList() {
    fetchJson('/api/sessions')
        .then(sessions => {
            availableSessions = groupSessions(Array.isArray(sessions) ? sessions : []);
            const current = availableSessions.find(s => s.isCurrent) || availableSessions[0];
            selectedSession = current ? current.key : null;
            fillSessionSelect(availableSessions, selectedSession);
            resetChartZoom(false);
            loadChartData();
        })
        .catch(error => {
            console.error('Error loading sessions:', error);
        });
}

// Refresh session list without changing the current selection (unless it's no longer valid)
function refreshSessionListQuietly() {
    fetchJson('/api/sessions')
        .then(sessions => {
            availableSessions = groupSessions(Array.isArray(sessions) ? sessions : []);
            if (!fillSessionSelect(availableSessions, selectedSession)) {
                const current = availableSessions.find(s => s.isCurrent);
                if (current) {
                    selectedSession = current.key;
                    fillSessionSelect(availableSessions, selectedSession);
                    resetChartZoom(false);
                    loadChartData();
                }
            }
        })
        .catch(error => {
            console.error('Error refreshing session list:', error);
        });
}

function isLiveSessionSelected() {
    const session = findSession(selectedSession);
    return !!(session && session.isCurrent);
}

// Chart data of all parts of a session, joined in recording order
async function loadSessionData(session) {
    const data = [];
    let totalDatapoints = 0;
    // One request at a time: the device handles a single client connection per loop
    for (const part of session.parts.filter(p => p.datapoints > 0)) {
        const result = await fetchJson('/api/sessions/' + part.filename + '/data');
        if (result && Array.isArray(result.data)) data.push(...result.data);
        if (result && result.meta) totalDatapoints += result.meta.totalDatapoints || 0;
    }
    return {
        data: data,
        meta: {
            realDurationSeconds: session.durationSeconds,
            totalDatapoints: totalDatapoints,
            chartDatapoints: data.length
        }
    };
}

let chartLoadToken = 0; // Ignores responses for a session that is no longer selected

function loadChartData() {
    if (!selectedSession) return;
    const token = ++chartLoadToken;

    // The live session is read from the RAM buffer (its file may not exist yet)
    if (isLiveSessionSelected()) {
        fetchJson('/api/data?count=' + LIVE_DATA_POINTS)
            .then(data => {
                if (token !== chartLoadToken) return;
                allDataPoints = Array.isArray(data) ? data : [];
                sessionMetadata = {
                    isLiveData: true,
                    totalDatapoints: allDataPoints.length,
                    chartDatapoints: allDataPoints.length
                };
                updateChartData();
            })
            .catch(error => {
                console.error('Error loading live data:', error);
            });
        return;
    }

    const session = findSession(selectedSession);
    if (!session) return;
    loadSessionData(session)
        .then(result => {
            if (token !== chartLoadToken) return;
            sessionMetadata = result.meta;
            allDataPoints = result.data;
            updateChartData();
        })
        .catch(error => {
            console.error('Error loading chart data:', error);
        });
}

function updateSessionDurationInfo() {
    const el = document.getElementById('sessionDurationInfo');
    if (!el) return;
    if (!allDataPoints.length) {
        el.textContent = 'No data';
        return;
    }
    const span = allDataPoints[allDataPoints.length - 1].totalUptime - allDataPoints[0].totalUptime;
    const seconds = sessionMetadata && sessionMetadata.realDurationSeconds > 0
        ? sessionMetadata.realDurationSeconds : Math.max(0, span);
    el.textContent = (sessionMetadata && sessionMetadata.isLiveData ? 'Live, ' : '') +
        'Duration ' + formatTime(seconds * 1000) + ', ' + allDataPoints.length + ' points';
}

function updateChartData() {
    const chart = charts.combinedChart;
    if (!allDataPoints || !chart) return;

    updateSessionDurationInfo();

    if (allDataPoints.length === 0) {
        chart.data.datasets.forEach(ds => ds.data = []);
        chart.update('none');
        return;
    }

    // Time axis in seconds from the first available data point
    const startTime = allDataPoints[0].totalUptime || 0;
    const xData = allDataPoints.map(d => Math.max(0, (d.totalUptime || 0) - startTime));

    chartSeries.forEach((series, i) => {
        chart.data.datasets[i].data = allDataPoints.map((d, j) => {
            const y = series.value(d);
            return { x: xData[j], y: y == null ? null : y };
        });
    });

    // Keep a manual zoom/pan of the user; otherwise set the view window
    if (!chartUserZoomed) {
        const minTime = xData[0];
        const maxTime = xData[xData.length - 1];
        let viewMin = minTime;
        let viewMax = maxTime;

        if (sessionMetadata && sessionMetadata.isLiveData && autoZoomEnabled) {
            const duration = maxTime - minTime;
            if (duration > 600) {
                viewMin = maxTime - 600; // Last 10 minutes
                viewMax = maxTime + 30;
            } else if (duration > 60) {
                viewMax = maxTime + Math.max(30, duration * 0.1);
            } else {
                viewMin = Math.max(0, minTime - 10);
                viewMax = maxTime + 60;
            }
        }
        chart.options.scales.x.min = viewMin;
        chart.options.scales.x.max = viewMax;
    }

    chart.update('none');
}

// Reset a manual zoom/pan; optionally redraw with the automatic view window
function resetChartZoom(redraw) {
    const chart = charts.combinedChart;
    if (chart && typeof chart.resetZoom === 'function') {
        chart.resetZoom('none');
    }
    chartUserZoomed = false; // After resetZoom, which also fires onZoomComplete
    if (redraw !== false) updateChartData();
}

function loadVersionInfo() {
    fetchJson('/api/version')
        .then(data => setText('currentVersion', data.version))
        .catch(error => console.error('Error loading version info:', error));
}

let latestReleaseCache = null;
let otherReleasesCache = [];

function setUpdateUi(latestVersionText, statusText) {
    if (latestVersionText !== undefined) setText('latestVersion', latestVersionText);
    if (statusText !== undefined) setText('updateStatus', statusText);
}

async function checkForUpdates() {
    try {
        setUpdateUi(undefined, 'Checking GitHub releases...');
        const res = await fetch('https://api.github.com/repos/BubTec/DPVControl/releases/latest', {
            headers: { 'Accept': 'application/vnd.github+json' }
        });
        if (!res.ok) {
            throw new Error(`GitHub API error: ${res.status}`);
        }
        const release = await res.json();
        latestReleaseCache = release;
        const tag = release.tag_name || release.name || 'unknown';

        setUpdateUi(tag, 'Release info loaded');

        const current = await fetchJson('/api/version');
        if (current?.version && tag === `v${current.version}`) {
            setUpdateUi(tag, 'Firmware is up to date');
        } else if (current?.version) {
            setUpdateUi(tag, `Installed: ${current.version}; latest release: ${tag}`);
        }
    } catch (err) {
        console.error('Update check failed:', err);
        // The device AP has no internet access; GitHub is only reachable via the home network
        setUpdateUi('Error', 'Update check failed (internet access needed, e.g. via home network)');
    }
}

function releaseFirmwareAsset(release) {
    if (!release || !Array.isArray(release.assets)) return null;
    return release.assets.find(a => a && a.name && a.name.toLowerCase() === 'firmware.bin' &&
        a.browser_download_url) || null;
}

function isSupportedRelease(release) {
    const match = /^v(\d{1,5})\.(\d{1,5})\.(\d{1,5})$/.exec(release.tag_name || '');
    if (!match) return false;
    const [, major, minor, patch] = match.map(Number);
    const asset = releaseFirmwareAsset(release);
    return (major > 3 || (major === 3 && (minor > 0 || patch >= 5))) && !!asset &&
        asset.browser_download_url ===
            `https://github.com/BubTec/DPVControl/releases/download/${release.tag_name}/firmware.bin`;
}

async function loadOtherReleases() {
    const container = document.getElementById('otherReleases');
    const select = document.getElementById('releaseSelect');
    container.hidden = false;
    select.replaceChildren(new Option('Select a release', ''));
    otherReleasesCache = [];
    try {
        setUpdateUi(undefined, 'Loading recent releases...');
        const res = await fetch('https://api.github.com/repos/BubTec/DPVControl/releases?per_page=10', {
            headers: { 'Accept': 'application/vnd.github+json' }
        });
        if (!res.ok) throw new Error(`GitHub API error: ${res.status}`);
        const releases = await res.json();
        if (!Array.isArray(releases)) throw new Error('Invalid release list');
        otherReleasesCache = releases;
        releases.forEach((release, index) => {
            const supported = isSupportedRelease(release);
            const label = (release.tag_name || release.name || 'Unknown release') +
                (release.prerelease ? ' (pre-release)' : '') + (supported ? '' : ' (not supported)');
            const option = new Option(label, String(index));
            option.disabled = !supported;
            select.add(option);
        });
        setUpdateUi(undefined, releases.length ? 'Recent releases loaded' : 'No releases found');
    } catch (err) {
        console.error('Loading releases failed:', err);
        setUpdateUi(undefined, `Loading releases failed: ${err.message}`);
    }
}

async function installSelectedRelease() {
    const value = document.getElementById('releaseSelect').value;
    const release = value === '' ? null : otherReleasesCache[Number(value)];
    if (!release || !isSupportedRelease(release)) {
        setUpdateUi(undefined, 'Select a supported release first');
        return;
    }
    await installFirmwareRelease(release);
}

async function autoUpdateFirmware() {
    try {
        setUpdateUi(undefined, 'Preparing auto-update...');
        if (!latestReleaseCache) {
            await checkForUpdates();
        }
        await installFirmwareRelease(latestReleaseCache);
    } catch (err) {
        console.error('Auto-update failed:', err);
        setUpdateUi(undefined, `Auto-update failed: ${err.message}`);
    }
}

async function installFirmwareRelease(release) {
    try {
        // Only firmware.bin is a full OTA image the device can flash.
        const asset = releaseFirmwareAsset(release);
        if (!asset || !asset.browser_download_url) {
            throw new Error('No firmware.bin asset found in this release');
        }
        if (!confirm('Install ' + (release.tag_name || 'the selected release') +
            ' now? Older versions may not be compatible with current settings. The device restarts after the update.')) {
            setUpdateUi(undefined, 'Auto-update cancelled');
            return;
        }

        // GitHub release assets are served without CORS headers, so the browser cannot
        // download them directly. Ask the device to download and flash the firmware itself.
        setUpdateUi(undefined, `Downloading ${asset.name}...`);
        const reply = await postJson('/api/firmware/update', { url: asset.browser_download_url });
        if (!reply || !reply.success) {
            throw new Error((reply && reply.error) || 'Update failed');
        }

        setUpdateUi(undefined, reply.message);
    } catch (err) {
        console.error('Auto-update failed:', err);
        setUpdateUi(undefined, `Auto-update failed: ${err.message}`);
    }
}

const pwmToPercent = pwm => Math.round(((pwm || 0) / 255) * 100);

const ledBarSliderLimits = { ledBarBrightness: 50, ledBarBrightnessSecond: 25 };

function updateLedBarSlider(id, rawValue) {
    const input = document.getElementById(id);
    if (!input) return;
    const limit = ledBarSliderLimits[id];
    input.dataset.rawValue = rawValue;
    input.value = Math.min(100, Math.round(rawValue * 100 / limit));
    const update = () => {
        document.getElementById(id + 'Value').textContent = input.value + '%';
        const legacy = document.getElementById(id + 'Legacy');
        legacy.textContent = Number(input.dataset.rawValue) > limit
            ? `Existing value ${input.dataset.rawValue} exceeds this slider's limit and is preserved until you move it.`
            : '';
    };
    input.oninput = () => {
        input.dataset.rawValue = Math.round(Number(input.value) * limit / 100);
        update();
    };
    update();
}

// Build the lamp brightness sliders (settings tab). Without settings the current
// slider values are kept and the level count is taken from the form.
function updateLampBrightnessInputs(settings) {
    const container = document.getElementById('lampBrightnessContainer');
    const maxInput = document.getElementById('lampMaxLevels');
    if (!container || !maxInput) return;

    let values = [];
    if (settings && Array.isArray(settings.lampBrightness)) {
        values = settings.lampBrightness.map(pwmToPercent);
    } else {
        values[0] = 0;
        container.querySelectorAll('input[type="range"]').forEach((input, i) => {
            values[i + 1] = parseInt(input.value);
        });
    }
    const maxLevels = Math.min(Math.max(parseInt(maxInput.value) || 2, 2), 10);

    container.innerHTML = '';
    for (let i = 1; i < maxLevels; i++) {
        const div = document.createElement('div');
        div.className = 'lamp-level';

        const label = document.createElement('label');
        label.textContent = `Level ${i}:`;
        label.htmlFor = 'lampBrightness' + i;

        const input = document.createElement('input');
        input.type = 'range';
        input.id = 'lampBrightness' + i;
        input.min = '0';
        input.max = '100';
        input.value = values[i] !== undefined ? values[i] : 100;

        const value = document.createElement('span');
        value.textContent = `${input.value}%`;
        input.oninput = () => value.textContent = `${input.value}%`;

        div.appendChild(label);
        div.appendChild(input);
        div.appendChild(value);
        container.appendChild(div);
    }
}

function loadDPVSettings() {
    return fetchJson('/api/settings')
        .then(settings => {
            // Backward compatibility: map legacy debugLoggingEnabled to logLevel
            if ((settings.logLevel === undefined || settings.logLevel === null) && typeof settings.debugLoggingEnabled === 'boolean') {
                settings.logLevel = settings.debugLoggingEnabled ? 1 : 0;
            }

            Object.keys(settings).forEach(key => {
                const input = document.getElementById(key);
                if (input && input.tagName !== 'DIV') {
                    if (key in ledBarSliderLimits) {
                        updateLedBarSlider(key, settings[key]);
                    } else if (typeof settings[key] === 'boolean') {
                        input.checked = settings[key];
                    } else {
                        input.value = settings[key];
                    }
                }
            });

            const apAutoOff = document.getElementById('apAutoOffMinutes');
            if (apAutoOff && (settings.apAutoOffMinutes === undefined || settings.apAutoOffMinutes === null)) {
                apAutoOff.value = 0;
            }

            updateLampBrightnessInputs(settings);
        })
        .catch(error => {
            console.error('Error loading settings:', error);
            showSettingsStatus('Error loading settings: ' + error.message, '#f44336');
        });
}

function showSettingsStatus(text, color, hideAfterMs) {
    const el = document.getElementById('settingsStatus');
    if (!el) {
        if (text) alert(text);
        return;
    }
    el.textContent = text;
    el.style.color = color || '#b0b0b0';
    if (hideAfterMs) {
        setTimeout(() => {
            if (el.textContent === text) el.textContent = '';
        }, hideAfterMs);
    }
}

function enableRemoteControlInterface() {
    syncRemoteState(lastStatus);
}

// Show the motor and lamp state reported by the device on the remote tab
function syncRemoteState(data) {
    if (!data) return;
    motorIsRunning = data.motor === true;
    lampLevelNow = data.lampLevel || 0;
    if (!motorIsRunning) remoteStartedHere = false;
    updateRemoteKeepAlive();

    const button = document.getElementById('motorToggle');
    if (button) {
        button.textContent = motorIsRunning ? 'STOP MOTOR' : 'START MOTOR';
        button.style.backgroundColor = motorIsRunning ? '#f44336' : '#4caf50';
    }
    setText('remoteMotorStatus', motorIsRunning ? 'RUNNING' : 'STOPPED');
    renderLampState(lampLevelNow);
}

function renderLampState(level) {
    const on = level > 0;
    const button = document.getElementById('lampToggleBtn');
    if (button) {
        button.textContent = on ? '💡 LAMP ON' : '💡 LAMP OFF';
        button.style.backgroundColor = on ? '#ff9800' : '#666';
    }
    const levelsContainer = document.getElementById('lampLevelsContainer');
    if (levelsContainer) levelsContainer.style.opacity = on ? '1' : '0.5';
    setText('remoteLampStatus', on ? 'ON (Level ' + level + ')' : 'OFF');
    const radio = document.getElementById('lampLevel' + level);
    if (radio) radio.checked = true;
    if (!on) {
        document.querySelectorAll('input[name="lampLevel"]').forEach(r => r.checked = false);
    }
}

function remoteFeedback(lastCommand, error) {
    if (lastCommand) setText('remoteLastCommand', lastCommand);
    const el = document.getElementById('remoteControlStatus');
    if (!el) return;
    el.textContent = error || '';
    el.style.color = error ? '#f44336' : '#4fc3f7';
}

function setSpeedUi(value) {
    const slider = document.getElementById('motorSpeedSlider');
    if (slider) slider.value = value;
    setText('motorSpeedValue', value);
    setText('remoteMotorSpeed', value + '%');
}

function updateMotorSpeed(value) {
    setText('motorSpeedValue', value);
    setText('remoteMotorSpeed', value + '%');
}

// Heartbeat while this page drives the motor. Without it the device stops the motor after 5 s,
// e.g. when the WiFi connection drops, the browser is closed or the phone suspends the page.
function updateRemoteKeepAlive() {
    const needed = motorIsRunning && remoteStartedHere;
    if (needed && !remoteKeepAliveTimer) {
        remoteKeepAliveTimer = setInterval(sendRemoteKeepAlive, REMOTE_KEEPALIVE_MS);
    } else if (!needed && remoteKeepAliveTimer) {
        clearInterval(remoteKeepAliveTimer);
        remoteKeepAliveTimer = null;
    }
}

function sendRemoteKeepAlive() {
    if (remoteKeepAliveInFlight) return;
    remoteKeepAliveInFlight = true;
    postJson('/api/motor', { enabled: true, action: 'keepalive' })
        .then(reply => {
            if (reply && reply.enabled === false && remoteStartedHere) {
                remoteStartedHere = false;
                syncRemoteState(Object.assign({}, lastStatus || {}, { motor: false, lampLevel: lampLevelNow }));
                setSpeedUi(0);
                remoteFeedback('Motor stopped by the device', 'The motor was stopped (connection lost or stopped at the scooter).');
            }
        })
        .catch(error => console.error('Keepalive failed:', error))
        .finally(() => { remoteKeepAliveInFlight = false; });
}

function sendMotorCommand(body, okText) {
    return postJson('/api/motor', body)
        .then(reply => {
            motorIsRunning = reply.enabled === true;
            remoteStartedHere = motorIsRunning;
            syncRemoteState(Object.assign({}, lastStatus || {}, { motor: motorIsRunning, lampLevel: lampLevelNow }));
            const step = reply.motorStep !== undefined && motorIsRunning ? ' (step ' + reply.motorStep + ')' : '';
            remoteFeedback(okText + step, '');
            return reply;
        })
        .catch(error => {
            console.error('Motor command failed:', error);
            remoteFeedback(null, 'Motor command failed: ' + error.message);
            loadStatus();
            throw error;
        });
}

function setMotorSpeed(value) {
    // Slider changes only take effect while the motor is running
    if (!motorIsRunning) return;

    const speed = parseInt(value);
    if (speed === 0) {
        toggleMotor();
        return;
    }
    sendMotorCommand({ enabled: true, speed: speed }, 'Set speed to ' + speed + '%').catch(() => {});
}

function toggleMotor() {
    if (motorIsRunning) {
        sendMotorCommand({ enabled: false, speed: 0 }, 'Motor stopped')
            .then(() => setSpeedUi(0))
            .catch(() => {});
        return;
    }

    let speed = parseInt((document.getElementById('motorSpeedSlider') || {}).value) || 0;
    if (speed === 0) {
        speed = 10; // Default start speed
        setSpeedUi(speed);
    }
    sendMotorCommand({ enabled: true, speed: speed }, 'Motor started at ' + speed + '%').catch(() => {});
}

function emergencyStop() {
    sendMotorCommand({ enabled: false, action: 'emergency_stop' }, 'EMERGENCY STOP activated')
        .then(() => {
            setSpeedUi(0);
            setText('remoteMotorStatus', 'EMERGENCY STOP');
            remoteFeedback(null, '');
            setText('remoteControlStatus', 'Emergency stop activated!');
            setTimeout(() => setText('remoteControlStatus', ''), 5000);
        })
        .catch(error => {
            alert('EMERGENCY STOP FAILED: ' + error.message + '\nUse the buttons on the scooter.');
        });
}

function toggleLamp() {
    setLampLevel(lampLevelNow > 0 ? 0 : 1);
}

// Settings Functions
const intFields = ['speedSteps', 'standbyDelaySeconds', 'batteryPowerMax', 'speedUpTimeMs', 'speedDownTimeMs',
    'maxTimeOverloadedMs', 'cellsInSeries', 'ledBarNum', 'ledFrequency',
    'lampMaxLevels', 'apAutoOffMinutes', 'logLevel', 'standbyBlinkStartMinutes', 'standbyBlinkDurationSeconds',
    'humidityWarnPercent', 'humidityWarnDelaySeconds'];
const floatFields = ['minSpeedPercent', 'maxSpeedRpm', 'jamMin', 'jamDetectionThreshold'];
const textFields = ['wifiSSID', 'wifiPassword', 'staSSID', 'staPassword'];
const boolFields = ['apManualOverride', 'beeperEnabled'];

function saveDPVSettings() {
    const form = document.getElementById('settingsForm');
    if (!form) {
        alert('Error: Settings form not found!');
        return;
    }
    // Uses the min/max limits of the form fields
    if (!form.reportValidity()) {
        showSettingsStatus('Please correct the highlighted value.', '#f44336', 5000);
        return;
    }
    // The access point does not start with an empty SSID or a 1-7 character password
    if (document.getElementById('wifiSSID').value.trim() === '') {
        showSettingsStatus('The WiFi SSID must not be empty.', '#f44336', 5000);
        return;
    }
    const wifiPassword = document.getElementById('wifiPassword').value;
    if (wifiPassword.length > 0 && wifiPassword.length < 8) {
        showSettingsStatus('The WiFi password needs at least 8 characters.', '#f44336', 5000);
        return;
    }

    const settings = {};
    intFields.forEach(id => settings[id] = parseInt(document.getElementById(id).value));
    Object.keys(ledBarSliderLimits).forEach(id => {
        settings[id] = Number(document.getElementById(id).dataset.rawValue);
    });
    floatFields.forEach(id => settings[id] = parseFloat(document.getElementById(id).value));
    textFields.forEach(id => settings[id] = document.getElementById(id).value);
    boolFields.forEach(id => settings[id] = document.getElementById(id).checked);

    // Level 0 is OFF; sliders hold Level 1..N in percent, the device expects PWM 0-255
    settings.lampBrightness = [0];
    document.querySelectorAll('#lampBrightnessContainer input[type="range"]').forEach(input => {
        settings.lampBrightness.push(Math.round((parseInt(input.value) / 100) * 255));
    });
    while (settings.lampBrightness.length < settings.lampMaxLevels) {
        settings.lampBrightness.push(0);
    }
    settings.lampBrightness = settings.lampBrightness.slice(0, settings.lampMaxLevels);

    showSettingsStatus('Saving settings...', '#b0b0b0');

    postJson('/api/settings', settings)
        .then(data => {
            if (data && data.success) {
                showSettingsStatus('Settings saved successfully!', '#4caf50', 3000);
                generateLampLevels();
            } else {
                showSettingsStatus('Error saving settings: ' + ((data && data.error) || 'Unknown error'), '#f44336');
            }
        })
        .catch(error => {
            console.error('Error saving settings:', error);
            showSettingsStatus('Error saving settings: ' + error.message, '#f44336');
        });
}

function restoreDefaultSettings() {
    if (!confirm('Are you sure you want to restore default settings? All custom settings will be lost.')) return;
    postJson('/api/settings/restore')
        .then(data => {
            if (data && data.success) {
                showSettingsStatus('Default settings restored.', '#4caf50', 3000);
                loadDPVSettings();
                generateLampLevels();
            } else {
                alert('Error restoring default settings: ' + ((data && data.error) || 'Unknown error'));
            }
        })
        .catch(error => {
            console.error('Error restoring default settings:', error);
            alert('Error restoring default settings: ' + error.message);
        });
}

function rebootSystem() {
    if (!confirm('Are you sure you want to reboot the system? This will disconnect you temporarily.')) return;
    postJson('/api/reboot')
        .then(data => {
            if (!data || !data.success) {
                alert('Error rebooting system: ' + ((data && data.error) || 'Unknown error'));
                return;
            }
            let countdown = 10;
            const tick = () => showSettingsStatus('System rebooting... Reconnect in ' + countdown + ' seconds', '#ff9800');
            tick();
            const interval = setInterval(() => {
                countdown--;
                if (countdown > 0) {
                    tick();
                } else {
                    clearInterval(interval);
                    showSettingsStatus('Attempting to reconnect...', '#ff9800');
                    setTimeout(() => window.location.reload(), 1000);
                }
            }, 1000);
        })
        .catch(error => {
            console.error('Error rebooting system:', error);
            alert('Error rebooting system: ' + error.message);
        });
}

// Restart into the VESC bridge mode (VESC Tool over WiFi, TCP port 65102)
function startVescBridge() {
    const host = window.location.hostname || '4.3.2.1';
    const msg = 'Start the VESC bridge?\n\n' +
        'The device restarts and then runs ONLY the WiFi bridge to the VESC:\n' +
        '- no motor control, buttons, leak detection, logging or web UI\n' +
        '- the VESC Tool has full access, including motor commands\n' +
        '- do not update the VESC firmware over WiFi (a dropped connection can brick the VESC)\n\n' +
        'Connect the VESC Tool via TCP to ' + host + ', port 65102,\n' +
        'or via USB: serial port of the ESP (CP210x), 115200 baud.\n' +
        'Switch the device off and on to return to normal mode.';
    if (!confirm(msg)) return;
    postJson('/api/vesc-bridge')
        .then(data => {
            if (data && data.success) {
                alert('VESC bridge is starting.\nVESC Tool: TCP ' + host + ':' + data.port +
                    ' or USB serial (115200 baud)' +
                    '\nLED bar: cyan blinking = waiting, cyan steady = connected.');
            } else {
                alert('VESC bridge not started: ' + ((data && data.error) || 'Unknown error'));
            }
        })
        .catch(error => {
            console.error('Error starting VESC bridge:', error);
            alert('VESC bridge not started: ' + error.message);
        });
}

function exportSettings() {
    fetchJson('/api/settings')
        .then(settings => {
            const blob = new Blob([JSON.stringify(settings, null, 2)], { type: 'application/json' });
            downloadBlob(blob, 'dpv_settings.json');
        })
        .catch(error => {
            console.error('Error exporting settings:', error);
            alert('Error exporting settings: ' + error.message);
        });
}

function importSettings() {
    const fileInput = document.getElementById('settingsFileInput');
    if (fileInput) {
        fileInput.value = ''; // Allow importing the same file again
        fileInput.click();
    } else {
        alert('Error: Settings file input not found!');
    }
}

function handleSettingsFile(event) {
    const file = event.target.files[0];
    if (!file) return;

    const reader = new FileReader();
    reader.onload = function(e) {
        let settings;
        try {
            settings = JSON.parse(e.target.result);
        } catch (error) {
            alert('Error parsing settings file: ' + error.message);
            return;
        }
        if (!settings || typeof settings !== 'object' || Array.isArray(settings)) {
            alert('Error: the file does not contain a settings object.');
            return;
        }
        if (!confirm('Are you sure you want to import these settings? Current settings will be overwritten.')) return;
        postJson('/api/settings', settings)
            .then(data => {
                if (data && data.success) {
                    showSettingsStatus('Settings imported successfully.', '#4caf50', 3000);
                    loadDPVSettings();
                    generateLampLevels();
                } else {
                    alert('Error importing settings: ' + ((data && data.error) || 'Unknown error'));
                }
            })
            .catch(error => {
                console.error('Error importing settings:', error);
                alert('Error importing settings: ' + error.message);
            });
    };
    reader.readAsText(file);
}

// Lamp level radio buttons (remote tab)
function generateLampLevels() {
    const container = document.getElementById('lampLevelRadios');
    if (!container) return;
    fetchJson('/api/settings')
        .then(settings => {
            const maxLevels = settings.lampMaxLevels || 5;
            const brightness = Array.isArray(settings.lampBrightness) ? settings.lampBrightness : [];
            container.innerHTML = '';

            // Level 0 (OFF) is handled by the toggle button
            for (let i = 1; i < maxLevels; i++) {
                const levelDiv = document.createElement('div');
                levelDiv.className = 'lamp-level-option';

                const radio = document.createElement('input');
                radio.type = 'radio';
                radio.name = 'lampLevel';
                radio.id = 'lampLevel' + i;
                radio.value = i.toString();
                radio.onchange = () => setLampLevel(i);

                const label = document.createElement('label');
                label.htmlFor = 'lampLevel' + i;
                label.textContent = `Level ${i} (${pwmToPercent(brightness[i])}%)`;

                levelDiv.appendChild(radio);
                levelDiv.appendChild(label);
                container.appendChild(levelDiv);
            }
            renderLampState(lampLevelNow);
        })
        .catch(error => {
            console.error('Error loading lamp levels:', error);
        });
}

function setLampLevel(level) {
    postJson('/api/lamp', { level: parseInt(level) })
        .then(reply => {
            lampLevelNow = reply && reply.level !== undefined ? reply.level : parseInt(level);
            renderLampState(lampLevelNow);
            remoteFeedback(lampLevelNow > 0 ? 'Lamp set to level ' + lampLevelNow : 'Lamp turned OFF', '');
        })
        .catch(error => {
            console.error('Error setting lamp level:', error);
            remoteFeedback(null, 'Lamp command failed: ' + error.message);
        });
}

function updateSessionFilter() {
    const select = document.getElementById('sessionSelect');
    selectedSession = select.value;
    resetChartZoom(false);
    loadChartData();
}

function refreshChart() {
    loadChartData();
}

function deleteAllSessions() {
    if (!confirm('Are you sure you want to delete all sessions? This cannot be undone.')) return;
    postJson('/api/delete-all-sessions')
        .then(data => {
            if (data && data.success) {
                alert(`Successfully deleted ${data.deleted} sessions`);
                loadSessionList();
            } else {
                alert('Error deleting sessions: ' + ((data && data.error) || 'Unknown error'));
            }
        })
        .catch(error => {
            console.error('Error deleting sessions:', error);
            alert('Error deleting sessions: ' + error.message);
        });
}

function sessionCsvName(session) {
    return session.number ? 'session_' + session.number + '.csv' : session.key.replace('.bin', '.csv');
}

// Complete session as one CSV: the device streams every part, the header is kept once and the
// comment lines (skipped rows, limits) are moved to the end
async function fetchSessionCsv(session) {
    const parts = session.parts.filter(p => p.datapoints > 0);
    if (!parts.length) throw new Error('No data');
    let header = '';
    const rows = [];
    const notes = [];
    for (const part of parts) {
        const response = await fetch(`/api/sessions/${part.filename}/csv`);
        if (!response.ok) throw new Error('HTTP ' + response.status);
        const lines = (await response.text()).split(/\r?\n/);
        lines.forEach((line, i) => {
            if (i === 0) {
                header = header || line;
            } else if (line.startsWith('#')) {
                notes.push(parts.length > 1 ? line + ' (' + part.filename + ')' : line);
            } else if (line) {
                rows.push(line);
            }
        });
    }
    return [header, ...rows, ...notes].join('\r\n') + '\r\n';
}

function exportCurrentViewAsCSV() {
    const session = findSession(selectedSession);
    if (!session) {
        alert('No session selected');
        return;
    }
    const filename = sessionCsvName(session);

    fetchSessionCsv(session)
        .then(csv => downloadBlob(new Blob([csv], { type: 'text/csv' }), filename))
        .catch(error => {
            console.error('Error exporting session CSV:', error);
            alert('Error exporting session data. Falling back to the data shown in the chart.');
            const cleanData = allDataPoints.filter(item =>
                item.batteryVoltage > 20 &&
                (item.leftButton === 0 || item.leftButton === 1) &&
                (item.rightButton === 0 || item.rightButton === 1) &&
                (item.beeperEnabled === 0 || item.beeperEnabled === 1) &&
                (item.beeperActive === 0 || item.beeperActive === 1));
            if (cleanData.length > 0) {
                exportToCSV(cleanData, filename);
            } else {
                alert('No valid data points available for export.');
            }
        });
}

async function exportAllSessionsAsZip() {
    const sessions = (availableSessions || []).filter(s => s.datapoints > 0);
    if (sessions.length === 0) {
        alert('No sessions available');
        return;
    }
    if (typeof JSZip === 'undefined') {
        alert('ZIP library not loaded');
        return;
    }

    const zip = new JSZip();
    const failed = [];
    const info = document.getElementById('sessionDurationInfo');
    // One request at a time: the device handles a single client connection per loop
    for (let i = 0; i < sessions.length; i++) {
        const session = sessions[i];
        if (info) info.textContent = `Exporting ${i + 1}/${sessions.length}...`;
        try {
            zip.file(sessionCsvName(session), await fetchSessionCsv(session));
        } catch (error) {
            console.error('Error exporting session ' + session.key + ':', error);
            failed.push(session.label);
        }
    }
    updateSessionDurationInfo();

    if (failed.length === sessions.length) {
        alert('Export failed for all sessions.');
        return;
    }
    const content = await zip.generateAsync({ type: 'blob' });
    downloadBlob(content, 'dpv_sessions.zip');
    if (failed.length) {
        alert('Some sessions could not be exported:\n' + failed.join('\n'));
    }
}

// Data filter categories for quick filtering
const dataCategories = {
    main: chartSeries.filter(s => s.axis !== 'boolean').map(s => s.label),
    boolean: chartSeries.filter(s => s.axis === 'boolean').map(s => s.label)
};

// Show/hide chart datasets
function applyDataFilter(filterType) {
    const chart = charts.combinedChart;
    if (!chart) return;

    let datasetsToShow;
    switch (filterType) {
        case 'main':
            datasetsToShow = dataCategories.main;
            break;
        case 'boolean':
            datasetsToShow = dataCategories.boolean;
            break;
        case 'all':
            datasetsToShow = [...dataCategories.main, ...dataCategories.boolean];
            break;
        case 'none':
            datasetsToShow = [];
            break;
        default:
            console.warn('Unknown filter type:', filterType);
            return;
    }

    chart.data.datasets.forEach((dataset, i) => {
        chart.setDatasetVisibility(i, datasetsToShow.includes(dataset.label));
    });
    chart.update('none');
}

// Toggle between single-line and multi-line tooltip modes
function toggleTooltipMode() {
    const chart = charts.combinedChart;
    if (!chart) return;

    const toggle = document.getElementById('tooltipModeToggle');
    if (toggle.checked) {
        chart.options.interaction.mode = 'index';
        chart.options.interaction.intersect = false;
        setText('tooltipModeLabel', 'All Data');
    } else {
        chart.options.interaction.mode = 'nearest';
        chart.options.interaction.intersect = true;
        setText('tooltipModeLabel', 'Single Line');
    }
    chart.update('none');
}

// Toggle auto-zoom for live data
function toggleAutoZoom() {
    autoZoomEnabled = document.getElementById('autoZoomToggle').checked;
    const label = document.getElementById('autoZoomLabel');
    label.textContent = autoZoomEnabled ? 'ON' : 'OFF';
    label.style.color = autoZoomEnabled ? '#4fc3f7' : '#b0b0b0';
    resetChartZoom();
}

function resetLeakAlarmRequest(url, name) {
    if (!confirm('Reset the stored ' + name + ' leak alarm? Only do this after checking the housing for water.')) return;
    postJson(url)
        .then(data => {
            if (data && data.success) {
                loadStatus();
            } else {
                alert('Failed to reset ' + name + ' leak alarm: ' + ((data && data.error) || 'Unknown error'));
            }
        })
        .catch(error => {
            console.error('Error resetting ' + name + ' leak alarm:', error);
            alert('Error resetting ' + name + ' leak alarm: ' + error.message);
        });
}

function resetFrontLeakAlarm() {
    resetLeakAlarmRequest('/api/leak-alarm/reset-front', 'front');
}

function resetBackLeakAlarm() {
    resetLeakAlarmRequest('/api/leak-alarm/reset-back', 'back');
}

function resetLeakAlarm() {
    resetLeakAlarmRequest('/api/leak-alarm/reset', 'all');
}
