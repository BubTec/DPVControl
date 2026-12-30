// Translations of the web UI. Every entry is key: [English, German].
// HTML: data-i18n="key" (text) and data-i18n-title="key" (tooltip); the text in the HTML file is
// the English fallback. JavaScript: t('key', { param: value }) or setT('elementId', 'key', params).
// test/test_i18n.js checks that all keys exist and that the HTML fallback matches.
const LANGUAGES = ['en', 'de'];
const LANGUAGE_STORAGE_KEY = 'dpv_language';

const i18n = {
    // Page and tabs
    pageTitle: ['DPVControl Web Interface', 'DPVControl Weboberfläche'],
    connecting: ['Connecting...', 'Verbinde...'],
    connected: ['Connected – last update {time}', 'Verbunden – letzte Aktualisierung {time}'],
    disconnected: ['No connection to the device – retrying every {seconds} s',
        'Keine Verbindung zum Gerät – neuer Versuch alle {seconds} s'],
    tabStatus: ['Status', 'Status'],
    tabCharts: ['Charts', 'Diagramme'],
    tabRemote: ['Remote Control', 'Fernbedienung'],
    tabSettings: ['Settings', 'Einstellungen'],
    tabInfo: ['Info', 'Info'],
    tabLoadError: ['Error loading this page. Reload to retry.',
        'Fehler beim Laden dieser Seite. Zum Wiederholen neu laden.'],
    loading: ['Loading...', 'Lädt...'],
    unknownError: ['Unknown error', 'Unbekannter Fehler'],
    noConnection: ['No connection to the device', 'Keine Verbindung zum Gerät'],
    on: ['ON', 'AN'],
    off: ['OFF', 'AUS'],

    // Status tab
    systemStatus: ['System Status', 'Systemstatus'],
    uptimeLabel: ['Uptime:', 'Laufzeit seit Start:'],
    totalUptimeLabel: ['Total Uptime:', 'Betriebszeit gesamt:'],
    dataPointsLabel: ['Data Points:', 'Messpunkte:'],
    batteryVoltageLabel: ['Battery Voltage:', 'Akkuspannung:'],
    motorTemperatureLabel: ['Motor Temperature:', 'Motortemperatur:'],
    mosfetTemperatureLabel: ['MOSFET Temperature:', 'MOSFET-Temperatur:'],
    ambientTemperatureLabel: ['Ambient Temperature:', 'Umgebungstemperatur:'],
    humidityLabel: ['Humidity:', 'Luftfeuchtigkeit:'],
    inputCurrentLabel: ['Input Current:', 'Eingangsstrom:'],
    motorCurrentLabel: ['Motor Current:', 'Motorstrom:'],
    erpmLabel: ['eRPM:', 'eRPM:'],
    dutyCycleLabel: ['Duty Cycle:', 'Duty-Cycle:'],
    vescFaultLabel: ['VESC Fault:', 'VESC-Fehler:'],
    batteryLevelLabel: ['Battery Level:', 'Akkustand:'],
    storageLabel: ['Storage:', 'Speicher:'],
    storageUsed: ['{used} KB of {total} KB used ({percent} %)', '{used} KB von {total} KB belegt ({percent} %)'],
    waterSensorFrontLabel: ['Water Sensor Front (now):', 'Wassersensor vorne (aktuell):'],
    waterSensorBackLabel: ['Water Sensor Back (now):', 'Wassersensor hinten (aktuell):'],
    leakStoredFrontLabel: ['Stored Leak Alarm Front:', 'Gespeicherter Leckalarm vorne:'],
    leakStoredBackLabel: ['Stored Leak Alarm Back:', 'Gespeicherter Leckalarm hinten:'],
    reset: ['Reset', 'Zurücksetzen'],
    humidityTailLabel: ['Humidity Tail:', 'Feuchtigkeit im Heck:'],
    leftButtonLabel: ['Left Button:', 'Linke Taste:'],
    rightButtonLabel: ['Right Button:', 'Rechte Taste:'],
    lampLevelLabel: ['Lamp Level:', 'Lampenstufe:'],
    beeperLabel: ['Beeper:', 'Piepser:'],
    ok: ['OK', 'OK'],
    wet: ['WET', 'NASS'],
    leak: ['LEAK', 'LECK'],
    high: ['HIGH', 'HOCH'],
    unavailable: ['Unavailable', 'Nicht verfügbar'],
    lastFault: ['{state}, last: {name} ({code})', '{state}, letzter: {name} ({code})'],
    pressed: ['PRESSED', 'GEDRÜCKT'],
    released: ['RELEASED', 'LOSGELASSEN'],
    level: ['Level {level}', 'Stufe {level}'],
    enabled: ['Enabled', 'Aktiviert'],
    disabled: ['Disabled', 'Deaktiviert'],

    // Alarm banner
    alertLeakFront: ['LEAK: water detected front!', 'WASSEREINBRUCH: Wasser vorne erkannt!'],
    alertLeakBack: ['LEAK: water detected back!', 'WASSEREINBRUCH: Wasser hinten erkannt!'],
    alertLeakBoth: ['LEAK: water detected front and back!', 'WASSEREINBRUCH: Wasser vorne und hinten erkannt!'],
    alertLeakStored: ['Stored leak alarm – check the housing, then reset it on the Status tab.',
        'Gespeicherter Leckalarm – Gehäuse prüfen, dann im Tab „Status“ zurücksetzen.'],
    alertVescFault: ['VESC fault: {name} ({code})', 'VESC-Fehler: {name} ({code})'],
    alertHumidity: ['High humidity in the tail.', 'Hohe Luftfeuchtigkeit im Heck.'],
    alertLoggingPaused: ['Logging paused – device storage full or unavailable. Delete old sessions.',
        'Aufzeichnung pausiert – Gerätespeicher voll oder nicht verfügbar. Alte Sessions löschen.'],

    // Leak alarm reset
    sideFront: ['front', 'vorne'],
    sideBack: ['back', 'hinten'],
    sideAll: ['all', 'alle'],
    confirmResetLeak: ['Reset the stored leak alarm ({side})? Only do this after checking the housing for water.',
        'Gespeicherten Leckalarm ({side}) zurücksetzen? Nur ausführen, wenn das Gehäuse auf Wasser geprüft wurde.'],
    resetLeakFailed: ['Failed to reset the leak alarm ({side}): {error}',
        'Leckalarm ({side}) konnte nicht zurückgesetzt werden: {error}'],

    // Charts tab
    dataVisualization: ['Data Visualization', 'Datenanzeige'],
    sessionLabel: ['Session:', 'Session:'],
    refresh: ['Refresh', 'Aktualisieren'],
    resetZoom: ['Reset Zoom', 'Zoom zurücksetzen'],
    resetZoomHint: ['Undo zoom and pan (mouse wheel / pinch zooms, drag pans)',
        'Zoom und Verschieben aufheben (Mausrad / zwei Finger zoomen, Ziehen verschiebt)'],
    deleteAllSessions: ['Delete All Sessions', 'Alle Sessions löschen'],
    graphOptions: ['Graph Options:', 'Diagrammoptionen:'],
    mainData: ['Main Data', 'Hauptdaten'],
    booleanValues: ['Boolean Values', 'Ein/Aus-Werte'],
    showAll: ['Show All', 'Alle anzeigen'],
    hideAll: ['Hide All', 'Alle ausblenden'],
    liveAutoZoom: ['Live Auto-Zoom:', 'Live-Auto-Zoom:'],
    tooltipMode: ['Tooltip Mode:', 'Tooltip-Modus:'],
    tooltipSingle: ['Single Line', 'Einzelne Linie'],
    tooltipAll: ['All Data', 'Alle Daten'],
    exportSession: ['Export Complete Session as CSV', 'Komplette Session als CSV exportieren'],
    exportAllSessions: ['Export All Sessions as CSV', 'Alle Sessions als CSV exportieren'],
    axisRuntime: ['Runtime (hh:mm:ss)', 'Laufzeit (hh:mm:ss)'],
    axisVoltage: ['Voltage (V)', 'Spannung (V)'],
    axisCurrent: ['Current (A)', 'Strom (A)'],
    axisTemperature: ['Temperature (°C)', 'Temperatur (°C)'],
    axisPercent: ['Percent (%)', 'Prozent (%)'],
    axisRpm: ['eRPM', 'eRPM'],
    axisBoolean: ['Boolean (0/1)', 'Ein/Aus (0/1)'],
    seriesBatteryVoltage: ['Battery Voltage (V)', 'Akkuspannung (V)'],
    seriesCurrent: ['Current (A)', 'Strom (A)'],
    seriesMotorTemp: ['Motor Temp (°C)', 'Motortemp. (°C)'],
    seriesAmbientTemp: ['Ambient Temp (°C)', 'Umgebungstemp. (°C)'],
    seriesHumidity: ['Humidity (%)', 'Luftfeuchtigkeit (%)'],
    seriesErpm: ['eRPM', 'eRPM'],
    seriesDutyCycle: ['Duty Cycle (%)', 'Duty-Cycle (%)'],
    seriesMosfetTemp: ['MOSFET Temp (°C)', 'MOSFET-Temp. (°C)'],
    seriesMotorCurrent: ['Motor Current (A)', 'Motorstrom (A)'],
    seriesBatteryLevel: ['Battery Level (%)', 'Akkustand (%)'],
    seriesBeeper: ['Beeper Active', 'Piepser aktiv'],
    seriesLeftButton: ['Left Button', 'Linke Taste'],
    seriesRightButton: ['Right Button', 'Rechte Taste'],
    seriesLeakFront: ['Leak Sensor Front', 'Lecksensor vorne'],
    seriesLeakBack: ['Leak Sensor Back', 'Lecksensor hinten'],
    seriesLeakStored: ['Leak Alarm Persistent', 'Leckalarm gespeichert'],
    seriesLedBrightness: ['LED Brightness (%)', 'LED-Helligkeit (%)'],
    seriesVescFault: ['VESC Fault', 'VESC-Fehler'],
    sessionName: ['Session {number}', 'Session {number}'],
    sessionLive: ['Live', 'Live'],
    sessionTruncated: ['truncated', 'gekürzt'],
    noData: ['No data', 'Keine Daten'],
    sessionInfo: ['Duration {duration}, {count} points', 'Dauer {duration}, {count} Messpunkte'],
    sessionInfoLive: ['Live, duration {duration}, {count} points', 'Live, Dauer {duration}, {count} Messpunkte'],
    confirmDeleteSessions: ['Are you sure you want to delete all sessions? This cannot be undone.',
        'Wirklich alle Sessions löschen? Das kann nicht rückgängig gemacht werden.'],
    sessionsDeleted: ['Successfully deleted {count} sessions', '{count} Sessions gelöscht'],
    deleteSessionsFailed: ['Error deleting sessions: {error}', 'Fehler beim Löschen der Sessions: {error}'],
    noDataToExport: ['No data to export', 'Keine Daten zum Exportieren'],
    noSessionSelected: ['No session selected', 'Keine Session ausgewählt'],
    exportFallback: ['Error exporting session data. Falling back to the data shown in the chart.',
        'Fehler beim Exportieren der Session. Stattdessen werden die Daten aus dem Diagramm verwendet.'],
    noValidData: ['No valid data points available for export.', 'Keine gültigen Messpunkte zum Exportieren vorhanden.'],
    noSessions: ['No sessions available', 'Keine Sessions vorhanden'],
    zipMissing: ['ZIP library not loaded', 'ZIP-Bibliothek nicht geladen'],
    exporting: ['Exporting {current}/{total}...', 'Exportiere {current}/{total}...'],
    exportAllFailed: ['Export failed for all sessions.', 'Export aller Sessions fehlgeschlagen.'],
    exportSomeFailed: ['Some sessions could not be exported:\n{sessions}',
        'Einige Sessions konnten nicht exportiert werden:\n{sessions}'],

    // Remote control tab
    warningLabel: ['Warning:', 'Warnung:'],
    remoteWarning: ['Use remote control carefully. Ensure propeller area is clear before starting motor.',
        'Fernbedienung vorsichtig verwenden. Vor dem Motorstart sicherstellen, dass der Propellerbereich frei ist.'],
    remoteAutoStop: ['The motor stops automatically if this page has no connection to the scooter for 5 seconds (e.g. WiFi lost, browser closed or phone locked).',
        'Der Motor stoppt automatisch, wenn diese Seite 5 Sekunden lang keine Verbindung zum Scooter hat (z. B. WLAN verloren, Browser geschlossen oder Handy gesperrt).'],
    motorControl: ['Motor Control', 'Motorsteuerung'],
    startMotor: ['START MOTOR', 'MOTOR STARTEN'],
    stopMotor: ['STOP MOTOR', 'MOTOR STOPPEN'],
    motorSpeedLabel: ['Motor Speed:', 'Motorgeschwindigkeit:'],
    emergencyStop: ['🛑 EMERGENCY STOP', '🛑 NOT-STOPP'],
    lampControl: ['Front Lamp Control', 'Frontlampe'],
    lampOn: ['💡 LAMP ON', '💡 LAMPE AN'],
    lampOff: ['💡 LAMP OFF', '💡 LAMPE AUS'],
    brightnessLevelLabel: ['Brightness Level:', 'Helligkeitsstufe:'],
    controlStatus: ['Control Status', 'Steuerungsstatus'],
    motorStatusLabel: ['Motor Status:', 'Motorstatus:'],
    currentSpeedLabel: ['Current Speed:', 'Aktuelle Geschwindigkeit:'],
    lampStatusLabel: ['Lamp Status:', 'Lampenstatus:'],
    lastCommandLabel: ['Last Command:', 'Letzter Befehl:'],
    running: ['RUNNING', 'LÄUFT'],
    stopped: ['STOPPED', 'GESTOPPT'],
    emergencyStopState: ['EMERGENCY STOP', 'NOT-STOPP'],
    lampOnLevel: ['ON (Level {level})', 'AN (Stufe {level})'],
    levelPercent: ['Level {level} ({percent}%)', 'Stufe {level} ({percent}%)'],
    motorStoppedByDevice: ['Motor stopped by the device', 'Motor vom Gerät gestoppt'],
    motorStoppedReason: ['The motor was stopped (connection lost or stopped at the scooter).',
        'Der Motor wurde gestoppt (Verbindung verloren oder am Scooter gestoppt).'],
    motorCommandFailed: ['Motor command failed: {error}', 'Motorbefehl fehlgeschlagen: {error}'],
    motorStep: [' (step {step})', ' (Stufe {step})'],
    speedSet: ['Set speed to {speed}%{step}', 'Geschwindigkeit auf {speed}% gesetzt{step}'],
    motorStopped: ['Motor stopped', 'Motor gestoppt'],
    motorStarted: ['Motor started at {speed}%{step}', 'Motor mit {speed}% gestartet{step}'],
    emergencyStopCommand: ['EMERGENCY STOP activated', 'NOT-STOPP ausgelöst'],
    emergencyStopDone: ['Emergency stop activated!', 'Not-Stopp ausgelöst!'],
    emergencyStopFailed: ['EMERGENCY STOP FAILED: {error}\nUse the buttons on the scooter.',
        'NOT-STOPP FEHLGESCHLAGEN: {error}\nTasten am Scooter verwenden.'],
    lampSet: ['Lamp set to level {level}', 'Lampe auf Stufe {level} gesetzt'],
    lampTurnedOff: ['Lamp turned OFF', 'Lampe ausgeschaltet'],
    lampCommandFailed: ['Lamp command failed: {error}', 'Lampenbefehl fehlgeschlagen: {error}'],

    // Settings tab: buttons
    dpvSettings: ['DPV Settings', 'DPV-Einstellungen'],
    reload: ['Reload', 'Neu laden'],
    saveSettings: ['Save Settings', 'Einstellungen speichern'],
    restoreDefaults: ['Restore Defaults', 'Werkseinstellungen'],
    rebootSystem: ['🔄 Reboot System', '🔄 System neu starten'],
    vescBridge: ['VESC Bridge', 'VESC-Bridge'],
    vescBridgeHint: ['Restart into maintenance mode for the VESC Tool (Wi-Fi TCP port 65102 or USB serial 115200 baud).',
        'Neustart in den Wartungsmodus für das VESC Tool (WLAN, TCP-Port 65102, oder USB seriell mit 115200 Baud).'],
    exportSettings: ['Export Settings', 'Einstellungen exportieren'],
    importSettings: ['Import Settings', 'Einstellungen importieren'],

    // Settings tab: form
    groupMotor: ['Motor and Speed Settings', 'Motor und Geschwindigkeit'],
    speedStepsLabel: ['Speed Steps:', 'Geschwindigkeitsstufen:'],
    speedStepsHint: ['Number of speed levels available (2-20). More steps = finer speed control. Default: 10',
        'Anzahl der Geschwindigkeitsstufen (2-20). Mehr Stufen = feinere Regelung. Standard: 10'],
    standbyDelayLabel: ['Standby Delay (s):', 'Standby nach (s):'],
    standbyDelayHint: ['Time in seconds before the system enters standby mode when inactive. Default: 60',
        'Zeit ohne Aktivität in Sekunden, bis das System in den Standby geht. Standard: 60'],
    batteryPowerMaxLabel: ['Battery Power Max (A):', 'Max. Batteriestrom (A):'],
    batteryPowerMaxHint: ['Maximum power consumption from battery in amperes. Used for power calculations and safety limits. Default: 40',
        'Maximale Stromaufnahme aus dem Akku in Ampere. Wird für Leistungsberechnung und Sicherheitsgrenzen verwendet. Standard: 40'],
    minSpeedLabel: ['Min Speed Percent:', 'Minimale Geschwindigkeit (Anteil):'],
    minSpeedHint: ['Minimum speed as percentage (0.01-1.0). Lower values allow slower minimum speeds. Default: 0.38',
        'Minimale Geschwindigkeit als Anteil (0.01-1.0). Kleinere Werte erlauben langsamere Fahrt. Standard: 0.38'],
    maxSpeedLabel: ['Max Speed eRPM:', 'Maximale Drehzahl (eRPM):'],
    maxSpeedHint: ['Maximum electrical RPM of the motor. Higher values = higher top speed. Typical range: 3000-20000 eRPM. Default: 15800',
        'Maximale elektrische Drehzahl des Motors. Höhere Werte = höhere Endgeschwindigkeit. Üblicher Bereich: 3000-20000 eRPM. Standard: 15800'],
    speedUpLabel: ['Speed Up Time (ms):', 'Beschleunigungszeit (ms):'],
    speedUpHint: ['Time in milliseconds for motor to accelerate between speed steps. Higher = smoother acceleration. Default: 3000',
        'Zeit in Millisekunden, in der der Motor zwischen Geschwindigkeitsstufen beschleunigt. Höher = sanfter. Standard: 3000'],
    speedDownLabel: ['Speed Down Time (ms):', 'Bremszeit (ms):'],
    speedDownHint: ['Time in milliseconds for motor to decelerate between speed steps. Higher = smoother deceleration. Default: 500',
        'Zeit in Millisekunden, in der der Motor zwischen Geschwindigkeitsstufen langsamer wird. Höher = sanfter. Standard: 500'],
    maxOverloadLabel: ['Max Time Overloaded (ms):', 'Max. Überlastzeit (ms):'],
    maxOverloadHint: ['Maximum time motor can be overloaded before protection kicks in. Safety feature to prevent damage. Default: 5000',
        'Maximale Zeit, die der Motor überlastet sein darf, bevor der Schutz eingreift. Sicherheitsfunktion gegen Schäden. Standard: 5000'],
    groupJam: ['Jam Detection Settings', 'Blockiererkennung'],
    jamMinLabel: ['Jam Min:', 'Jam-Minimum:'],
    jamMinHint: ['Minimum current threshold for jam detection. Lower values = more sensitive jam detection. Default: 0.2',
        'Minimale Stromschwelle für die Blockiererkennung. Kleinere Werte = empfindlicher. Standard: 0.2'],
    jamThresholdLabel: ['Jam Detection Threshold:', 'Jam-Schwelle:'],
    jamThresholdHint: ['Current threshold above which jam protection activates. Higher values = less sensitive. Default: 0.5',
        'Stromschwelle, ab der der Blockierschutz auslöst. Höhere Werte = unempfindlicher. Standard: 0.5'],
    groupBattery: ['Battery Settings', 'Akku'],
    cellsLabel: ['Cells in Series:', 'Zellen in Serie:'],
    cellsHint: ['Number of battery cells connected in series. Used for voltage calculations and battery level estimation. Default: 13',
        'Anzahl der in Serie geschalteten Akkuzellen. Wird für Spannungsberechnung und Akkustand verwendet. Standard: 13'],
    groupLedBar: ['LED Bar Settings', 'LED-Leiste'],
    ledBarNumLabel: ['LED Bar Number:', 'Anzahl LEDs:'],
    ledBarNumHint: ['Number of LEDs in the status bar (1-50). More LEDs = finer status display resolution. Default: 10',
        'Anzahl der LEDs in der Statusleiste (1-50). Mehr LEDs = feinere Anzeige. Standard: 10'],
    ledBarBrightnessLabel: ['Active display brightness:', 'Helligkeit der aktiven Anzeige:'],
    ledBarBrightnessHint: ['Brightness for speed, green battery segments, warnings and status displays.',
        'Helligkeit für Geschwindigkeit, grüne Akkusegmente, Warnungen und Statusanzeigen.'],
    ledBarZeroNote: ['At 0%, visual leak and humidity warnings are off.',
        'Bei 0% sind die optischen Leck- und Feuchtewarnungen aus.'],
    ledBarSecondLabel: ['Background & standby brightness:', 'Helligkeit Hintergrund & Standby:'],
    ledBarSecondHint: ['Brightness for standby and the red battery background.',
        'Helligkeit für Standby und den roten Akku-Hintergrund.'],
    ledBarLegacy: ["Existing value {value} exceeds this slider's limit and is preserved until you move it.",
        'Der vorhandene Wert {value} liegt über dem Reglerbereich und bleibt erhalten, bis der Regler bewegt wird.'],
    groupLamp: ['Front Lamp Settings', 'Frontlampe'],
    lampLevelsLabel: ['Number of Lamp Levels:', 'Anzahl der Lampenstufen:'],
    lampLevelsHint: ['Number of brightness levels for front lamp (2-10). More levels = finer brightness control. Default: 5 (4 brightness levels + OFF). Default brightness levels: Level 1=24%, Level 2=47%, Level 3=71%, Level 4=100%',
        'Anzahl der Helligkeitsstufen der Frontlampe (2-10). Mehr Stufen = feinere Regelung. Standard: 5 (4 Helligkeitsstufen + AUS). Standardhelligkeiten: Stufe 1=24%, Stufe 2=47%, Stufe 3=71%, Stufe 4=100%'],
    ledFrequencyLabel: ['LED Frequency:', 'LED-Frequenz:'],
    ledFrequencyHint: ['PWM frequency for LED control in Hz (100-10000). Higher frequencies reduce flicker. Default: 960',
        'PWM-Frequenz der LED-Ansteuerung in Hz (100-10000). Höhere Frequenzen verringern Flimmern. Standard: 960'],
    lampLevelBrightness: ['Level {level}:', 'Stufe {level}:'],
    groupWifi: ['WiFi Settings', 'WLAN-Einstellungen'],
    wifiSsidLabel: ['WiFi SSID:', 'WLAN-Name (SSID):'],
    wifiSsidHint: ['WiFi network name for the DPV access point. Change to customize your network name. Default: DPVControl',
        'WLAN-Name des DPV-Access-Points. Kann frei geändert werden. Standard: DPVControl'],
    wifiPasswordLabel: ['WiFi Password:', 'WLAN-Passwort:'],
    wifiPasswordHint: ['WiFi password for the DPV access point. Minimum 8 characters for security. Default: DPVControl',
        'WLAN-Passwort des DPV-Access-Points. Aus Sicherheitsgründen mindestens 8 Zeichen. Standard: DPVControl'],
    groupSta: ['Home Network (STA)', 'Heimnetz (STA)'],
    staSsidLabel: ['STA SSID:', 'Heimnetz-Name (SSID):'],
    staSsidHint: ['Home WiFi SSID. Empty = disabled (AP-only).', 'SSID des Heim-WLANs. Leer = deaktiviert (nur Access Point).'],
    staPasswordLabel: ['STA Password:', 'Heimnetz-Passwort:'],
    staPasswordHint: ['Home WiFi password.', 'Passwort des Heim-WLANs.'],
    apAutoOffLabel: ['WiFi auto-off (min):', 'WLAN automatisch aus (min):'],
    apAutoOffHint: ['Minutes without STA connection before disabling WiFi entirely. 0 = disabled.',
        'Minuten ohne Heimnetz-Verbindung, bis das WLAN ganz abgeschaltet wird. 0 = deaktiviert.'],
    apKeepOnLabel: ['Keep AP on:', 'Access Point aktiv lassen:'],
    apKeepOnHint: ['If enabled, AP stays active even when STA is connected.',
        'Wenn aktiviert, bleibt der Access Point auch bei verbundenem Heimnetz aktiv.'],
    staRebootNote: ['Note: changing STA settings requires a reboot to take effect.',
        'Hinweis: Änderungen am Heimnetz gelten erst nach einem Neustart.'],
    groupSystem: ['System Settings', 'System'],
    beeperEnabledLabel: ['Beeper Enabled:', 'Piepser aktiv:'],
    beeperEnabledHint: ['Enable/disable audio feedback beeps for system status and warnings. Default: enabled',
        'Signaltöne für Systemstatus und Warnungen ein-/ausschalten. Standard: aktiviert'],
    logLevelLabel: ['Log Level:', 'Log-Level:'],
    logLevelHint: ['0=Error, 1=Info, 2=Debug. Default: Info', '0=Fehler, 1=Info, 2=Debug. Standard: Info'],
    logError: ['Error', 'Fehler'],
    logInfo: ['Info', 'Info'],
    logDebug: ['Debug', 'Debug'],
    blinkStartLabel: ['Standby Blink Start (min):', 'Standby-Blinken ab (min):'],
    blinkStartHint: ['Minutes of inactivity before standby blink warning starts. Default: 15',
        'Minuten ohne Aktivität, bis das Standby-Warnblinken beginnt. Standard: 15'],
    blinkDurationLabel: ['Standby Blink Duration (s):', 'Standby-Blinken Dauer (s):'],
    blinkDurationHint: ['Duration of each standby blink warning in seconds. Default: 10',
        'Dauer jedes Standby-Warnblinkens in Sekunden. Standard: 10'],
    humidityWarnLabel: ['Humidity Warning Tail (%RH):', 'Feuchtewarnung Heck (% rF):'],
    humidityWarnHint: ['The tail half of the LED bar blinks blue when the humidity in the tail stays at or above this value. 0 = off, otherwise 50-95. Normal rides stayed below 56 %. Default: 70',
        'Die hintere Hälfte der LED-Leiste blinkt blau, wenn die Feuchtigkeit im Heck dauerhaft bei oder über diesem Wert liegt. 0 = aus, sonst 50-95. Normale Fahrten blieben unter 56 %. Standard: 70'],
    humidityDelayLabel: ['Humidity Warning Delay (s):', 'Verzögerung Feuchtewarnung (s):'],
    humidityDelayHint: ['How long the humidity must stay above the limit before the warning starts, and below limit minus 8 before it ends. 60-1800. Default: 300',
        'Wie lange die Feuchtigkeit über dem Grenzwert liegen muss, bis die Warnung beginnt, und unter Grenzwert minus 8, bis sie endet. 60-1800. Standard: 300'],

    // Settings tab: messages
    settingsLoadFailed: ['Error loading settings: {error}', 'Fehler beim Laden der Einstellungen: {error}'],
    settingsFormMissing: ['Error: Settings form not found!', 'Fehler: Einstellungsformular nicht gefunden!'],
    settingsInvalid: ['Please correct the highlighted value.', 'Bitte den markierten Wert korrigieren.'],
    ssidEmpty: ['The WiFi SSID must not be empty.', 'Der WLAN-Name (SSID) darf nicht leer sein.'],
    passwordTooShort: ['The WiFi password needs at least 8 characters.', 'Das WLAN-Passwort braucht mindestens 8 Zeichen.'],
    settingsSaving: ['Saving settings...', 'Einstellungen werden gespeichert...'],
    settingsSaved: ['Settings saved successfully!', 'Einstellungen gespeichert!'],
    settingsSaveFailed: ['Error saving settings: {error}', 'Fehler beim Speichern der Einstellungen: {error}'],
    confirmRestore: ['Are you sure you want to restore default settings? All custom settings will be lost.',
        'Wirklich die Werkseinstellungen wiederherstellen? Alle eigenen Einstellungen gehen verloren.'],
    settingsRestored: ['Default settings restored.', 'Werkseinstellungen wiederhergestellt.'],
    restoreFailed: ['Error restoring default settings: {error}',
        'Fehler beim Wiederherstellen der Werkseinstellungen: {error}'],
    confirmReboot: ['Are you sure you want to reboot the system? This will disconnect you temporarily.',
        'System wirklich neu starten? Die Verbindung wird dabei kurz unterbrochen.'],
    rebootFailed: ['Error rebooting system: {error}', 'Fehler beim Neustart: {error}'],
    rebooting: ['System rebooting... Reconnect in {seconds} seconds',
        'System startet neu... Verbindung in {seconds} Sekunden'],
    reconnecting: ['Attempting to reconnect...', 'Verbindung wird wiederhergestellt...'],
    confirmBridge: ['Start the VESC bridge?\n\n' +
        'The device restarts into maintenance mode. Use it on land only:\n' +
        '- driving controls, leak detection and logging are unavailable\n' +
        '- the VESC Tool has full access, including motor commands\n' +
        '- do not update the VESC firmware over WiFi (a dropped connection can brick the VESC)\n\n' +
        'Use Wi-Fi discovery in the VESC Tool or TCP port 65102 (current address: {host}),\n' +
        'or via USB: serial port of the ESP (CP210x), 115200 baud.\n' +
        'To return to normal mode, select End maintenance on the maintenance page.',
    'VESC-Bridge starten?\n\n' +
        'Das Gerät startet in den Wartungsmodus. Nur an Land verwenden:\n' +
        '- Fahrsteuerung, Leckerkennung und Aufzeichnung sind deaktiviert\n' +
        '- das VESC Tool hat vollen Zugriff, auch auf Motorbefehle\n' +
        '- VESC-Firmware nicht über WLAN aktualisieren (ein Verbindungsabbruch kann den VESC unbrauchbar machen)\n\n' +
        'Im VESC Tool per WLAN-Suche oder über TCP-Port 65102 verbinden (aktuelle Adresse: {host}),\n' +
        'oder per USB: serieller Port des ESP (CP210x), 115200 Baud.\n' +
        '„Wartung beenden“ auf der Wartungsseite startet den Normalbetrieb.'],
    bridgeStarting: ['VESC bridge is starting.\nUse Wi-Fi discovery, TCP {host}:{port} if the IP stays the same, or USB serial (115200 baud).\nIf the scooter switches networks, open the detected IP in your browser to end maintenance.',
        'VESC-Bridge startet.\nPer WLAN-Suche verbinden, bei gleicher IP per TCP {host}:{port} oder per USB seriell (115200 Baud).\nWenn der Scooter das WLAN wechselt, öffne zum Beenden der Wartung die IP aus der Gerätesuche im Browser.'],
    bridgeFailed: ['VESC bridge not started: {error}', 'VESC-Bridge nicht gestartet: {error}'],
    settingsExportFailed: ['Error exporting settings: {error}', 'Fehler beim Exportieren der Einstellungen: {error}'],
    fileInputMissing: ['Error: Settings file input not found!', 'Fehler: Dateiauswahl nicht gefunden!'],
    settingsParseFailed: ['Error parsing settings file: {error}', 'Fehler beim Lesen der Einstellungsdatei: {error}'],
    settingsFileInvalid: ['Error: the file does not contain a settings object.',
        'Fehler: Die Datei enthält keine Einstellungen.'],
    confirmImport: ['Are you sure you want to import these settings? Current settings will be overwritten.',
        'Diese Einstellungen wirklich importieren? Die aktuellen Einstellungen werden überschrieben.'],
    settingsImported: ['Settings imported successfully.', 'Einstellungen importiert.'],
    settingsImportFailed: ['Error importing settings: {error}', 'Fehler beim Importieren der Einstellungen: {error}'],

    // Info tab: system and WiFi
    infoTitle: ['DPVControl Information', 'DPVControl Informationen'],
    infoSystem: ['DPV Control System', 'DPV-Steuerung'],
    infoSubtitle: ['Diver Propulsion Vehicle Control Unit', 'Steuergerät für Tauchscooter'],
    systemInformation: ['System Information', 'Systeminformationen'],
    currentVersionLabel: ['Current Version:', 'Aktuelle Version:'],
    systemUptimeLabel: ['System Uptime:', 'Laufzeit seit Start:'],
    totalRuntimeLabel: ['Total Runtime:', 'Betriebszeit gesamt:'],
    wifiStatus: ['WiFi Status', 'WLAN-Status'],
    wifiModeLabel: ['Mode:', 'Modus:'],
    accessPointLabel: ['Access Point:', 'Access Point:'],
    homeNetworkLabel: ['Home Network:', 'Heimnetz:'],
    homeNetworkMissing: ['Home network not configured', 'Heimnetz nicht konfiguriert'],
    wifi_off: ['off', 'aus'],
    wifi_sta: ['Home network', 'Heimnetz'],
    wifi_ap: ['Access point', 'Access Point'],
    'wifi_ap+sta': ['Access point + home network', 'Access Point + Heimnetz'],
    wifi_unknown: ['unknown', 'unbekannt'],
    wifi_disabled: ['disabled', 'deaktiviert'],
    wifi_connected: ['connected', 'verbunden'],
    wifi_disconnected: ['disconnected', 'getrennt'],
    wifi_active: ['active', 'aktiv'],

    // Info tab: firmware update
    firmwareUpdate: ['Firmware Update', 'Firmware-Update'],
    firmwareIntro: ['Check for new releases on GitHub, or upload a firmware .bin file.',
        'Auf GitHub nach neuen Versionen suchen oder eine Firmware-Datei (.bin) hochladen.'],
    latestVersionLabel: ['Latest Version:', 'Neueste Version:'],
    notChecked: ['Not checked', 'Nicht geprüft'],
    statusLabel: ['Status:', 'Status:'],
    idle: ['Idle', 'Bereit'],
    checkUpdates: ['Check for Updates', 'Nach Updates suchen'],
    autoUpdate: ['Auto-Update', 'Auto-Update'],
    otherReleases: ['Other Releases', 'Andere Versionen'],
    openUpdatePage: ['Open Update Page', 'Update-Seite öffnen'],
    recentReleasesLabel: ['Recent releases:', 'Letzte Versionen:'],
    selectRelease: ['Select a release', 'Version auswählen'],
    installRelease: ['Install Selected Release', 'Ausgewählte Version installieren'],
    releaseNote: ['Only releases from v3.0.5 with a firmware.bin can be installed. Installing an older version may affect settings compatibility.',
        'Nur Versionen ab v3.0.5 mit einer firmware.bin können installiert werden. Ältere Versionen sind eventuell nicht mit den Einstellungen kompatibel.'],
    updateChecking: ['Checking GitHub releases...', 'GitHub-Versionen werden geprüft...'],
    updateInfoLoaded: ['Release info loaded', 'Versionsinfo geladen'],
    updateCurrent: ['Firmware is up to date', 'Firmware ist aktuell'],
    updateAvailable: ['Installed: {installed}; latest release: {latest}', 'Installiert: {installed}; neueste Version: {latest}'],
    updateError: ['Error', 'Fehler'],
    updateCheckFailed: ['Update check failed (internet access needed, e.g. via home network)',
        'Update-Prüfung fehlgeschlagen (Internetzugang nötig, z. B. über das Heimnetz)'],
    releasesLoading: ['Loading recent releases...', 'Letzte Versionen werden geladen...'],
    releasesLoaded: ['Recent releases loaded', 'Letzte Versionen geladen'],
    releasesNone: ['No releases found', 'Keine Versionen gefunden'],
    releasesFailed: ['Loading releases failed: {error}', 'Laden der Versionen fehlgeschlagen: {error}'],
    releasesInvalid: ['Invalid release list', 'Ungültige Versionsliste'],
    githubError: ['GitHub API error: {status}', 'GitHub-API-Fehler: {status}'],
    releaseOption: ['{name}{prerelease}{unsupported}', '{name}{prerelease}{unsupported}'],
    releaseUnknown: ['Unknown release', 'Unbekannte Version'],
    releasePrerelease: [' (pre-release)', ' (Vorabversion)'],
    releaseUnsupported: [' (not supported)', ' (nicht unterstützt)'],
    releaseSelectFirst: ['Select a supported release first', 'Zuerst eine unterstützte Version auswählen'],
    updatePreparing: ['Preparing auto-update...', 'Auto-Update wird vorbereitet...'],
    updateFailed: ['Auto-update failed: {error}', 'Auto-Update fehlgeschlagen: {error}'],
    updateNoAsset: ['No firmware.bin asset found in this release', 'Diese Version enthält keine firmware.bin'],
    confirmInstall: ['Install {name} now? Older versions may not be compatible with current settings. The device restarts after the update.',
        '{name} jetzt installieren? Ältere Versionen sind eventuell nicht mit den aktuellen Einstellungen kompatibel. Das Gerät startet nach dem Update neu.'],
    selectedRelease: ['the selected release', 'Die ausgewählte Version'],
    updateCancelled: ['Auto-update cancelled', 'Auto-Update abgebrochen'],
    updateDownloading: ['Downloading {name}...', '{name} wird geladen...'],
    updateFailedShort: ['Update failed', 'Update fehlgeschlagen'],

    // Info tab: button guide
    guideTitle: ['Button Control Guide', 'Tastenbedienung'],
    guideIntro: ['Control your DPV using the left and right buttons with these commands:',
        'Der DPV wird mit der linken und rechten Taste so bedient:'],
    leftButton: ['Left Button', 'Linke Taste'],
    rightButton: ['Right Button', 'Rechte Taste'],
    guideFunction: ['Function', 'Funktion'],
    hold: ['Hold', 'Halten'],
    motorOn: ['Turn motor ON', 'Motor einschalten'],
    click1: ['1 Click', '1 Klick'],
    clicks2: ['2 Clicks', '2 Klicks'],
    clicks3: ['3 Clicks', '3 Klicks'],
    clicks4: ['4 Clicks', '4 Klicks'],
    clicks2Hold: ['2 Clicks + Hold', '2 Klicks + Halten'],
    cruiseControl: ['Cruise Control', 'Tempomat'],
    cruiseWithin: ['(within 150ms)', '(innerhalb von 150 ms)'],
    speedDown: ['Speed Down', 'Langsamer'],
    speedUp: ['Speed Up', 'Schneller'],
    wakeUp: ['Wake up from Standby', 'Aus dem Standby aufwecken'],
    turboMode: ['Turbo Mode', 'Turbomodus'],
    maximumPower: ['(Maximum Power)', '(maximale Leistung)'],
    lightFlash: ['Short Light Flash', 'Kurzes Lichtsignal'],
    toggleLight: ['Toggle Light Level (0→1→2→3→4→0)', 'Lampenstufe wechseln (0→1→2→3→4→0)'],
    powerBank: ['PowerBank ON/OFF (Not implemented)', 'Powerbank AN/AUS (nicht implementiert)'],
    batteryBeep: ['Battery Level Beep Output', 'Akkustand als Piepton ausgeben'],

    // Info tab: beep codes
    beepTitle: ['Beep Codes Reference', 'Bedeutung der Pieptöne'],
    beepIntro: ['Understanding system status through audio signals:', 'Systemstatus anhand der Signaltöne erkennen:'],
    legend: ['Legend:', 'Legende:'],
    beepLegend: ['1 = short beep, 2 = long beep', '1 = kurzer Ton, 2 = langer Ton'],
    beepPattern: ['Beep Pattern', 'Tonfolge'],
    meaning: ['Meaning', 'Bedeutung'],
    beepLeak: ['⚠️ LEAK WARNING', '⚠️ LECKWARNUNG'],
    beepStandby: ['Still in standby / Boot confirmation', 'Noch im Standby / Startbestätigung'],
    beepStandbyChange: ['Going to standby / Wake up from standby', 'Wechsel in den Standby / Aufwachen aus dem Standby'],
    beepOverload: ['No speed up (overloaded)', 'Keine Beschleunigung (überlastet)'],
    beepSos: ['SOS Signal (Long standby)', 'SOS-Signal (langer Standby)'],
    battery10: ['10% battery remaining', 'Noch 10% Akku'],
    battery20: ['20% battery remaining', 'Noch 20% Akku'],
    battery30: ['30% battery remaining', 'Noch 30% Akku'],
    beepBattery: ['Battery level in 10% steps (4 clicks command)', 'Akkustand in 10%-Schritten (Befehl mit 4 Klicks)'],

    // Info tab: project
    projectInformation: ['Project Information', 'Projektinformationen'],
    repositoryLabel: ['GitHub Repository:', 'GitHub-Repository:'],
    blogLabel: ['Project Blog:', 'Projekt-Blog:'],
    blogLink: ['BubTec DPV Blog Post', 'BubTec DPV-Blogbeitrag'],
    hardwareLabel: ['Hardware Platform:', 'Hardware-Plattform:'],
    hardware: ['ESP32 with VESC Motor Controller', 'ESP32 mit VESC-Motorcontroller'],
    projectTypeLabel: ['Project Type:', 'Projektart:'],
    projectType: ['Open Source DIY Diver Propulsion Vehicle', 'Open-Source-Tauchscooter zum Selbstbau'],

    // Manual update page (/update, src/webserver.cpp)
    uploadHint: ['Upload a .bin firmware file. The device will reboot after flashing.',
        'Firmware-Datei (.bin) hochladen. Das Gerät startet nach dem Flashen neu.'],
    uploadButton: ['Upload & Flash', 'Hochladen & flashen'],
    uploadFailed: ['Upload failed', 'Hochladen fehlgeschlagen'],
    back: ['Back', 'Zurück'],

    // Messages sent by the firmware in English, translated by deviceText()
    device_updateOk: ['Update OK. Rebooting...', 'Update OK. Gerät startet neu...'],
    device_updateFailed: ['Update failed: {error}', 'Update fehlgeschlagen: {error}'],
    device_motorRunning: ['Stop the motor before updating', 'Motor vor dem Update stoppen'],
    device_motorOff: ['Motor must be off', 'Motor muss aus sein'],
    device_bridgeSecureWifi: ['Configure secured Wi-Fi for the VESC bridge',
        'Für die VESC-Bridge ein geschütztes Heim-WLAN oder ein eigenes Passwort für den Scooter-AP einrichten'],
    device_motorCommand: ['Invalid motor command', 'Ungültiger Motorbefehl'],
    device_unknownEndpoint: ['Unknown API endpoint', 'Unbekannter API-Endpunkt'],
    device_settingsInvalid: ['Settings validation or parsing failed. See device log for details.',
        'Einstellungen sind ungültig oder nicht lesbar. Details im Geräte-Log.'],
    device_settingsEmpty: ['No settings data received.', 'Keine Einstellungen empfangen.'],
    device_datalogOpen: ['Could not open /datalog directory', 'Verzeichnis /datalog konnte nicht geöffnet werden'],
    device_deleteException: ['Exception occurred during deletion', 'Fehler beim Löschen'],
    device_jsonIncomplete: ['Expected a complete JSON request', 'Unvollständige JSON-Anfrage'],
    device_urlMissing: ["Missing or invalid 'url'", "'url' fehlt oder ist ungültig"],
    device_urlInvalid: ['Invalid firmware URL', 'Ungültige Firmware-URL'],
    device_githubConnect: ['Could not connect to GitHub over verified HTTPS',
        'Keine gesicherte HTTPS-Verbindung zu GitHub möglich'],
    device_githubStatus: ['GitHub release request failed (HTTP {status})', 'GitHub-Anfrage fehlgeschlagen (HTTP {status})'],
    device_githubRedirect: ['Unexpected GitHub release redirect', 'Unerwartete Weiterleitung von GitHub'],
    device_cdnConnect: ["Could not connect to GitHub's release CDN over verified HTTPS",
        'Keine gesicherte HTTPS-Verbindung zum GitHub-Download-Server möglich'],
    device_cdnStatus: ['GitHub release CDN request failed (HTTP {status})',
        'Anfrage an den GitHub-Download-Server fehlgeschlagen (HTTP {status})'],
    device_firmwareSize: ['Unexpected firmware response size', 'Unerwartete Größe der Firmware'],
    device_otaStart: ['Cannot start OTA; check partition layout and firmware size',
        'Update kann nicht gestartet werden; Partitionen und Firmware-Größe prüfen'],
    device_firmwareWrite: ['Could not write firmware', 'Firmware konnte nicht geschrieben werden'],
    device_firmwareIncomplete: ['Firmware download incomplete', 'Firmware-Download unvollständig'],
    device_firmwareActivate: ['Firmware could not be activated', 'Firmware konnte nicht aktiviert werden'],
    device_noInternet: ['Connect the scooter to Wi-Fi with Internet access', 'Scooter mit einem WLAN mit Internetzugang verbinden'],
    device_clock: ['Could not synchronize the clock for HTTPS', 'Uhrzeit für HTTPS konnte nicht synchronisiert werden'],
    device_multipartBoundary: ['Missing multipart boundary', 'Upload ungültig: Multipart-Trennzeichen fehlt'],
    device_multipartStart: ['Failed to read multipart start', 'Beginn des Uploads konnte nicht gelesen werden'],
    device_multipartStartInvalid: ['Invalid multipart start boundary', 'Upload ungültig: falsches Multipart-Trennzeichen'],
    device_multipartHeaders: ['Failed to read multipart headers', 'Upload-Header konnten nicht gelesen werden'],
    device_onlyBin: ['Only .bin files accepted', 'Nur .bin-Dateien werden akzeptiert'],
    device_updateBegin: ['Update.begin failed', 'Update konnte nicht gestartet werden'],
    device_updateWrite: ['Update.write failed', 'Update konnte nicht geschrieben werden'],
    device_multipartEnd: ['Did not find multipart end boundary', 'Upload unvollständig: Ende nicht gefunden'],
    device_firmwareSmall: ['Firmware file too small', 'Firmware-Datei zu klein'],
    device_updateEnd: ['Update.end failed', 'Update konnte nicht abgeschlossen werden']
};

