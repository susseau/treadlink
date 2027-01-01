// Proves the screens before a workout of the tablet page in components/web_server/web/tablet: fetching
// today's workout from the Garmin service or the reason why it failed, showing its plan, keeping it until
// midnight also after a reload, fetching it again and starting it on the device, in a headless Chrome with
// a substituted device and service. The harness removes its temporary directory after each page.
// Run: node --test tools/tablet_before_workout.test.mjs (CHROME_BIN replaces google-chrome)
import assert from 'node:assert/strict';
import test from 'node:test';
import {
  assertBox,
  assertButton,
  boxOf,
  findButton,
  installButtonControls,
  isVisible,
  pageSetup,
  readButtons,
  refusal,
  shownText,
  visibleInMain,
  withTabletPage,
} from './tablet_harness.mjs';

const CONNECTED = {
  wifi_state: 'connected',
  treadmill_connected: true,
  reconnecting: false,
  garmin_connected: true,
  hr_bpm: 142,
  speed_kmh: 9.4,
  incline_pct: 1,
  belt_stopped: false,
};
const IDLE = { ...CONNECTED, workout: { state: 'idle', name: null, duration_s: null } };
const RUNNING = {
  ...CONNECTED,
  workout: {
    state: 'running',
    name: 'Interwały 3 × 8 min',
    remaining_s: 2999,
    duration_s: 3000,
    distance_m: 2,
    step_remaining_s: 419,
  },
};
const PLAN = {
  name: 'Interwały 3 × 8 min',
  date: '2026-12-31',
  steps: [
    { kind: 'warmup', hr_low: 115, hr_high: 138, duration_s: 420 },
    {
      repeat: 3,
      steps: [
        { kind: 'interval', hr_low: 138, hr_high: 148, duration_s: 480 },
        { kind: 'recovery', hr_low: 115, hr_high: 138, duration_s: 180 },
      ],
    },
    { kind: 'cooldown', hr_low: 115, hr_high: 138, duration_s: 600 },
  ],
};
const OTHER_PLAN = {
  name: 'Spokojny bieg',
  date: '2026-12-31',
  steps: [{ kind: 'interval', hr_low: 115, hr_high: 138, duration_s: 1800 }],
};
const DEVICE_BODY_LIMIT_B = 6144;
const SERVICE_SILENT = 'Usługa treningów nie odpowiada. Sprawdź, czy NAS jest włączony.';

test('przed pobraniem jest zaproszenie', async () => {
  const { screen, fetches } = await openPage([IDLE], async (page) => {
    await page.reply(1);
    return { screen: page.window.readScreen(), fetches: page.todayRequests.length };
  });
  assertInvitation(screen);
  assert.equal(fetches, 0);
});

test('pobranie pokazuje nazwę, czas i godzinę', async () => {
  const { screen, urls } = await openPage([IDLE], async (page) => {
    page.setClock('18:40');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    return { screen: page.window.readScreen(), urls: page.todayRequests.map(({ url }) => url) };
  });
  assert.deepEqual(urls, ['http://garmin.test/api/workout/today']);
  assertTexts(screen, ['Interwały 3 × 8 min', 'Z Garmina, pobrano o 18:40']);
  assert.equal(screen.duration, '50:00');
  assertButton(screen, { label: 'Rozpocznij', isDisabled: false });
});

test('końcowy ukośnik adresu nie psuje żądania', async () => {
  const urls = await openPage([IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    return page.todayRequests.map(({ url }) => url);
  }, { configReplies: [configWith('http://garmin.test/garmin/')] });
  assert.deepEqual(urls, ['http://garmin.test/garmin/api/workout/today']);
});

test('w trakcie pobierania przycisk jest nieaktywny', async () => {
  const { screen, fetches } = await openPage([IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    // Shorter than the answer with the address of the service takes
    await page.wait(10);
    page.window.tapButton('Pobieranie…');
    await page.wait(200);
    return { screen: page.window.readScreen(), fetches: page.todayRequests.length };
  }, { todayReplies: ['hang'] });
  assertButton(screen, { label: 'Pobieranie…', isDisabled: true });
  assert.equal(fetches, 1);
});

