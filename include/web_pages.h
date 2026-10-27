/*
// ---------- main page (root) ----------
String mainPage() {
  String html = R"HTML(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>bzqTherma v2</title>
<style>
body{font-family:Arial,sans-serif;background:#f2f2f2;margin:0;padding:20px;}
.card{background:#fff;max-width:420px;margin:0 auto;padding:20px;border-radius:8px;box-shadow:0 2px 6px rgba(0,0,0,0.15);}
h2{text-align:center;color:#333;}
.reading{margin-top:16px;text-align:center;font-size:28px;font-weight:bold;color:#2c7be5;min-height:38px;}
.hint{text-align:center;color:#888;font-size:13px;margin-top:4px;}
.btn-row{display:flex;gap:10px;margin-top:20px;flex-wrap:wrap;}
button, .btn{flex:1;min-width:100px;padding:12px;border:none;border-radius:4px;font-size:16px;cursor:pointer;text-align:center;text-decoration:none;box-sizing:border-box;}
#readBtn{background:#2c7be5;color:#fff;flex-basis:100%;}
#readBtn:hover{background:#1a5fc0;}
#readBtn:disabled{background:#9db8d8;cursor:default;}
.btn-secondary{background:#e9ecef;color:#333;}
.btn-secondary:hover{background:#dde1e5;}
</style>
</head>
<body>
<div class="card">
<h2>bzqTherma v.2</h2>
<!-- <div class="reading" id="reading">--</div> -->
<!-- <div class="hint" id="hint">Press Read to take a measurement</div> -->
<div class="btn-row">
  <a class="btn btn-secondary" href="/config-device">Device</a>
</div>
<div class="btn-row">
  <!-- <button id="readBtn" onclick="readSensor()">Read</button> -->
  <a class="btn btn-secondary" href="/config-wifi">WiFi config</a>
  <a class="btn btn-secondary" href="/config-mqtt">MQTT config</a>
  <a class="btn btn-secondary" onclick="configErase()">Erase config</a>
</div>
</div>
<script>
function configErase(){
  if (confirm("Are you sure you want to erase whole configuration of bzqTherm-v2?\n Press OK to confirm or Cancel to revert from erasing.") == true) {
    window.location.href = "/config-erase";
  }
}
</script>
</body>
</html>
)HTML";
  return html;
}
*/

/*
// ---------- WiFi config page (/config-wifi) ----------
String configDevicePage() {
  String html = R"HTML(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>bzqTherma-v2</title>
<style>
body{font-family:Arial,sans-serif;background:#f2f2f2;margin:0;padding:20px;}
.card{background:#fff;max-width:420px;margin:0 auto;padding:20px;border-radius:8px;box-shadow:0 2px 6px rgba(0,0,0,0.15);}
h2{text-align:center;color:#333;}
label{display:block;margin-top:12px;font-weight:bold;color:#444;}
input[type=text],input[type=password]{width:100%;padding:8px;box-sizing:border-box;margin-top:4px;border:1px solid #ccc;border-radius:4px;}
.radio-group{margin-top:8px;}
.static-fields{display:none;margin-top:8px;border-top:1px solid #eee;padding-top:8px;}
button{margin-top:20px;width:100%;padding:10px;background:#2c7be5;color:#fff;border:none;border-radius:4px;font-size:16px;cursor:pointer;}
button:hover{background:#1a5fc0;}
.link{display:block;text-align:center;margin-top:14px;padding:10px;background:#e9ecef;color:#333;border-radius:4px;text-decoration:none;font-size:14px;box-sizing:border-box;}
.link:hover{background:#dde1e5;}
</style>
</head>
<body>
<div class="card">
<h2>bzqTherma v2 - Device setup</h2>
<form action="/save-device" method="POST">

  <label>Device name</label>
  <input type="text" id="device_name" name="device_name" required>

  <label>Device id</label>
  <input type="text" id="device_if" name="device_id">

  <label>IP Configuration</label>
  <div class="radio-group">
    <input type="radio" id="dhcp" name="mode" value="dhcp" onclick="toggleStatic(false)">
    <label style="display:inline" for="dhcp">DHCP (automatic)</label><br>
    <input type="radio" id="static" name="mode" value="static" onclick="toggleStatic(true)">
    <label style="display:inline" for="static">Static IP</label>
  </div>

  <div class="static-fields" id="staticFields">
    <label>IP Address</label>
    <input type="text" id="ip" name="ip" placeholder="192.168.1.100">
    <label>Gateway</label>
    <input type="text" id="gateway" name="gateway" placeholder="192.168.1.1">
    <label>Subnet Mask</label>
    <input type="text" id="subnet" name="subnet" placeholder="255.255.255.0">
    <label>DNS1 (optional)</label>
    <input type="text" id="dns1" name="dns1" placeholder="1.1.1.1">
    <label>DNS2 (optional)</label>
    <input type="text" id="dns2" name="dns2" placeholder="8.8.8.8">
  </div>

  <button type="submit">Save & Connect</button>
</form>
<a class="link" href="/">Back to main page</a>
</div>
<script>
function toggleStatic(show){
  document.getElementById('staticFields').style.display = show ? 'block' : 'none';
}

async function loadCurrentConfig(){
  try{
    const res = await fetch('/api/wifi-config');
    const data = await res.json();
    document.getElementById('ssid').value = data.ssid;
    document.getElementById('password').value = data.password;
    document.getElementById('ip').value = data.ip;
    document.getElementById('gateway').value = data.gateway;
    document.getElementById('subnet').value = data.subnet;
    document.getElementById('dns1').value = data.dns1;
    document.getElementById('dns2').value = data.dns2;
    document.getElementById(data.dhcp ? 'dhcp' : 'static').checked = true;
    toggleStatic(!data.dhcp);
  } catch (e) {
    // No stored config yet, or request failed - leave the form blank.
  }
}

loadCurrentConfig();
</script>
</body>
</html>
)HTML";
  return html;
}
*/

