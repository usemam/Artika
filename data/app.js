/* Artika Bridge — Shared JavaScript for API calls and state management */

// --- State Polling ---

let pollInterval = null;
let lastState = null;

function startPolling() {
    fetchStatus();
    pollInterval = setInterval(fetchStatus, 2000);
}

function stopPolling() {
    if (pollInterval) {
        clearInterval(pollInterval);
        pollInterval = null;
    }
}

function fetchStatus() {
    fetch('/api/status')
        .then(function(res) {
            if (!res.ok) throw new Error('Status request failed');
            return res.json();
        })
        .then(function(data) {
            lastState = data;
            updateStatusDisplay(data);
        })
        .catch(function(err) {
            showToast('Connection error: ' + err.message, 'error');
        });
}

function fetchStatusOnce() {
    fetch('/api/status')
        .then(function(res) {
            if (!res.ok) throw new Error('Status request failed');
            return res.json();
        })
        .then(function(data) {
            lastState = data;
            updateOTAInfo(data);
        })
        .catch(function() {});
}

function updateStatusDisplay(data) {
    var el;
    // Fan status
    el = document.getElementById('status-fan');
    if (el) el.textContent = data.fan ? data.fan.power : '--';

    el = document.getElementById('status-speed');
    if (el) el.textContent = data.fan ? data.fan.speed : '--';

    el = document.getElementById('status-direction');
    if (el) el.textContent = data.fan ? data.fan.direction : '--';

    // Light status
    el = document.getElementById('status-light');
    if (el) el.textContent = data.light ? data.light.power : '--';

    el = document.getElementById('status-brightness');
    if (el) el.textContent = data.light ? data.light.brightness : '--';

    // Timer
    el = document.getElementById('status-timer');
    if (el) {
        if (data.timer && data.timer.active) {
            el.textContent = data.timer.target + ' ' + data.timer.remaining_minutes + 'm';
        } else {
            el.textContent = 'Off';
        }
    }

    // Radio
    el = document.getElementById('status-radio');
    if (el) el.textContent = data.radio ? (data.radio.available ? 'OK' : 'N/A') : '--';

    // Uptime
    el = document.getElementById('status-uptime');
    if (el) el.textContent = formatUptime(data.uptime_seconds);

    // Update active button states
    updateActiveButtons(data);
}

function updateOTAInfo(data) {
    var el;
    el = document.getElementById('info-uptime');
    if (el) el.textContent = formatUptime(data.uptime_seconds);

    el = document.getElementById('info-radio');
    if (el) el.textContent = data.radio ? (data.radio.available ? 'OK' : 'N/A') : '--';
}

function updateActiveButtons(data) {
    // Fan power buttons
    setActive('fan-on', data.fan && data.fan.power === 'on');
    setActive('fan-off', data.fan && data.fan.power === 'off');

    // Fan direction buttons
    setActive('fan-fwd', data.fan && data.fan.direction === 'forward');
    setActive('fan-rev', data.fan && data.fan.direction === 'reverse');

    // Light power buttons
    setActive('light-on', data.light && data.light.power === 'on');
    setActive('light-off', data.light && data.light.power === 'off');
}

function setActive(id, active) {
    var el = document.getElementById(id);
    if (el) {
        el.classList.toggle('active', active);
        el.setAttribute('aria-pressed', active ? 'true' : 'false');
    }
}

function formatUptime(seconds) {
    if (!seconds && seconds !== 0) return '--';
    var h = Math.floor(seconds / 3600);
    var m = Math.floor((seconds % 3600) / 60);
    var s = seconds % 60;
    if (h > 0) return h + 'h ' + m + 'm';
    if (m > 0) return m + 'm ' + s + 's';
    return s + 's';
}

// --- Fan Commands ---

function sendFanCommand(action, value) {
    var body = { action: action };
    if (value !== undefined) body.value = value;

    fetch('/api/fan', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(body)
    })
    .then(function(res) {
        if (!res.ok) return res.json().then(function(e) { throw new Error(e.message || 'Command failed'); });
        return res.json();
    })
    .then(function() {
        // Immediately poll for updated state
        setTimeout(fetchStatus, 100);
    })
    .catch(function(err) {
        showToast('Fan error: ' + err.message, 'error');
    });
}