test('Rozpocznij wysyła plan z rodzajami kroków', async () => {
  const bodies = await startedWorkoutBodies(PLAN);
  assert.equal(bodies.length, 1);
  assert.deepEqual(JSON.parse(bodies[0]), PLAN);
  assert.doesNotMatch(bodies[0], /\n|[{,:[] /, 'the body has indentation');
});

test('Rozpocznij włącza pełny ekran, nie czekając na odpowiedź urządzenia', async () => {
  const element = await openPage([IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.window.tapButton('Rozpocznij');
    // The browser allows the full screen only in the handling of the touch itself
    return page.window.document.fullscreenElement?.tagName ?? 'none';
  }, { startReplies: ['hang'] });
  assert.equal(element, 'HTML');
});

test('Rozpocznij nie wyłącza włączonego pełnego ekranu', async () => {
  const element = await openPage([IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    await page.window.document.documentElement.requestFullscreen();
    page.window.tapButton('Rozpocznij');
    await page.wait(200);
    return page.window.document.fullscreenElement?.tagName ?? 'none';
  });
  assert.equal(element, 'HTML');
});

test('trening rusza także bez pełnego ekranu', async () => {
  for (const fullScreen of ['rejected', 'unavailable']) {
    const starts = await openPage([IDLE], async (page) => {
      await page.reply(1);
      page.window.tapButton('Pobierz trening');
      await page.wait(200);
      page.window.tapButton('Rozpocznij');
      await page.wait(200);
      return page.startRequests.length;
    }, { fullScreen });
    assert.equal(starts, 1, fullScreen);
  }
});

test('po odmowie startu można spróbować ponownie', async () => {
  const { afterRefusal, starts } = await openPage([IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.window.tapButton('Rozpocznij');
    await page.wait(200);
    const screen = page.window.readScreen();
    page.window.tapButton('Rozpocznij');
    await page.wait(200);
    return { afterRefusal: screen, starts: page.startRequests.length };
  }, { startReplies: ['error', { status: 'armed' }] });
  assertButton(afterRefusal, { label: 'Rozpocznij', isDisabled: false });
  assert.equal(starts, 2);
});

test('po udanym starcie przycisk czeka na zmianę stanu najwyżej 3 s', async () => {
  assert.deepEqual(await startLockFor({ status: 'armed' }), {
    afterTap: { label: 'Rozpocznij', isDisabled: true },
    beforeLimit: { label: 'Rozpocznij', isDisabled: true },
    afterLimit: { label: 'Rozpocznij', isDisabled: false },
    starts: 1,
  });
});

test('start bez odpowiedzi blokuje przycisk do limitu żądania', async () => {
  assert.deepEqual(await startLockFor('hang'), {
    afterTap: { label: 'Rozpocznij', isDisabled: true },
    beforeLimit: { label: 'Rozpocznij', isDisabled: true },
    afterLimit: { label: 'Rozpocznij', isDisabled: false },
    starts: 1,
  });
});

test('zmiana stanu odblokowuje przycisk przed upływem 3 s', async () => {
  const replies = [IDLE, armedWith('Interwały 3 × 8 min'), IDLE];
  const { screen, elapsed } = await openPage(replies, async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.window.tapButton('Rozpocznij');
    await page.reply(3);
    const elapsedMs = page.requests[2].endedAt - page.startRequests[0].startedAt;
    return { screen: page.window.readScreen(), elapsed: elapsedMs };
  });
  assert.ok(elapsed < 2500, `the state changed ${elapsed} ms after the start`);
  assertButton(screen, { label: 'Rozpocznij', isDisabled: false });
});

test('tuż po treningu dotknięcie Rozpocznij nie uruchamia go od nowa', async () => {
  const replies = [IDLE, RUNNING, IDLE];
  const { locked, startsWhileLocked, unlocked, startsAfterUnlock } = await openPage(replies, async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.reply(3);
    page.window.tapButton('Rozpocznij');
    // Just before the end of the 3 s lock
    await page.wait(2700);
    const lockedScreen = page.window.readScreen();
    page.window.tapButton('Rozpocznij');
    await page.wait(100);
    const earlyStarts = page.startRequests.length;
    await page.wait(400);
    const unlockedScreen = page.window.readScreen();
    page.window.tapButton('Rozpocznij');
    await page.wait(200);
    return {
      locked: lockedScreen,
      startsWhileLocked: earlyStarts,
      unlocked: unlockedScreen,
      startsAfterUnlock: page.startRequests.length,
    };
  });
  assertButton(locked, { label: 'Rozpocznij', isDisabled: true });
  assert.equal(startsWhileLocked, 0);
  assertButton(unlocked, { label: 'Rozpocznij', isDisabled: false });
  assert.equal(startsAfterUnlock, 1);
});

test('bez adresu usługi nie ma żądania', async () => {
  for (const configReply of [configWith(''), 'offline']) {
    const requestCounts = await openPage([IDLE], async (page) => {
      await page.reply(1);
      page.window.tapButton('Pobierz trening');
      await page.wait(200);
      return { configReads: page.configRequests.length, fetches: page.todayRequests.length };
    }, { configReplies: [configReply] });
    const message = `config: ${JSON.stringify(configReply)}`;
    assert.deepEqual(requestCounts, { configReads: 1, fetches: 0 }, message);
  }
});

