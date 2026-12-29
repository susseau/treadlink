# Ustalenia: tl-n6g

## Obszary

### Co robi bieżnia

- Powtórzona wartość nie wchodzi, a inna wartość i potem docelowa (przerwa ok. 2
  s) wchodzi:
  nachylenie po 1,8 s, prędkość po 2,4 s
  (`docs/discovery/plans/tl-n6g-proby/2026-12-28-powtorzony-cel.txt:1`).

- Przerwa 0,5 s wystarcza (7/7), a cel przetrwa rozłączenie
  (`docs/discovery/plans/tl-n6g-proby/2026-12-28-przerwa-i-rozlaczenie.txt:16`).

### Jak kolejka ponawia prędkość

- Cel bez potwierdzenia z telemetrii wraca po 6 s z tą samą wartością: zwykły
  raz, bezpieczeństwa
  bez końca (`components/cmd_queue/cmd_queue.c:105`).
- Nachylenie i start potwierdza samo zakończenie zapisu, bez śledzenia i
  ponowień
  (`components/cmd_queue/cmd_queue.c:133`).
- `cmdq_reset` zeruje całą strukturę poza `io`, a `cmdq_cancel_pending`
  zachowuje
  `write_in_progress` (`components/cmd_queue/cmd_queue.c:21`).

### Kto wysyła powtórzone wartości

- Ochrona prędkości maksymalnej wysyła `speed_max_kmh` przy każdym przekroczeniu
  (`components/workout/workout_console.c:35`).
- Ochrona tętna wysyła `speed_min_kmh` (`components/workout/workout.c:187`).
- Panel wysyła nachylenie i prędkość przez `/api/control`
  (`components/web_server/control_api.c:67`).

### Telemetria

- `void cmdq_on_telemetry(cmdq_t *q, float speed_kmh, bool belt_stopped)`
  (`components/cmd_queue/include/cmd_queue.h:52`); jedyny konsument to
  `ftms_cmd_on_telemetry`
  (`components/ble_ftms_client/ftms_cmd.c:211`), a jego `main/main.c:41`.
- Próbka ma `float incline_pct`
  (`components/treadmill_telemetry/include/treadmill_telemetry.h:32`).

- Pakiet mówi, czy ma nachylenie: `bool has_incline`, `int16_t incline_01pct`
  (`components/ftms_parse/include/ftms_parse.h:9`).

### Testy

- `test/test_cmd_queue/test_main.c:1`: 22 testy, `pio test -e native -f
  test_cmd_queue`.

## Zmieniane frazy

- `cmdq_on_telemetry` — `components/cmd_queue/cmd_queue.c:87`,
  `components/cmd_queue/include/cmd_queue.h:52`,
  `components/ble_ftms_client/ftms_cmd.c:214`,
  `test/test_cmd_queue/test_main.c:85`
- `ftms_cmd_on_telemetry` — `components/ble_ftms_client/ftms_cmd.c:211`,
  `components/ble_ftms_client/include/ftms_cmd.h:25`, `main/main.c:41`

## Istniejące odpowiedniki

- brak

## Reguły

- `funkcja-malo-argumentow` — telemetria dostaje czwarte pole (`main/main.c:41`)
- `komentarz-dlaczego` — obejście zachowania bieżni wymaga powodu w kodzie
- `test-straznik-obie-strony` — warunek wysłania wartości pośredniej to strażnik

## Luki

- Czy zmiana prędkości albo nachylenia o cały zakres trwa ponad 6 s: niezmierzone.

## Otwarte decyzje

- brak; rozstrzygnięcia stoją w notatkach ticketu