/*
// ---------- WiFi config page (/config-wifi) ----------
String configWiFiPage() {
  String html = R"HTML(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>bzqTherma-v2</title>
<style>
body{font-family:Arial,sans-serif;background:#f2f2f2;margin:0;padding:20px;}
.card{background:#fff;max-width:420px;margin:0 auto;padding:20px;border-radius:8px;box-shadow:0 2px 6px rgba(0,0,0,0.15);}
h2{text-align:center;color:#333;}
label{display:block;margin-top:12px;font-weight:bold;color:#444;}
input[type=text],input[type=password]{width:100%;padding:8px;box-sizing:border-box;margin-top:4px;border:1px solid #ccc;border-radius:4px;}
.radio-group{margin-top:8px;}
.static-fields{display:none;margin-top:8px;border-top:1px solid #eee;padding-top:8px;}
button{margin-top:20px;width:100%;padding:10px;background:#2c7be5;color:#fff;border:none;border-radius:4px;font-size:16px;cursor:pointer;}
button:hover{background:#1a5fc0;}
.link{display:block;text-align:center;margin-top:14px;padding:10px;background:#e9ecef;color:#333;border-radius:4px;text-decoration:none;font-size:14px;box-sizing:border-box;}
.link:hover{background:#dde1e5;}
.pw-wrap{position:relative;}
.pw-wrap input{padding-right:64px;}
.pw-toggle{position:absolute;right:4px;top:8px;width:auto;min-width:0;margin:0;padding:4px 10px;background:#e9ecef;color:#333;border:none;border-radius:4px;font-size:13px;cursor:pointer;}
.pw-toggle:hover{background:#dde1e5;}
</style>
</head>
<body>
<div class="card">
<h2>bzqTherma v2 - WiFi setup</h2>
<form action="/save-wifi" method="POST">

  <label>WiFi SSID</label>
  <input type="text" id="ssid" name="ssid" required>

  <label>WiFi_Password</label>
  <div class="pw-wrap">
    <input type="password" id="password" name="password" autocomplete="new-password">
    <button type="button" class="pw-toggle" onclick="togglePw('password', this)">Show</button>
  </div>

  <label>IP Configuration</label>
  <div class="radio-group">
    <input type="radio" id="dhcp" name="mode" value="dhcp" onclick="toggleStatic(false)">
    <label style="display:inline" for="dhcp">DHCP (automatic)</label><br>
    <input type="radio" id="static" name="mode" value="static" onclick="toggleStatic(true)">
    <label style="display:inline" for="static">Static IP</label>
  </div>

  <div class="static-fields" id="staticFields">
    <label>IP Address</label>
    <input type="text" id="ip" name="ip" placeholder="192.168.1.100">
    <label>Gateway</label>
    <input type="text" id="gateway" name="gateway" placeholder="192.168.1.1">
    <label>Subnet Mask</label>
    <input type="text" id="subnet" name="subnet" placeholder="255.255.255.0">
    <label>DNS1 (optional)</label>
    <input type="text" id="dns1" name="dns1" placeholder="1.1.1.1">
    <label>DNS2 (optional)</label>
    <input type="text" id="dns2" name="dns2" placeholder="8.8.8.8">
  </div>

  <button type="submit">Save & Connect</button>
</form>
<a class="link" href="/">Back to main page</a>
</div>
<script>
function toggleStatic(show){
  document.getElementById('staticFields').style.display = show ? 'block' : 'none';
}

function togglePw(id, btn){
  const el = document.getElementById(id);
  const show = el.type === 'password';
  el.type = show ? 'text' : 'password';
  btn.textContent = show ? 'Hide' : 'Show';
}

async function loadCurrentConfig(){
  try{
    const res = await fetch('/api/wifi-config');
    const data = await res.json();
    document.getElementById('ssid').value = data.ssid;
    document.getElementById('password').value = data.password;
    document.getElementById('ip').value = data.ip;
    document.getElementById('gateway').value = data.gateway;
    document.getElementById('subnet').value = data.subnet;
    document.getElementById('dns1').value = data.dns1;
    document.getElementById('dns2').value = data.dns2;
    document.getElementById(data.dhcp ? 'dhcp' : 'static').checked = true;
    toggleStatic(!data.dhcp);
  } catch (e) {
    console.error('loadCurrentConfig failed:', e);
  }
}

loadCurrentConfig();
</script>
</body>
</html>
)HTML";
  return html;
}
*/