// --- Light Commands ---

function sendLightCommand(action, value) {
    var body = { action: action };
    if (value !== undefined) body.value = value;

    fetch('/api/light', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(body)
    })
    .then(function(res) {
        if (!res.ok) return res.json().then(function(e) { throw new Error(e.message || 'Command failed'); });
        return res.json();
    })
    .then(function() {
        setTimeout(fetchStatus, 100);
    })
    .catch(function(err) {
        showToast('Light error: ' + err.message, 'error');
    });
}

// --- Timer Commands ---

function sendTimerCommand(target, action, duration) {
    var body = { target: target, action: action };
    if (duration !== undefined) body.duration = duration;

    fetch('/api/timer', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(body)
    })
    .then(function(res) {
        if (!res.ok) return res.json().then(function(e) { throw new Error(e.message || 'Command failed'); });
        return res.json();
    })
    .then(function() {
        setTimeout(fetchStatus, 100);
    })
    .catch(function(err) {
        showToast('Timer error: ' + err.message, 'error');
    });
}

// --- Configuration ---

function loadConfig() {
    fetch('/api/config')
        .then(function(res) {
            if (!res.ok) throw new Error('Failed to load config');
            return res.json();
        })
        .then(function(data) {
            if (data.wifi) {
                setVal('wifi-ssid', data.wifi.ssid || '');
            }
            if (data.mqtt) {
                setVal('mqtt-host', data.mqtt.host || '');
                setVal('mqtt-port', data.mqtt.port || 1883);
                setVal('mqtt-username', data.mqtt.username || '');
            }
            if (data.rf) {
                setVal('rf-channel', data.rf.channel !== undefined ? data.rf.channel : '');
                setVal('rf-address', data.rf.address || '');
            }
        })
        .catch(function() {});
}

function setVal(id, value) {
    var el = document.getElementById(id);
    if (el) el.value = value;
}

function submitConfig(data) {
    return fetch('/api/config', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(data)
    })
    .then(function(res) {
        if (!res.ok) return res.json().then(function(e) { throw new Error(e.message || 'Save failed'); });
        return res.json();
    });
}

function submitWiFiConfig(event) {
    event.preventDefault();
    clearErrors('wifi-form');

    var ssid = document.getElementById('wifi-ssid').value.trim();
    if (!ssid) {
        showFieldError('wifi-ssid-error', 'SSID is required');
        return false;
    }

    submitConfig({ wifi: { ssid: ssid, password: document.getElementById('wifi-password').value } })
        .then(function() { showToast('WiFi settings saved', 'success'); })
        .catch(function(err) { showToast('WiFi save failed: ' + err.message, 'error'); });
    return false;
}

function submitMQTTConfig(event) {
    event.preventDefault();
    clearErrors('mqtt-form');

    var host = document.getElementById('mqtt-host').value.trim();
    var port = parseInt(document.getElementById('mqtt-port').value, 10);

    var valid = true;
    if (!host) {
        showFieldError('mqtt-host-error', 'Host is required');
        valid = false;
    }
    if (isNaN(port) || port < 1 || port > 65535) {
        showFieldError('mqtt-port-error', 'Port must be 1–65535');
        valid = false;
    }
    if (!valid) return false;

    submitConfig({
        mqtt: {
            host: host,
            port: port,
            username: document.getElementById('mqtt-username').value,
            password: document.getElementById('mqtt-password').value
        }
    })
    .then(function() { showToast('MQTT settings saved', 'success'); })
    .catch(function(err) { showToast('MQTT save failed: ' + err.message, 'error'); });
    return false;
}