test('nieudane pobranie podaje przyczynę', async () => {
  const cases = [
    {
      reply: refusal(503, { error: 'login_required' }),
      detail: 'Zaloguj się ponownie do Garmina na komputerze',
    },
    { reply: refusal(502, { error: 'garmin_error' }), detail: 'Garmin nie odpowiada, spróbuj później' },
    { reply: unsupportedWorkout('no_hr_range'), detail: 'Trening ma krok bez zakresu tętna' },
    { reply: unsupportedWorkout('not_timed'), detail: 'Trening ma krok bez czasu trwania' },
    { reply: unsupportedWorkout('too_short'), detail: 'Krok albo trening jest za krótki' },
    { reply: unsupportedWorkout('too_long'), detail: 'Trening jest dłuższy niż 2 godziny' },
    { reply: unsupportedWorkout('too_many_steps'), detail: 'Trening ma ponad 64 kroki' },
    { reply: unsupportedWorkout('no_details'), detail: 'Garmin nie podał kroków treningu' },
    { reply: unsupportedWorkout('bad_structure'), detail: 'Nieznany układ kroków treningu' },
    {
      reply: refusal(422, { error: 'unsupported_workout' }),
      detail: 'TreadLink nie obsługuje tego treningu',
    },
    { reply: unsupportedWorkout('other'), detail: 'TreadLink nie obsługuje tego treningu' },
    { reply: 'offline', detail: SERVICE_SILENT },
    { reply: 'not-json', detail: SERVICE_SILENT },
    { reply: {}, detail: SERVICE_SILENT },
    {
      reply: { ...PLAN, steps: [{ repeat: 65, steps: [{ hr_low: 115, hr_high: 138, duration_s: 60 }] }] },
      detail: SERVICE_SILENT,
    },
    { reply: refusal(500, { error: 'unknown_error' }), detail: SERVICE_SILENT },
  ];
  for (const { reply, detail } of cases) {
    const { screen } = await fetchAt1842({ todayReplies: [reply] });
    assertFetchFailure(screen, detail);
  }
});

test('usługa bez odpowiedzi kończy się po 20 s', async () => {
  const { screen, request } = await openPage([IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(20_500);
    return { screen: page.window.readScreen(), request: page.todayRequests[0] };
  }, { todayReplies: ['hang'] });
  const duration = request.endedAt - request.startedAt;
  assert.ok(Math.abs(duration - 20_000) <= 100, `the request took ${duration} ms`);
  assertFetchFailure(screen, SERVICE_SILENT);
});

test('bez adresu usługi jest prośba o wpisanie', async () => {
  const { screen, fetches } = await fetchAt1842({ configReplies: [configWith('')] });
  assertFetchFailure(screen, 'Wpisz adres usługi Garmin w ustawieniach starego panelu.');
  assert.equal(fetches, 0);
});

test('bez ustawień urządzenia jest inny powód', async () => {
  const { screen } = await fetchAt1842({ configReplies: ['offline'] });
  assertFetchFailure(screen, 'Brak połączenia z TreadLink.');
});

test('ponowienie pobiera plan', async () => {
  const { beforeRetry, afterRetry } = await retryFetch({ todayReplies: ['offline', PLAN] });
  assertButton(beforeRetry, { label: 'Spróbuj ponownie', isDisabled: false });
  assertPlan(afterRetry);
});

test('adres wpisany po błędzie działa bez odświeżania', async () => {
  const { beforeRetry, afterRetry, fetchesBeforeRetry, urls } = await retryFetch({
    configReplies: [configWith(''), configWith('http://garmin.test')],
  });
  assertButton(beforeRetry, { label: 'Spróbuj ponownie', isDisabled: false });
  assert.equal(fetchesBeforeRetry, 0);
  assert.deepEqual(urls, ['http://garmin.test/api/workout/today']);
  assertPlan(afterRetry);
});

test('dzień bez treningu', async () => {
  for (const error of ['rest_day', 'no_workout']) {
    const { screen } = await fetchAt1842({ todayReplies: [refusal(404, { error })] });
    assertTexts(screen, [
      'Dziś bez treningu',
      'W Garminie nie ma planu na dziś. Sprawdzono o 18:42.',
    ]);
    assertButton(screen, { label: 'Sprawdź ponownie', isDisabled: false });
  }
});

test('sprawdzenie ponownie pobiera nowy plan', async () => {
  const { beforeRetry, afterRetry } = await retryFetch({
    todayReplies: [refusal(404, { error: 'rest_day' }), PLAN],
  });
  assertButton(beforeRetry, { label: 'Sprawdź ponownie', isDisabled: false });
  assertPlan(afterRetry);
});