// Stored choice, otherwise the browser language
function initialLanguage() {
    let stored = null;
    try {
        stored = localStorage.getItem(LANGUAGE_STORAGE_KEY);
    } catch (e) {
        // Storage can be blocked, e.g. in captive portal windows
    }
    if (LANGUAGES.includes(stored)) return stored;
    return (navigator.language || '').toLowerCase().startsWith('de') ? 'de' : 'en';
}

let currentLanguage = initialLanguage();

// Translated text. A parameter given as [key, params] is translated as well.
function t(key, params) {
    const entry = Object.prototype.hasOwnProperty.call(i18n, key) ? i18n[key] : null;
    if (!entry) return key;
    return entry[LANGUAGES.indexOf(currentLanguage)].replace(/\{(\w+)\}/g, (match, name) => {
        const value = params ? params[name] : undefined;
        if (value === undefined) return match;
        return Array.isArray(value) ? t(value[0], value[1]) : String(value);
    });
}

// The key stays on the element, so its text follows a later language change
function translateElement(el, key, params) {
    el.dataset.i18n = key;
    if (params) {
        el.dataset.i18nParams = JSON.stringify(params);
    } else {
        delete el.dataset.i18nParams;
    }
    el.textContent = t(key, params);
}

function setT(id, key, params) {
    const el = document.getElementById(id);
    if (el) translateElement(el, key, params);
}