function submitRFConfig(event) {
    event.preventDefault();
    clearErrors('rf-form');

    var channel = parseInt(document.getElementById('rf-channel').value, 10);
    var address = document.getElementById('rf-address').value.trim();

    var valid = true;
    if (isNaN(channel) || channel < 0 || channel > 125) {
        showFieldError('rf-channel-error', 'Channel must be 0–125');
        valid = false;
    }
    if (!/^[0-9a-fA-F]{10}$/.test(address)) {
        showFieldError('rf-address-error', 'Address must be exactly 10 hex characters');
        valid = false;
    }
    if (!valid) return false;

    submitConfig({
        rf: {
            channel: channel,
            address: address
        }
    })
    .then(function() { showToast('RF settings saved', 'success'); })
    .catch(function(err) { showToast('RF save failed: ' + err.message, 'error'); });
    return false;
}

// --- OTA Firmware Upload ---

function uploadFirmware(file) {
    var formData = new FormData();
    formData.append('firmware', file);

    var xhr = new XMLHttpRequest();
    xhr.open('POST', '/api/ota', true);

    xhr.upload.onprogress = function(e) {
        if (e.lengthComputable) {
            var pct = Math.round((e.loaded / e.total) * 100);
            updateProgress(pct);
        }
    };

    xhr.onload = function() {
        if (xhr.status === 200) {
            showOTAStatus('Update successful! Device will reboot...', 'success');
            showToast('Firmware uploaded successfully', 'success');
        } else {
            var msg = 'Upload failed';
            try {
                var resp = JSON.parse(xhr.responseText);
                msg = resp.message || msg;
            } catch(e) {}
            showOTAStatus(msg, 'error');
            showToast(msg, 'error');
        }
        document.getElementById('ota-submit').disabled = false;
    };

    xhr.onerror = function() {
        showOTAStatus('Network error during upload', 'error');
        showToast('Upload failed: network error', 'error');
        document.getElementById('ota-submit').disabled = false;
    };

    xhr.send(formData);
}

function handleOTASubmit(event) {
    event.preventDefault();
    clearErrors('ota-form');

    var fileInput = document.getElementById('ota-file');
    if (!fileInput.files || !fileInput.files[0]) {
        showFieldError('ota-file-error', 'Please select a firmware file');
        return false;
    }

    var file = fileInput.files[0];
    if (!file.name.endsWith('.bin')) {
        showFieldError('ota-file-error', 'File must be a .bin firmware binary');
        return false;
    }

    document.getElementById('ota-progress-container').classList.remove('hidden');
    document.getElementById('ota-submit').disabled = true;
    updateProgress(0);

    uploadFirmware(file);
    return false;
}

function updateProgress(pct) {
    var fill = document.getElementById('ota-progress-fill');
    var text = document.getElementById('ota-progress-text');
    var bar = fill ? fill.parentElement : null;

    if (fill) fill.style.width = pct + '%';
    if (text) text.textContent = pct + '%';
    if (bar) bar.setAttribute('aria-valuenow', pct);
}

function showOTAStatus(message, type) {
    var el = document.getElementById('ota-status');
    if (el) {
        el.textContent = message;
        el.className = 'ota-status ' + type;
        el.classList.remove('hidden');
    }
}

// --- UI Helpers ---

function showToast(message, type) {
    var toast = document.getElementById('toast');
    if (!toast) return;
    toast.textContent = message;
    toast.className = 'toast ' + type;
    // Auto-hide after 5 seconds
    setTimeout(function() {
        toast.classList.add('hidden');
    }, 5000);
}

function showFieldError(id, message) {
    var el = document.getElementById(id);
    if (el) el.textContent = message;
    // Mark corresponding input as invalid
    var input = el ? el.previousElementSibling : null;
    if (input && input.tagName === 'INPUT') {
        input.classList.add('invalid');
    }
}

function clearErrors(formId) {
    var form = document.getElementById(formId);
    if (!form) return;
    var errors = form.querySelectorAll('.field-error');
    for (var i = 0; i < errors.length; i++) {
        errors[i].textContent = '';
    }
    var inputs = form.querySelectorAll('input.invalid');
    for (var j = 0; j < inputs.length; j++) {
        inputs[j].classList.remove('invalid');
    }
}

// --- Auto-start polling on control page ---

if (document.getElementById('status-fan')) {
    startPolling();
}