test('w trakcie ponowienia zostaje powód, a przycisk jest nieaktywny', async () => {
  const cases = [
    { reply: 'offline', texts: ['Nie udało się pobrać', SERVICE_SILENT] },
    {
      reply: refusal(404, { error: 'rest_day' }),
      texts: ['Dziś bez treningu', 'W Garminie nie ma planu na dziś. Sprawdzono o 18:42.'],
    },
  ];
  for (const { reply, texts } of cases) {
    const { afterRetry, urls } = await retryFetch({ todayReplies: [reply, 'hang'] });
    assert.equal(urls.length, 2);
    assertTexts(afterRetry, texts);
    assertButton(afterRetry, { label: 'Pobieranie…', isDisabled: true });
  }
});

test('godzina sprawdzenia nie idzie za zegarem', async () => {
  const screen = await openPage([IDLE], async (page) => {
    page.setClock('18:42');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.setClock('18:50');
    // The page draws the screen again with each status
    await page.reply(page.requests.length + 1);
    return page.window.readScreen();
  }, { todayReplies: [refusal(404, { error: 'rest_day' })] });
  assertTexts(screen, ['W Garminie nie ma planu na dziś. Sprawdzono o 18:42.']);
});

test('obcy trening nie dostaje danych planu', async () => {
  const { fetched, armed } = await screensBeforeAndAfterArming(PLAN, armedWith('Interwały'));
  assertTexts(fetched, ['Interwały 3 × 8 min']);
  assertTexts(armed, ['Interwały']);
  assert.equal(armed.duration, '50:00');
  assertNoFetchTime(armed);
});

test('ta sama nazwa z innym czasem to obcy trening', async () => {
  const { armed } = await screensBeforeAndAfterArming(PLAN, armedWith('Interwały 3 × 8 min', 1800));
  assertTexts(armed, ['Interwały 3 × 8 min']);
  assert.equal(armed.duration, '30:00');
  assertNoFetchTime(armed);
});

test('trening bez nazwy i bez planu na tablecie ma nazwę zastępczą', async () => {
  const screen = await openPage([armedWith(null, 1800)], async (page) => {
    await page.reply(1);
    return page.window.readScreen();
  });
  assertTexts(screen, ['Trening']);
  assert.equal(screen.duration, '30:00');
  assertNoFetchTime(screen);
  assert.deepEqual(screen.buttons.filter(({ label }) => label === 'Rozpocznij'), []);
});

test('ucięta nazwa pasuje do planu', async () => {
  // The device keeps 63 B of a name, which would cut the two bytes of ż in half
  const nameOnDevice = 'a'.repeat(62);
  const plan = { ...PLAN, name: `${nameOnDevice}żółw` };
  const { armed } = await screensBeforeAndAfterArming(plan, armedWith(nameOnDevice));
  assertTexts(armed, [`${nameOnDevice}żółw`, 'Z Garmina, pobrano o 18:40']);
});

test('długi trening mieści się w limicie urządzenia', async () => {
  const step = { kind: 'interval', hr_low: 138, hr_high: 148, duration_s: 110 };
  const longWorkout = { name: 'Długi trening', date: '2026-12-31', steps: Array(64).fill(step) };

  const [body] = await startedWorkoutBodies(longWorkout);
  const size = Buffer.byteLength(body);
  assert.ok(size <= DEVICE_BODY_LIMIT_B, `the body has ${size} B`);
  assert.equal(JSON.parse(body).steps.filter(({ kind }) => kind === 'interval').length, 64);
});

test('z pobrania do ekranu treningu', async () => {
  const replies = [IDLE, armedWith('Interwały 3 × 8 min'), RUNNING];
  const { screen, starts } = await openPage(replies, async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    // The next status, which is the armed one, comes about a second after the first
    page.window.tapButton('Rozpocznij');
    await page.reply(3);
    return { screen: page.window.readScreen(), starts: page.startRequests.length };
  });
  assert.equal(starts, 1);
  assert.ok(screen.numberLabels.includes('Tętno'), `numbers: ${screen.numberLabels.join(', ')}`);
  assertButton(screen, { label: 'Zakończ', isDisabled: false });
});

test('po treningu wraca pobrany plan', async () => {
  const { during, after, fetches } = await openPage([IDLE, RUNNING, IDLE], async (page) => {
    page.setClock('18:40');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.setClock('19:35');
    await page.reply(2);
    const workoutScreen = page.window.readScreen();
    await page.reply(3);
    // "Rozpocznij" is locked for 3 s after a workout
    await page.wait(3000);
    return {
      during: workoutScreen,
      after: page.window.readScreen(),
      fetches: page.todayRequests.length,
    };
  });
  assert.ok(during.numberLabels.includes('Tętno'), `numbers: ${during.numberLabels.join(', ')}`);
  assertTexts(after, ['Interwały 3 × 8 min', 'Z Garmina, pobrano o 18:40']);
  assert.equal(after.duration, '50:00');
  assertButton(after, { label: 'Rozpocznij', isDisabled: false });
  assert.equal(fetches, 1);
});

