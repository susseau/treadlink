# Ustalenia: tl-nif

Bazuje na `docs/archive/discovery/specs/2026-12-14-tl-z8m.1-ustalenia.md`
(sprawdzone ponownie: regulator, workout, symulator, endpointy).

## Obszary

### Jak działa regulator dziś

- Parametry domyślne: cykl 5 s, średnia HR 10 s, trend LSQ 30 s, horyzont
  30 s, wzmocnienie 0,05 km/h/bpm, max krok 0,5 km/h, narastanie 2,4 km/h/min
  (`components/hr_regulator/hr_regulator.c:9-18`).
- Błąd liczony od prognozy HR (średnia + trend × horyzont); w zakresie
  błąd 0 = brak zmiany; zakres bez histerezy
  (`components/hr_regulator/hr_regulator.c:77-85`, `:137-146`).
- Regulator czysto proporcjonalny, bez członu całkującego; krok zaokrąglany
  do 0,1 km/h, zmiana < 0,05 km/h pomijana
  (`components/hr_regulator/hr_regulator.c:63-69`, `:148-157`).
- Spadek ograniczony tylko `max_step_kmh`, wzrost dodatkowo narastaniem
  (`components/hr_regulator/hr_regulator.c:152-156`).
- Bufor 64 próbek HR (`components/hr_regulator/include/hr_regulator.h:11`).
- Kontrakt publiczny: `hr_reg_init/set_range/add_sample/step`,
  `hr_reg_params_t`, `HR_REG_DEFAULT_PARAMS`
  (`components/hr_regulator/include/hr_regulator.h:13-53`).

### Skąd próbki HR i prędkość

- Próbka dodawana przy każdym pakiecie 2ACD z HR > 0, gdy pole elapsed rosło
  w ostatnich 5 s — także gdy bieżnia powtarza tę samą wartość HR
  (`components/workout/workout.c:228-235`).
- Regulator startuje od prędkości z telemetrii, nie od celu
  (`components/workout/workout.c:346-358`).
- `workout_tick` co ~1 s woła regulator tylko w `running` przy pasie w ruchu
  (`components/workout/workout.c:287-302`,
  `components/workout_service/workout_service.c:48-55`).
- Ręczna zmiana z konsoli > 0,3 km/h od potwierdzonego celu przyjmowana jako
  cel (`components/workout/workout.c:206-225`).

### Symulator i testy

- Model: HR = 70 + 8 bpm/km/h × prędkość, pierwszy rząd tau 45 s, szum ±2,
  opóźnienie bieżni 3 s; liniowy, jedna stała czasowa wzrostu i spadku
  (`test/support/sim/runner_sim.c:48-54`, `test/test_regulator_sim/test_main.c:36-45`).
- Symulator mierzy HR przy każdym wywołaniu (co 1 s w teście), bez
  przytrzymania wartości ~5 s jak na bieżni
  (`test/support/sim/runner_sim.c:26-35`).
- Kryteria testu: wejście w zakres ≤ 240 s, po wejściu ≤ 30 s ciągiem poza
  zakresem, prędkość ≤ max; porównanie z regulatorem schodkowym (baseline)
  (`test/test_regulator_sim/test_main.c:143-146`, `:176-205`).
- Brak miary oscylacji prędkości (liczba zmian, zmiany kierunku) w testach
  (`test/test_regulator_sim/test_main.c:14-31`).

### Zapis przebiegu do pobrania

- Brak zapisu przebiegu; jest tylko log tekstowy 50 wpisów
  (`components/web_server/web_log.h:7-17`).
- Status treningu w `/api/status` przez `workout_api_status_json`
  (`components/web_server/workout_api.c:87-92`); endpointy treningu
  `/api/workout/start|stop` (`components/web_server/workout_api.c:71-76`).
- Panel odpytuje `/api/status` (`components/web_server/web/index.html:599`);
  brak pobierania plików w panelu (brak `Blob`/`download`).
- PSRAM niewłączony (`sdkconfig.seeed_xiao_esp32s3:240-241` tylko
  `SOC_SPIRAM_SUPPORTED`); brak partycji danych na pliki
  (`partitions.csv`) — zapis tylko w RAM albo po stronie przeglądarki.

## Istniejące odpowiedniki

- `test/support/sim/step_regulator.c` — baseline jak qdomyos (0,2 km/h co
  10 s, średnia 20 s) tylko w testach
  (`test/support/sim/step_regulator.h:6-8`).
- Zapis przebiegu — brak.

## Reguły

- `clean-code` — zmiana kodu C regulatora, workout, panelu.
- `tdd` — regulator i symulator testowane przed kodem.
- `languages` — język kodu i UI.
- `documentation` — README: opis regulatora i pobierania przebiegu.

## Luki

- Częstotliwość pakietów 2ACD z Centr Runr-S (zakładane ~1 Hz) — nie ma
  w kodzie; HR świeże co ~5 s wg bd memories.
- Wolna pamięć sterty w trakcie treningu (BLE + WiFi + HTTP) — nie mierzona.
- Rzeczywista odpowiedź HR użytkownika przy marszu (wzmocnienie, stałe
  czasowe) — brak danych poza biegiem 2026-12-16 (78-92 bpm przy 1,6-2,4 km/h).
- Partycje zmieni OTA `tl-6r7` (w toku).

## Otwarte decyzje

- Algorytm: P z prognozą (dziś) vs PI z anti-windup vs schodkowy ze strefą
  martwą — kod dopuszcza każdy za kontraktem `hr_reg_step`
  (`components/hr_regulator/include/hr_regulator.h:52-53`).
- Zapis przebiegu: bufor w RAM ESP32 + endpoint vs zbieranie w panelu
  z `/api/status` (`components/web_server/web/index.html:599`).
- Model symulatora: nieliniowość marszu i asymetria tau — rozszerzenie
  `runner_sim_params_t` (`test/support/sim/runner_sim.h:10-17`).
