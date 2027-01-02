# Ustalenia: tl-5pb

Dowody z `tmp/` leżą poza gitem, w głównym repo.

## Obszary

### Co usługa wie o planie na kolejne dni

- `Plan(ctx, accessToken, date)` zwraca wpisy ze wszystkich planów, ale z wpisu
  zostawia tylko datę, UUID, sport i dzień wolny
  (`garmin-sync/internal/garmin/client.go:42`,
  `garmin-sync/internal/garmin/client.go:71`).
- Odpowiedź na pytanie o środę 2026-12-23 ma 7 wpisów, od 23 do 29 grudnia: to
  kolejne 7 dni od podanej daty, nie tydzień od poniedziałku
  (`garmin-sync/testdata/plan.json:28`, `garmin-sync/testdata/plan.json:196`).
- Wpis ma `workoutName` i `estimatedDurationInSecs`, więc nazwa i czas nie
  wymagają pytania o kroki (`garmin-sync/testdata/plan.json:26`,
  `garmin-sync/testdata/plan.json:39`).
- Dzień wolny ma `isRestDay` i puste pozostałe pola
  (`garmin-sync/testdata/plan.json:102`).
- `Today` wybiera z wpisów tylko dzisiejszy bieg
  (`garmin-sync/internal/today/today.go:57`,
  `garmin-sync/internal/today/today.go:115`), a ponowienie z nowym tokenem jest
  w niej związane z tym jednym odczytem
  (`garmin-sync/internal/today/today.go:76`).

### Skąd ostatnie treningi

- NAS: katalog na trening, nazwa z datą zapisu i numerem, nie z datą startu
  (`garmin-sync/internal/recording/store.go:53`); zapis tylko przy ustawionym
  `TREADLINK_URL` (`garmin-sync/cmd/server/main.go:133`).
- Zapisany `status.json` pochodzi ze stanu po treningu: nazwa, czas i dystans są
  puste (`tmp/bieg-2027-01-01/status.json:1`). Czas, prędkość i tętno są
  w przebiegu (`components/workout_trace/workout_trace.c:13`); nazwy nie ma
  nigdzie.
- NAS zapisuje też próby przerwane po kilku minutach: warunkiem jest niepusty
  przebieg (`garmin-sync/internal/recording/recorder.go:92`).
- Garmin: lista aktywności zapisana przez użytkownika ma `activityName`,
  `startTimeLocal`, `duration`, `distance`, `averageHR` i `activityType.typeKey`;
  są na niej też jogi (`tmp/bieg-2026-12-29/list.json:1`).
- Próba 2027-01-01 z tokenem usługi: `GET
  /activitylist-service/activities/search/activities?start=0&limit=10` na
  `connectapi.garmin.com` dało 200 i ok. 5 KB na aktywność; limit odpowiedzi
  klienta to 1 MB (`garmin-sync/internal/garmin/client.go:22`).
- Bieg na bieżni ma `activityType.parentTypeId` równe 1. Oznaczenia treningu
  z planu nie ma: `workoutId` miał jeden bieg z siedmiu
  (`tmp/bieg-2026-12-29/list.json:1`).

### Ekran przed treningiem

- Przed pobraniem `BeforeWorkout` pokazuje `MessageScreen`: tytuł, opis
  i przycisk (`components/web_server/web/tablet/js/before-workout.js:128`,
  `components/web_server/web/tablet/js/message-screen.js:1`).
- Ten sam `MessageScreen` służy dniowi bez treningu i błędom pobrania
  (`components/web_server/web/tablet/js/before-workout.js:272`).
- Tytuł stoi na 164 px, opis na 252 px, przycisk na 472 px w obszarze
  1024 × 584 px (`components/web_server/web/tablet/before-workout.css:18`).
- Ekran z pobranym planem jest zapełniony fazami, limitami i przyciskami
  (`components/web_server/web/tablet/js/plan-screen.js:11`).
- Adres usługi strona czyta z `/api/config` urządzenia przy każdym pobraniu
  (`components/web_server/web/tablet/js/before-workout.js:263`).

### Kontrakty publiczne, których zmiana dotknie

- HTTP usługi: dziś `GET /api/workout/today` i `GET /api/health`, odmowy jako
  `{error, reason}`, limit 15 s, odczyt tylko dla `PANEL_ORIGINS`
  (`garmin-sync/internal/api/handler.go:35`,
  `garmin-sync/internal/api/handler.go:71`,
  `garmin-sync/internal/api/handler.go:89`).
- Firmware podaje tylko pliki strony, więc samo API urządzenia nie musi się
  zmienić (`components/web_server/pwa_assets.c:188`).

## Istniejące odpowiedniki

- `components/web_server/web/tablet/js/today-workout.js:31` — pobranie z usługi
  z limitem czasu i tekstami odmów, dla jednego treningu.
- `components/web_server/web/tablet/js/saved-plan.js:5` — zapis w przeglądarce
  ważny do końca dnia, dla jednego planu.
- `garmin-sync/internal/today/today.go:76` — ponowienie z nowym tokenem, dla
  jednego odczytu.

## Reguły

- `clean-code` — nowy kod Go i JS
- `tdd`, `tests` — testy usługi i strony
- `documentation` — README opisuje usługę i stronę tabletu
- `languages` — teksty ekranu po polsku, kod po angielsku
- `kaizen` — najmniejszy zakres, który daje oba wykazy

## Luki

- Czy Garmin zawsze podaje pełne 7 dni: znana jest jedna odpowiedź
  (`garmin-sync/testdata/plan.json:28`).

## Rozstrzygnięte decyzje

Decyzje użytkownika są w notatkach ticketu: źródło, odświeżanie, dni planu,
układ i próg czasu biegu.
