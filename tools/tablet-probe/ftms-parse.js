// Treadmill Data (0x2ACD) decoder shared by index.html and ftms-trace.html.
// A packet cut short keeps the fields read before the cut and sets truncated.
function parseTreadmill(dv) {
  let o = 0; const r = {};
  try {
    const f = dv.getUint16(o, true); o += 2;
    r.flags = "0x" + f.toString(16);
    if (!(f & 1)) { r.speed = dv.getUint16(o, true) / 100; o += 2; }
    if (f & 2) { r.avgSpeed = dv.getUint16(o, true) / 100; o += 2; }
    if (f & 4) { r.dist = dv.getUint16(o, true) + (dv.getUint8(o + 2) << 16); o += 3; }
    if (f & 8) { r.incl = dv.getInt16(o, true) / 10; r.ramp = dv.getInt16(o + 2, true) / 10; o += 4; }
    if (f & 16) { r.elevPos = dv.getUint16(o, true) / 10; o += 4; }
    if (f & 32) { o += 1; }
    if (f & 64) { o += 1; }
    if (f & 128) { r.kcal = dv.getUint16(o, true); o += 5; }
    if (f & 256) { r.hr = dv.getUint8(o); o += 1; }
    if (f & 512) { o += 1; }
    if (f & 1024) { r.time = dv.getUint16(o, true); o += 2; }
  } catch (e) { r.truncated = true; }
  return r;
}

if (typeof module !== "undefined") module.exports = { parseTreadmill };