test('plan wraca po odświeżeniu', async () => {
  const { screen, fetchesAfterReload } = await openPage([IDLE], async (page) => {
    page.setClock('18:40');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    await page.reload();
    await page.reply(1);
    return { screen: page.window.readScreen(), fetchesAfterReload: page.todayRequests.length };
  });
  assertPlan(screen);
  assertTexts(screen, ['Z Garmina, pobrano o 18:40']);
  assert.equal(screen.duration, '50:00');
  assert.equal(screen.phaseCount, 8);
  assert.equal(fetchesAfterReload, 0);
});

test('odświeżenie w oczekiwaniu na pas zostawia fazy', async () => {
  const replies = [IDLE, armedWith('Interwały 3 × 8 min')];
  const screen = await openPage(replies, async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.reply(2);
    await page.reload();
    // The replies start from the first one after a reload, so the second one is armed again
    await page.reply(2);
    return page.window.readScreen();
  });
  assertButton(screen, { label: 'Anuluj', isDisabled: false });
  assert.equal(screen.phaseCount, 8);
});

test('wczorajszy plan nie wraca', async () => {
  const { fetched, reloaded } = await openPage([IDLE], async (page) => {
    page.setClock('18:40', -1);
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    const beforeReload = page.window.readScreen();
    // The clock goes back to the real time, so to the next day
    await page.reload();
    await page.reply(1);
    return { fetched: beforeReload, reloaded: page.window.readScreen() };
  });
  assertPlan(fetched);
  assertInvitation(reloaded);
});

test('plan znika po północy', async () => {
  const { beforeMidnight, afterMidnight } = await screensAroundMidnight(PLAN);
  assertPlan(beforeMidnight);
  assertInvitation(afterMidnight);
});

test('pobranie przez północ nie daje planu na nowy dzień', async () => {
  const { screen, fetches } = await openPage([IDLE], async (page) => {
    page.setClock('23:59');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    page.setClock('00:01', 1);
    await page.wait(200);
    return { screen: page.window.readScreen(), fetches: page.todayRequests.length };
  });
  assertInvitation(screen);
  assert.equal(fetches, 1);
});

test('dzień bez treningu znika po północy', async () => {
  const { beforeMidnight, afterMidnight } = await screensAroundMidnight(refusal(404, { error: 'rest_day' }));
  assertTexts(beforeMidnight, ['Dziś bez treningu']);
  assertInvitation(afterMidnight);
});

test('uszkodzony zapis nie psuje strony', async () => {
  const reloads = await openPage([IDLE], async (page) => {
    const withEmptyStep = (saved) => {
      const plan = JSON.parse(saved);
      return JSON.stringify({ ...plan, workout: { ...plan.workout, steps: [null] } });
    };
    const withTooManyRepeats = (saved) => {
      const plan = JSON.parse(saved);
      const steps = [{ repeat: 65, steps: [{ hr_low: 115, hr_high: 138, duration_s: 60 }] }];
      return JSON.stringify({ ...plan, workout: { ...plan.workout, steps } });
    };
    const damages = [() => '{', () => 'null', () => '{"workout":{}}', withEmptyStep, withTooManyRepeats];
    const results = [];
    for (const damage of damages) {
      await page.reply(1);
      page.window.tapButton('Pobierz trening');
      await page.wait(200);
      const damagedText = page.window.damageSavedPlan(damage);
      await page.reload();
      await page.reply(1);
      results.push({ damagedText, screen: page.window.readScreen(), errors: [...page.errors] });
    }
    return results;
  });
  assert.equal(reloads.length, 5);
  for (const { damagedText, screen, errors } of reloads) {
    assertInvitation(screen);
    assert.deepEqual(errors, [], `saved plan: ${damagedText}`);
  }
});

test('bez pamięci przeglądarki plan działa do odświeżenia', async () => {
  const screen = await openPage([IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    // The page draws the screen again with each status
    await page.reply(page.requests.length + 1);
    return page.window.readScreen();
  }, { prepareStorage: () => blockStorage('getItem', 'setItem') });
  assertPlan(screen);
});