// Firmware message as a parameter for t(): [key, params] if known, otherwise the original text
function deviceText(message) {
    const text = String(message).trim();
    const failed = /^Update failed: ([^]+)$/.exec(text);
    if (failed) return ['device_updateFailed', { error: deviceText(failed[1]) }];
    const status = /\(HTTP (-?\d+)\)/.exec(text);
    const template = status ? text.replace(status[0], '(HTTP {status})') : text;
    const key = Object.keys(i18n).find(k => k.startsWith('device_') && i18n[k][0] === template);
    if (!key) return text;
    return status ? [key, { status: status[1] }] : [key];
}

function applyTranslations(root) {
    root.querySelectorAll('[data-i18n]').forEach(el => {
        const params = el.dataset.i18nParams;
        el.textContent = t(el.dataset.i18n, params ? JSON.parse(params) : undefined);
    });
    root.querySelectorAll('[data-i18n-title]').forEach(el => {
        el.title = t(el.dataset.i18nTitle);
    });
}

function applyLanguage() {
    document.documentElement.lang = currentLanguage;
    applyTranslations(document);
    document.querySelectorAll('[data-language]').forEach(btn => {
        const active = btn.dataset.language === currentLanguage;
        btn.classList.toggle('active', active);
        btn.setAttribute('aria-pressed', String(active));
    });
}

function setLanguage(language) {
    if (!LANGUAGES.includes(language) || language === currentLanguage) return;
    currentLanguage = language;
    try {
        localStorage.setItem(LANGUAGE_STORAGE_KEY, language);
    } catch (e) {
        // The choice then only lasts until the page is reloaded
    }
    applyLanguage();
    if (typeof onLanguageChanged === 'function') onLanguageChanged();
}

// Loaded at the end of the body, so the static texts already exist
applyLanguage();
