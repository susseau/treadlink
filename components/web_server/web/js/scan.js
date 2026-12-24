function rssiIcon(rssi) {
  const bars = rssi > -50 ? 4 : rssi > -65 ? 3 : rssi > -80 ? 2 : 1;
  let h = '';
  for (let i = 1; i <= 4; i++) h += '<i style="height:' + (i*3+2) + 'px" class="' + (i<=bars?'on':'') + '"></i>';
  return '<span class="rssi-bar">' + h + '</span>';
}

async function doScan() {
  $('btn-scan').disabled = true;
  $('btn-scan').textContent = 'Scanning\u2026';
  $('scan-list').innerHTML = '';
  try {
    const scan = await fetch('/api/scan', {method:'POST'});
    if (scan.status === 409) {
      $('scan-list').innerHTML = '<li class="scan-item">Treadmill is connecting</li>';
    } else if (!scan.ok) {
      $('scan-list').innerHTML = '<li class="scan-item">Scan failed, try again</li>';
    }
    // A refused scan keeps the previous results, so polling them would show stale devices
    for (let i = 0; scan.ok && i < 5; i++) {
      await new Promise(r => setTimeout(r, 2000));
      const r = await fetch('/api/scan/results');
      if (!r.ok) continue;
      const results = await r.json();
      $('scan-list').innerHTML = '';
      if (results.length === 0 && i < 4) continue;
      results.forEach(d => {
        const li = document.createElement('li');
        li.className = 'scan-item';
        const name = d.name || 'Unknown Device';
        li.innerHTML = '<div class="scan-info"><span class="scan-name">' + esc(name) + '</span>' +
          '<span class="scan-meta">' + esc(d.addr) + ' &middot; ' + rssiIcon(d.rssi) + ' ' + d.rssi + ' dBm</span></div>' +
          '<button class="btn btn-accent btn-sm btn-connect">Connect</button>';
        li.querySelector('.btn-connect').addEventListener('click', function(ev) {
          ev.stopPropagation();
          this.disabled = true;
          this.textContent = 'Connecting\u2026';
          doConnect(d.addr, d.addr_type, name);
        });
        $('scan-list').appendChild(li);
      });
      if (results.length > 0) break;
    }
  } catch(e) {}
  $('btn-scan').disabled = false;
  $('btn-scan').textContent = 'Scan for Treadmills';
}

async function doConnect(addr, addrType, name) {
  try {
    await fetch('/api/connect', {
      method:'POST', headers:{'Content-Type':'application/json'},
      body: JSON.stringify({addr: addr, addr_type: addrType, name: name || ''})
    });
  } catch(e) {}
}

async function doDisconnect() {
  try { await fetch('/api/disconnect', {method:'POST'}); } catch(e) {}
}

async function doStopReconnect() {
  try { await fetch('/api/disconnect', {method:'POST'}); } catch(e) {}
}

async function doStopAndScan() {
  await doStopReconnect();
  await new Promise(r => setTimeout(r, 500));
  doScan();
}

async function doDisconnectAndScan() {
  await doDisconnect();
  await new Promise(r => setTimeout(r, 500));
  doScan();
}