test('ponowne pobranie zmienia plan', async () => {
  const { during, after } = await refetchAt1855({ todayReplies: [PLAN, OTHER_PLAN] });
  assertButton(during, { label: 'Pobieranie…', isDisabled: true });
  assertButton(during, { label: 'Rozpocznij', isDisabled: true });
  assertTexts(after, ['Spokojny bieg']);
  assert.equal(after.duration, '30:00');
  assertButton(after, { label: 'Z Garmina, pobrano o 18:55', isDisabled: false });
  assertButton(after, { label: 'Rozpocznij', isDisabled: false });
});

test('nieudane ponowne pobranie zostawia plan', async () => {
  const { after } = await refetchAt1855({ todayReplies: [PLAN, 'offline'] });
  assertPlan(after);
  assertTexts(after, [SERVICE_SILENT]);
  assertButton(after, { label: 'Z Garmina, pobrano o 18:40', isDisabled: false });
});

test('w trakcie startu nie można pobrać planu ponownie', async () => {
  const refreshLabel = 'Z Garmina, pobrano o 18:40';
  const { during, after, fetches } = await openPage([IDLE], async (page) => {
    page.setClock('18:40');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.window.tapButton('Rozpocznij');
    // Shorter than the answer to the start takes
    await page.wait(10);
    const duringStart = page.window.readScreen();
    page.window.tapButton('Z Garmina, pobrano o 18:40');
    // Longer than the page waits for the answer to the start
    await page.wait(3500);
    return {
      during: duringStart,
      after: page.window.readScreen(),
      fetches: page.todayRequests.length,
    };
  }, { startReplies: ['hang'] });
  assertButton(during, { label: refreshLabel, isDisabled: true });
  assert.equal(fetches, 1);
  assertButton(after, { label: refreshLabel, isDisabled: false });
});

test('nieudane ponowne pobranie nie zasłania instrukcji o pasie', async () => {
  const replies = [IDLE, armedWith('Interwały 3 × 8 min')];
  const { screen, armedAt, failedAt } = await openPage(replies, async (page) => {
    page.setClock('18:40');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.window.tapButton('Z Garmina, pobrano o 18:40');
    // Longer than the page waits for the service
    await page.wait(20_500);
    return {
      screen: page.window.readScreen(),
      armedAt: page.requests[1].endedAt,
      failedAt: page.todayRequests[1].endedAt,
    };
  }, { todayReplies: [PLAN, 'hang'] });
  assert.ok(armedAt < failedAt, 'the fetching failed before the workout was armed');
  assertTexts(screen, ['Uruchom pas na bieżni']);
  assert.ok(!screen.texts.includes(SERVICE_SILENT), `texts: ${screen.texts.join(' | ')}`);
});

test('odwołany trening znika', async () => {
  const { after, afterReload } = await refetchAt1855({
    todayReplies: [PLAN, refusal(404, { error: 'rest_day' })],
  });
  assertTexts(after, ['Dziś bez treningu']);
  assertInvitation(afterReload);
});

test('nieudane kasowanie zapisu nie psuje strony', async () => {
  for (const error of ['rest_day', 'no_workout']) {
    const { after, afterReload, errors } = await refetchAt1855({
      todayReplies: [PLAN, refusal(404, { error })],
      prepareStorage: () => blockStorage('removeItem'),
    });
    assertTexts(after, ['Dziś bez treningu']);
    assertInvitation(afterReload);
    assert.deepEqual(errors, [], error);
  }
});

test('zapis nie do ruszenia nie psuje strony', async () => {
  const { refetched, afterNextStatus, errors } = await openPage([IDLE], async (page) => {
    page.setClock('18:40');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.window.blockStorage('removeItem', 'setItem');
    page.window.tapButton('Z Garmina, pobrano o 18:40');
    await page.wait(200);
    const afterRefetch = page.window.readScreen();
    await page.reply(page.requests.length + 1);
    return { refetched: afterRefetch, afterNextStatus: page.window.readScreen(), errors: page.errors };
  }, { todayReplies: [PLAN, refusal(404, { error: 'rest_day' })] });
  assertTexts(refetched, ['Dziś bez treningu']);
  assertTexts(afterNextStatus, ['Dziś bez treningu']);
  assert.deepEqual(errors, []);
});

test('nieudany zapis nowszego planu nie przywraca starszego', async () => {
  const { refetched, afterReload } = await openPage([IDLE], async (page) => {
    page.setClock('18:40');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.window.blockStorage('setItem');
    page.window.tapButton('Z Garmina, pobrano o 18:40');
    await page.wait(200);
    const afterRefetch = page.window.readScreen();
    await page.reload();
    await page.reply(1);
    return { refetched: afterRefetch, afterReload: page.window.readScreen() };
  }, { todayReplies: [PLAN, OTHER_PLAN] });
  assertTexts(refetched, ['Spokojny bieg']);
  assertInvitation(afterReload);
});

