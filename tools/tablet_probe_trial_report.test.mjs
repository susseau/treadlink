// Tests how tools/tablet-probe/trial-report.js writes the report of the treadmill trial from the
// results of its points.
// Run: node --test tools/tablet_probe_trial_report.test.mjs
// Cleanup: none needed, the report is a pure function of the results.
import assert from 'node:assert/strict';
import { createRequire } from 'node:module';
import test from 'node:test';

const { buildTrialReport } = createRequire(import.meta.url)('./tablet-probe/trial-report.js');

const TRIAL = { startedAt: '2026-12-27 10:11:12', version: '0.1.32' };
const INCLINE_REJECTION = 'Treadmill rejected [03 14 00]: [80 03 04 00 00]';

const pointResult = details =>
  ({ reasons: [], warnings: [], measures: [], logSince: 'rozpoczęcia punktu', log: [], ...details });

// Only five of the nine points, so the title brings the number of the point: the place in the list
// would give another one
const RESULTS = [
  pointResult({
    id: 'connection', title: '1. Firmware i połączenie', verdict: 'ok', measures: ['Firmware 0.1.32'],
  }),
  pointResult({
    id: 'speed_and_incline',
    title: '4. 2,5 km/h i nachylenie 2%',
    verdict: 'error',
    reasons: ['Nachylenie 2% nie weszło w 10 s.'],
    warnings: [INCLINE_REJECTION],
    measures: ['Prędkość 2,5 km/h po 1,0 s'],
    log: [{ afterMs: 8000, level: 'W', text: INCLINE_REJECTION }],
  }),
  pointResult({ id: 'console_stop', title: '5. Stop z konsoli', verdict: 'ok', logSince: 'Stop' }),
  pointResult({
    id: 'console_pause',
    title: '8. Pauza na konsoli',
    verdict: 'note',
    measures: ['Po pauzie panel pokazuje „pas stoi”'],
  }),
  pointResult({ id: 'watch', title: '9. Zegarek po Stop', verdict: 'pending' }),
];

const REPORT = `Próba na bieżni (tl-no5), 2026-12-27 10:11:12
Firmware: 0.1.32
Zaliczone: 2, oblane: 1, zanotowane: 1, niewykonane: 1

1. Firmware i połączenie: ZALICZONY
   Pomiar: Firmware 0.1.32

4. 2,5 km/h i nachylenie 2%: OBLANY
   Powód: Nachylenie 2% nie weszło w 10 s.
   Ostrzeżenie: Treadmill rejected [03 14 00]: [80 03 04 00 00]
   Pomiar: Prędkość 2,5 km/h po 1,0 s
   Dziennik od rozpoczęcia punktu:
     +8,0 s W Treadmill rejected [03 14 00]: [80 03 04 00 00]

5. Stop z konsoli: ZALICZONY
   Dziennik od Stop: brak wpisów

8. Pauza na konsoli: ZANOTOWANY
   Pomiar: Po pauzie panel pokazuje „pas stoi”

9. Zegarek po Stop: NIEWYKONANY`;

test('report lists verdicts, measures and log excerpts', () => {
  assert.equal(buildTrialReport(TRIAL, RESULTS), REPORT);
});