/*
// ---------- MQTT connection config page (/config-mqtt) ----------
String configMQTTPage() {
  String html = R"HTML(
<!DOCTYPE html>
<html>
<head>
<meta name="MQTT server configuration" content="width=device-width, initial-scale=1">
<title>MQTT connection setup</title>
<style>
body{font-family:Arial,sans-serif;background:#f2f2f2;margin:0;padding:20px;}
.card{background:#fff;max-width:420px;margin:0 auto;padding:20px;border-radius:8px;box-shadow:0 2px 6px rgba(0,0,0,0.15);}
h2{text-align:center;color:#333;}
label{display:block;margin-top:12px;font-weight:bold;color:#444;}
input[type=text],input[type=password]{width:100%;padding:8px;box-sizing:border-box;margin-top:4px;border:1px solid #ccc;border-radius:4px;}
.radio-group{margin-top:8px;}
.static-fields{display:none;margin-top:8px;border-top:1px solid #eee;padding-top:8px;}
button{margin-top:20px;width:100%;padding:10px;background:#2c7be5;color:#fff;border:none;border-radius:4px;font-size:16px;cursor:pointer;}
button:hover{background:#1a5fc0;}
.link{display:block;text-align:center;margin-top:14px;padding:10px;background:#e9ecef;color:#333;border-radius:4px;text-decoration:none;font-size:14px;box-sizing:border-box;}
.link:hover{background:#dde1e5;}
.pw-wrap{position:relative;}
.pw-wrap input{padding-right:64px;}
.pw-toggle{position:absolute;right:4px;top:8px;width:auto;min-width:0;margin:0;padding:4px 10px;background:#e9ecef;color:#333;border:none;border-radius:4px;font-size:13px;cursor:pointer;}
.pw-toggle:hover{background:#dde1e5;}
</style>
</head>
<body>
<div class="card">
<h2>MQTT server configuration</h2>
<form action="/save-mqtt" method="POST">
  <label>Server address:</label>
  <input type="text" id="server" name="server">
  <label>Port:</label>
  <input type="number" id="port" name="port" value="1883">
  <label>User:</label>
  <input type="text" id="user" name="user">
  <label>Password:</label>
  <!-- <input type="password" id="pwd" name="pwd"> -->
  <div class="pw-wrap">
    <input type="password" id="pwd" name="pwd" autocomplete="new-password">
    <button type="button" class="pw-toggle" onclick="togglePw('pwd', this)">Show</button>
  </div>

  <button type="submit">Save</button>
</form>
<button type="button" class="btn-secondary" onclick="testMQTT()">Test MQTT</button>
<a class="link" href="/">Back to main page</a>
</div>
<script>

function togglePw(id, btn){
  const el = document.getElementById(id);
  const show = el.type === 'password';
  el.type = show ? 'text' : 'password';
  btn.textContent = show ? 'Hide' : 'Show';
}

async function loadCurrentConfig(){
  try{
    const res = await fetch('/api/mqtt-config');
    const data = await res.json();
    document.getElementById('server').value = data.server;
    document.getElementById('port').value = data.port.toFixed(0);
    document.getElementById('user').value = data.user;
    document.getElementById('pwd').value = data.pwd;
  } catch (e) {
    // Request failed - leave the field blank.
  }
}

async function testMQTT(){
  const result = document.getElementById('testResult');
  result.style.color = '#888';
  result.textContent = 'Sending...';
  try{
    const res = await fetch('/test-email', { method: 'POST' });
    const data = await res.json();
    if (data.ok) {
      result.style.color = '#2c7be5';
      result.textContent = 'Test email sent.';
    } else {
      result.style.color = '#c0392b';
      result.textContent = 'Failed: ' + (data.error || 'check SMTP settings / Serial log');
    }
  } catch (e) {
    result.style.color = '#c0392b';
    result.textContent = 'Request failed.';
  }
}

loadCurrentConfig();
</script>
</body>
</html>
)HTML";
  return html;
}
*/