test('przed pierwszym statusem nic nie widać', async () => {
  const mainCounts = await openPage(['hang', IDLE], async (page) => {
    const countMains = () => page.window.document.querySelectorAll('main').length;
    await page.wait(500);
    const beforeStatus = countMains();
    await page.reply(2);
    return { beforeStatus, afterStatus: countMains() };
  });
  assert.deepEqual(mainCounts, { beforeStatus: 0, afterStatus: 1 });
});

test('komunikat i przycisk stoją tak jak w projekcie', async () => {
  const { title, button } = await openPage([IDLE], async (page) => {
    await page.reply(1);
    return {
      title: page.window.readTextBox('Gotowy do pobrania'),
      button: page.window.readButtonBox('Pobierz trening'),
    };
  });
  assertBox(title, { x: 112, y: 220 }, 'Gotowy do pobrania');
  assertBox(button, { x: 212, y: 528, width: 600, height: 96 }, 'Pobierz trening');
});

test('godzina pobrania stoi w tym samym miejscu jako przycisk i jako tekst', async () => {
  const replies = [IDLE, armedWith('Interwały 3 × 8 min')];
  const { button, buttonText, armedText } = await openPage(replies, async (page) => {
    const source = 'Z Garmina, pobrano o 18:40';
    page.setClock('18:40');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    const buttonBox = page.window.readButtonBox(source);
    const textBox = page.window.readLineBox(source);
    await page.reply(2);
    return { button: buttonBox, buttonText: textBox, armedText: page.window.readLineBox(source) };
  });
  assert.ok(button.height >= 48, `the button is ${button.height} px high`);
  assertBox(buttonText, { x: 32, y: 166 }, 'text of the button');
  assertBox(armedText, { x: 32, y: 166 }, 'text while waiting for the belt');
});

function configWith(garmin_url) {
  return { garmin_url, hr_max_bpm: 175, speed_max_kmh: 11, treadmill_addr: '' };
}

function armedWith(name, duration_s = 3000) {
  return { ...CONNECTED, workout: { state: 'armed', name, duration_s } };
}

function unsupportedWorkout(reason) {
  return refusal(422, { error: 'unsupported_workout', reason });
}

function fetchAt1842(options) {
  return openPage([IDLE], async (page) => {
    page.setClock('18:42');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    return { screen: page.window.readScreen(), fetches: page.todayRequests.length };
  }, options);
}

// Fetches the workout at 18:42 and taps the only button of the screen that follows, whatever its label is
function retryFetch(options) {
  return openPage([IDLE], async (page) => {
    page.setClock('18:42');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    const beforeRetry = page.window.readScreen();
    const fetchesBeforeRetry = page.todayRequests.length;
    page.window.tapButton(beforeRetry.buttons[0].label);
    await page.wait(200);
    return {
      beforeRetry,
      fetchesBeforeRetry,
      afterRetry: page.window.readScreen(),
      urls: page.todayRequests.map(({ url }) => url),
    };
  }, options);
}

// Fetches the workout at 18:42 and reads the screen again at the first status of the next day
function screensAroundMidnight(todayReply) {
  return openPage([IDLE], async (page) => {
    page.setClock('18:42');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    const beforeMidnight = page.window.readScreen();
    page.setClock('00:01', 1);
    await page.reply(page.requests.length + 1);
    return { beforeMidnight, afterMidnight: page.window.readScreen() };
  }, { todayReplies: [todayReply] });
}

// Fetches the plan at 18:40 and again at 18:55, then reloads the page. errors come from both loads.
function refetchAt1855(options) {
  return openPage([IDLE], async (page) => {
    page.setClock('18:40');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.setClock('18:55');
    page.window.tapButton('Z Garmina, pobrano o 18:40');
    // Shorter than the answer with the address of the service takes
    await page.wait(10);
    const during = page.window.readScreen();
    await page.wait(200);
    const after = page.window.readScreen();
    const errorsBeforeReload = [...page.errors];
    await page.reload();
    await page.reply(1);
    return {
      during,
      after,
      afterReload: page.window.readScreen(),
      errors: [...errorsBeforeReload, ...page.errors],
    };
  }, options);
}

// Fetches the workout, starts it and returns the bodies of the start requests
function startedWorkoutBodies(workout) {
  return openPage([IDLE], async (page) => {
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.window.tapButton('Rozpocznij');
    await page.wait(200);
    return page.startRequests.map(({ body }) => body);
  }, { todayReplies: [workout] });
}

// Starts the fetched plan while the status stays idle, and reads the start button around the 3 s limit.
// Taps it again just before the limit, which a locked button has to ignore.
function startLockFor(startReply) {
  return openPage([IDLE], async (page) => {
    const readStartButton = () =>
      page.window.readScreen().buttons.find(({ label }) => label === 'Rozpocznij');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    page.window.tapButton('Rozpocznij');
    // Shorter than the answer to the start takes
    await page.wait(10);
    const afterTap = readStartButton();
    await page.wait(2790);
    const beforeLimit = readStartButton();
    page.window.tapButton('Rozpocznij');
    await page.wait(500);
    return { afterTap, beforeLimit, afterLimit: readStartButton(), starts: page.startRequests.length };
  }, { startReplies: [startReply] });
}

// Fetches the plan at 18:40, then the device reports the given armed status
function screensBeforeAndAfterArming(plan, armedStatus) {
  return openPage([IDLE, armedStatus], async (page) => {
    page.setClock('18:40');
    await page.reply(1);
    page.window.tapButton('Pobierz trening');
    await page.wait(200);
    const fetched = page.window.readScreen();
    await page.reply(2);
    return { fetched, armed: page.window.readScreen() };
  }, { todayReplies: [plan] });
}

// prepareStorage runs in the page before its scripts, on every load
function openPage(replies, runScenario, { prepareStorage = () => {}, ...options } = {}) {
  const helpers = [
    boxOf,
    findButton,
    readButtons,
    findText,
    visibleTexts,
    visibleInMain,
    isVisible,
    shownText,
    blockStorage,
  ];
  const beforeLoad = pageSetup(
    helpers,
    [prepareStorage, installScreenReaders, installButtonControls, installStorageControls],
  );
  const pageOptions = { replies, todayReplies: [PLAN], startReplies: [{ status: 'armed' }], beforeLoad };
  return withTabletPage({ ...pageOptions, ...options }, runScenario);
}

function assertTexts(screen, expectedTexts) {
  for (const text of expectedTexts) {
    assert.ok(screen.texts.includes(text), `no "${text}" among: ${screen.texts.join(' | ')}`);
  }
}

function assertInvitation(screen) {
  assertTexts(screen, ['Gotowy do pobrania', 'Dzisiejszy trening z Garmina']);
  assertButton(screen, { label: 'Pobierz trening', isDisabled: false });
}

function assertFetchFailure(screen, detail) {
  assertTexts(screen, ['Nie udało się pobrać', detail]);
  assertButton(screen, { label: 'Spróbuj ponownie', isDisabled: false });
}

function assertPlan(screen) {
  assertTexts(screen, ['Interwały 3 × 8 min']);
  assertButton(screen, { label: 'Rozpocznij', isDisabled: false });
}

function assertNoFetchTime(screen) {
  assert.deepEqual(screen.texts.filter((text) => text.includes('pobrano')), []);
}

// The functions from here on run in the page before its scripts, so they can use only the browser and
// each other. Scenarios run in the browser too and cannot reach the functions of this file, so the
// installers put the readers and controls on the window.

function installScreenReaders() {
  window.readScreen = () => {
    const numbers = visibleInMain('[role="group"][aria-label]');
    const duration = numbers.find((element) => element.getAttribute('aria-label') === 'Czas treningu');
    return {
      texts: visibleTexts().map(shownText),
      // null when the page does not show the duration
      duration: duration ? shownText(duration) : null,
      numberLabels: numbers.map((element) => element.getAttribute('aria-label')),
      phaseCount: visibleInMain('ol[aria-label="Fazy treningu"] > li').length,
      buttons: readButtons(),
    };
  };

  window.readTextBox = (text) => boxOf(findText(text));

  // The line of text itself, without the padding of its element
  window.readLineBox = (text) => {
    const line = document.createRange();
    line.selectNodeContents(findText(text));
    return boxOf(line);
  };
}

function installStorageControls() {
  const PLAN_STORAGE_KEY = 'treadlink-tablet-plan';

  window.blockStorage = blockStorage;

  // Saves and returns what damage(saved) makes of the saved text
  window.damageSavedPlan = (damage) => {
    const saved = localStorage.getItem(PLAN_STORAGE_KEY);
    if (!saved) throw new Error(`The page saved no plan under ${PLAN_STORAGE_KEY}`);

    const damagedText = damage(saved);
    localStorage.setItem(PLAN_STORAGE_KEY, damagedText);
    return damagedText;
  };
}

function blockStorage(...methods) {
  for (const method of methods) {
    Storage.prototype[method] = () => {
      throw new DOMException(`The test blocks ${method}`, 'SecurityError');
    };
  }
}

function findText(text) {
  const element = visibleTexts().find((candidate) => shownText(candidate) === text);
  if (!element) throw new Error(`The page has no text "${text}"`);
  return element;
}

function visibleTexts() {
  return visibleInMain('*').filter((element) =>
    element.children.length === 0 && element.textContent.trim() !== '');
}
