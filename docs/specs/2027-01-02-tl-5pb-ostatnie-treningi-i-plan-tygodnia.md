# Ostatnie treningi i plan tygodnia na tablecie - spec (tl-5pb)

**Waga review:** solo — T1: nie (istniejące adresy usługi i urządzenia bez
zmian, zmieniane teksty i style używa tylko strona tabletu i jej testy); T1z:
nie; T2: nie (nowy plik danych, istniejących danych nic nie zmienia)

## Cel

Przed biegiem użytkownik jednym rzutem oka widzi na tablecie, co za nim i co
przed nim: 3 ostatnie treningi, dzisiejszy trening i plan na 6 kolejnych dni.

## Zakres

- Usługa `garmin-sync` raz dziennie pobiera z Garmina historię biegów i plan, i
  je zapamiętuje.
- Usługa oddaje zapamiętane dane i na żądanie pobiera je od nowa.
- Ekran `/tablet` przed pobraniem treningu ma trzy wiersze: historia, dziś,
  kolejne dni.
- Ekran ma ręczne odświeżenie i pokazuje, z kiedy są dane.
- Projekt tego ekranu w `docs/prototypes/ekran-treningu.pen`.
- README opisuje nowy ekran i codzienne pobieranie.

## Poza zakresem

- Wybór i uruchomienie biegu z kafelka — osobny ticket tl-ave.
- Zmiana ekranu z pobranym planem — nie ma na nim miejsca na kafelki.
- Stary panel pod `/` — działa bez zmian do domknięcia epiku tl-bua.
- Zmiana `GET /api/workout/today` — „Pobierz trening” nadal pyta Garmina po
  dotknięciu.
- Dane z zapisów treningów na NAS — nie mają nazw i zawierają krótkie próby.

## Global constraints

- API urządzenia TreadLink i ustawienia zapisane na urządzeniu zostają bez
  zmian.
- `GET /api/workout/today` i `GET /api/health` usługi odpowiadają tak jak dotąd.
- Token, adresy z identyfikatorami i treść odpowiedzi Garmina nie trafiają do
  dziennika usługi.
- Wygląd ekranu trzyma się zasad z `DESIGN.md`: między innymi kolory tylko z
  `theme.css` i brak zaokrągleń. Nowe rozmiary i role tekstów ekranu są dopisane
  do `DESIGN.md`.
- Teksty ekranu są po polsku; kod, komentarze i README po angielsku.

## Podejścia

**Wybrane:** usługa na NAS pobiera dane raz dziennie i je przechowuje, a tablet
czyta je z NAS — ekran ma dane od razu, a Garmin dostaje mało pytań.

**Odrzucone:**

- Historia z zapisów treningów na NAS — bez nazw, z kilkuminutowymi próbami.
- Pytanie do Garmina przy każdym otwarciu ekranu — zbędne pytania i czekanie.
- Odświeżanie razem z „Pobierz trening” — przed dotknięciem dane byłyby stare.

## Projekt

### Dane z Garmina

Dane mają dwie części, **historię** i **plan**. Każda ma własną chwilę udanego
pobrania, własny błąd i własne ponowienia. Błąd jednej nie zmienia drugiej.

**Historia:**
`GET /activitylist-service/activities/search/activities?start=0&limit=60` na tym
samym serwerze co plan. Zostają aktywności, które spełniają oba warunki:

- bieg: `activityType.typeKey` to `running` albo `activityType.parentTypeId` to
  1,
- `duration` co najmniej 1200 s.

Z nich usługa bierze 3 o najpóźniejszym `startTimeLocal`. Gdy jest ich mniej,
oddaje tyle, ile jest.

**Plan:** to samo zapytanie o plan, którego używa dzisiejszy trening, z
dzisiejszą datą w Warszawie. Garmin zwraca dni od tej daty. Dla każdej daty z
odpowiedzi powstaje jeden dzień z polem `kind`:

- `run`: jest bieg (`workoutType` równe `running`); nazwa i czas z pierwszego
  biegu,
- `rest`: jest tylko odpoczynek; nazwa i czas `null`,
- `none`: są inne sporty, bez biegu; nazwa i czas `null`.

To ta sama reguła, według której usługa wybiera dzisiejszy trening. Daty bez
wpisu w odpowiedzi nie ma.

Odrzucenie tokenu (401) usługa obsługuje ponowieniem z odnowionym tokenem.
Drugie 401 przy planie znaczy, jak dziś, że potrzebne jest logowanie. Drugie 401
przy historii to zwykły błąd Garmina i nie blokuje „Pobierz trening”.

### Codzienne pobieranie

- Część danych jest nieaktualna, gdy jej ostatnie udane pobranie jest sprzed
  ostatniej godziny 9:00 w strefie `Europe/Warsaw` albo gdy nie było żadnego.
- Usługa pobiera nieaktualną część najpóźniej minutę po tym, jak stała się
  nieaktualna, także zaraz po starcie.
- Po nieudanym pobraniu części następna samoczynna próba jest godzinę po tej
  nieudanej.
- Każda część ma w danej chwili najwyżej jedno pobieranie. Żądanie odświeżenia w
  jego trakcie czeka na jego wynik, zamiast zaczynać drugie, a drugą część
  pobiera od nowa.
- Pobieranie trwa najwyżej 60 s i nie przerywa go rozłączenie tabletu.
- Dane leżą w `/data/overview.json` i są dostępne po restarcie usługi. Brak
  pliku albo plik uszkodzony znaczy brak danych. Nieudany zapis trafia do
  dziennika, a usługa oddaje nowe dane z pamięci.

### API usługi

`GET /api/overview` nie pyta Garmina i zawsze odpowiada 200:

```json
{
  "history": {
    "fetched_at": "2027-01-02T09:00:12+01:00",
    "error": null,
    "workouts": [
      {
        "date": "2026-12-31",
        "name": "Baza",
        "duration_s": 1813,
        "distance_m": 3326,
        "hr_avg_bpm": 124
      }
    ]
  },
  "plan": {
    "fetched_at": "2027-01-02T09:00:12+01:00",
    "error": null,
    "days": [
      {
        "date": "2027-01-02",
        "kind": "run",
        "name": "Tempo",
        "duration_s": 3000
      },
      {
        "date": "2027-01-03",
        "kind": "rest",
        "name": null,
        "duration_s": null
      }
    ]
  }
}
```

- `workouts` jest od najstarszego do najnowszego, `days` rosnąco po dacie.
- `date` w historii to dzień z `startTimeLocal`. Czas, dystans i tętno są
  zaokrąglone do liczb całkowitych.
- Wartość, której Garmin nie podał, to `null`; dotyczy to `name`, `distance_m`,
  `hr_avg_bpm` i `duration_s` w planie.
- `fetched_at` to chwila ostatniego udanego pobrania części albo `null`, gdy go
  nie było; wtedy lista jest pusta.
- `error` to wynik ostatniej próby od startu usługi: `null`, `login_required`
  albo `garmin_error`. Po błędzie lista i `fetched_at` zostają z ostatniego
  udanego pobrania.

`POST /api/overview/refresh`, bez treści, pobiera obie części od nowa i
odpowiada:

- pobieranie się skończyło, także z błędem części: 200 i treść jak w
  `GET /api/overview`,
- pobieranie trwa dłużej niż 15 s: 502 `{"error":"garmin_error"}`, a pobieranie
  trwa dalej,
- nagłówek `Origin` jest spoza `PANEL_ORIGINS`: 403
  `{"error":"forbidden_origin"}`.

Odpowiedzi obu adresów czytają w przeglądarce tylko adresy z `PANEL_ORIGINS`,
jak dotąd.

### Kiedy widać kafelki

Kafelki widać w każdym stanie przed treningiem, w którym tablet nie ma planu na
dziś i urządzenie nie czeka na pas: przed pobraniem, w dniu bez treningu i po
błędzie pobrania. Po pobraniu treningu ekran pokazuje jego plan, także po biegu,
do końca dnia.

Nad kafelkami zostaje górny pasek strony. Wszystko mieści się w 1024 × 640 px
bez przewijania i bez nakładania, w jasnym i ciemnym motywie.

### Górny wiersz: historia

Trzy miejsca, od najstarszego treningu po lewej do najnowszego po prawej.
Kafelek ma:

- dzień tygodnia i datę, np. `czw. 31.12`,
- nazwę; bez nazwy z Garmina `Bieg`,
- czas w pełnych minutach, np. `30 min`,
- dystans obcięty do setnych, np. `3,32 km`,
- średnie tętno, np. `124 bpm`.

Dystansu albo tętna bez wartości kafelek nie pokazuje. Gdy treningów jest mniej
niż trzy, widać tylko istniejące kafelki. Bez żadnego wiersz ma tekst
`Brak biegów`, a gdy historii nigdy nie pobrano, `Brak danych`.

### Środkowy wiersz: dziś

Wiersz ma tytuł, opis i przycisk. Dzisiejszy dzień wybiera data na zegarze
tabletu. Treść ustala pierwszy pasujący stan:

1. Ostatnie „Pobierz trening” nie dało treningu: dzisiejsze teksty odmowy i
   przycisk, bez zmian.
2. Dziś `run`: tytuł to nazwa (bez nazwy `Trening`), opis to czas, np. `50 min`.
3. Dziś `rest`: tytuł `Dziś wolne`, opis `Plan z Garmina nie ma dziś biegu`.
4. Dziś `none`: tytuł `Dziś bez biegu`, opis `Plan z Garmina nie ma dziś biegu`.
5. Brak danych o dziś: tytuł `Gotowy do pobrania`, opis
   `Dzisiejszy trening z Garmina`.

W stanach 2-5 przycisk to `Pobierz trening`. Bez czasu z Garmina opis dnia `run`
to `Dzisiejszy trening z Garmina`. Przycisk działa tak jak dotąd i nie zależy od
odświeżania kafelków.

### Dolny wiersz: kolejne dni

Sześć kafelków, od jutra, wybranych po dacie, nie po kolejności w danych. Każdy
ma dzień tygodnia i datę, a pod nimi:

- `run`: nazwa (bez nazwy `Trening`) i czas, np. `50 min`; bez czasu z Garmina
  sama nazwa,
- `rest`: `Wolne`,
- `none`: `Bez biegu`,
- brak daty w danych: `Brak danych`.

Po północy kafelki przesuwają się o dzień bez przeładowania strony. Do pobrania
o 9:00 ostatni z nich ma wtedy `Brak danych`.

Nazwa, która nie mieści się w kafelku historii, planu albo w tytule, jest ucięta
wielokropkiem.

### Odświeżanie na tablecie

- Strona czyta `GET /api/overview` przy każdym pojawieniu się kafelków i co 15
  min, dopóki je widać. Nie blokuje to żadnego przycisku. Nieudany odczyt
  zostawia dane i nie pokazuje komunikatu.
- Ostatnią poprawną odpowiedź pamięta przeglądarka. Po przeładowaniu strony
  widać ją od razu, także gdy NAS nie odpowiada.
- Odpowiedź o nieznanym kształcie jest traktowana jak brak odpowiedzi.
- Przycisk odświeżenia ma tekst z chwilą pobrania: `Z Garmina, dziś o 9:00`,
  `Z Garmina, wczoraj o 9:00` albo `Z Garmina, 28.12 o 9:00`. Przy różnych
  chwilach obu części liczy się starsza; część nigdy niepobrana się nie liczy.
  Bez żadnej tekst to `Odśwież dane z Garmina`.
- Dotknięcie wysyła `POST /api/overview/refresh`. Do odpowiedzi, najwyżej 20 s,
  przycisk jest nieaktywny i ma tekst `Odświeżanie…`.
- Po nieudanym ręcznym odświeżeniu widać jeden komunikat, do następnego
  dotknięcia tego przycisku albo zniknięcia kafelków. Wygrywa pierwszy pasujący
  wynik:

  1. Urządzenie nie podało ustawień: `Brak połączenia z TreadLink.`
  2. Adres usługi jest pusty:
     `Wpisz adres usługi Garmin w ustawieniach starego panelu.`
  3. Brak odpowiedzi albo nieznany kształt:
     `Usługa treningów nie odpowiada. Sprawdź, czy NAS jest włączony.`
  4. Błąd `login_required` którejkolwiek części:
     `Zaloguj się ponownie do Garmina na komputerze`
  5. Błąd obu części albo odpowiedź `garmin_error`:
     `Garmin nie odpowiada, spróbuj później`
  6. Błąd samej historii: `Nie udało się odświeżyć historii`
  7. Błąd samego planu: `Nie udało się odświeżyć planu`

Nowe dane części, która się udała, widać mimo komunikatu.

### Projekt graficzny

W `docs/prototypes/ekran-treningu.pen` powstaje ekran z trzema wierszami w
jasnym i ciemnym motywie oraz stan z brakami danych. Użytkownik akceptuje go
przed kodem strony.

### Testy

Testy usługi zastępują Garmina serwerem, który odrzuca nieoczekiwane żądania, i
sterują zegarem. Testy strony działają w Chrome z podstawioną usługą, jak
dzisiejsze testy ekranu przed treningiem.

## Kryteria akceptacji

- **KA-1:** gdy lista aktywności ma jogę, spacer, biegi krótsze niż 1200 s i co
  najmniej 3 dłuższe, to `GET /api/overview` oddaje 3 najnowsze z dłuższych
  biegów, od najstarszego.
- **KA-2:** gdy plan ma dni z biegiem, z samym odpoczynkiem i z innym sportem,
  to `days` ma dla nich `run` z nazwą i czasem, `rest` i `none`.
- **KA-3:** gdy udane pobranie jest sprzed ostatniej 9:00 w Warszawie, to usługa
  pobiera dane sama w ciągu minuty, a gdy jest późniejsze, nie pyta Garmina;
  działa to także po zmianie czasu.
- **KA-4:** gdy samoczynne pobranie części się nie uda, to następna próba tej
  części jest po godzinie, a druga część nie jest pobierana ponownie.
- **KA-5:** gdy usługa startuje ponownie, to `GET /api/overview` oddaje dane
  sprzed restartu, a z uszkodzonym plikiem oddaje puste listy z `fetched_at`
  `null` i pobiera dane.
- **KA-6:** gdy Garmin dwa razy odpowie 401 na pytanie o historię, to plan się
  odświeża, `/api/health` podaje `ok`, a `GET /api/workout/today` działa.
- **KA-7:** gdy dwa żądania odświeżenia przyjdą naraz, to Garmin dostaje jedno
  pytanie o historię i jedno o plan, a oba żądania dostają ten sam wynik.
- **KA-8:** gdy klient rozłączy się w trakcie odświeżania, to
  `GET /api/overview` po jego końcu oddaje nowe dane; gdy trwa ono ponad 15 s,
  `POST` odpowiada 502.
- **KA-9:** gdy `Origin` żądania `POST` jest spoza `PANEL_ORIGINS`, to odpowiedź
  to 403, a Garmin nie dostaje pytania.
- **KA-10:** gdy tablet nie ma planu na dziś, to ekran pokazuje kafelki
  historii, dzisiejszy dzień z „Pobierz trening” i 6 kolejnych dni, z treścią
  według sekcji „Projekt”; tak samo w dniu bez treningu i po błędzie pobrania.
- **KA-11:** gdy historia ma mniej niż 3 treningi albo brakuje nazwy, dystansu,
  tętna lub dnia planu, to ekran pokazuje teksty zastępcze z sekcji „Projekt” i
  żadnego `null` ani `NaN`.
- **KA-12:** gdy zegar tabletu przejdzie przez północ, to dolny wiersz zaczyna
  się od nowego jutra, a środkowy pokazuje nowe dziś.
- **KA-13:** gdy kafelki się pojawiają albo widać je od 15 min, to strona czyta
  dane z usługi, a „Pobierz trening” da się w tym czasie dotknąć.
- **KA-14:** gdy usługa nie odpowiada po przeładowaniu strony, to kafelki
  pokazują ostatnie zapamiętane dane z chwilą ich pobrania.
- **KA-15:** gdy użytkownik dotknie przycisku odświeżenia, to jest on nieaktywny
  do odpowiedzi, a potem widać nowe dane albo komunikat z listy wyników.
- **KA-16:** gdy ekran ma najdłuższe treści (3 treningi, 6 dni, długie nazwy,
  komunikat), to w 1024 × 640 px żadne elementy się nie nakładają ani nie
  wychodzą poza ekran.
- **KA-17:** `docs/prototypes/ekran-treningu.pen` ma ekran z trzema wierszami w
  obu motywach i stan z brakami danych.
- **KA-18:** README opisuje trzy wiersze ekranu, pobieranie o 9:00, ręczne
  odświeżenie i plik danych na NAS.

## Decyzje autora

- Ponowienie co godzinę po nieudanym pobraniu — jeden błąd rano nie może zabrać
  danych na cały dzień.
- Tablet czyta dane z NAS co 15 min — ekran bywa otwarty bez przerwy, a odczyt
  nie pyta Garmina.
- Rozdzielone historia i plan — lista aktywności to nieoficjalne zapytanie,
  którego zmiana nie może zepsuć planu ani „Pobierz trening”.
- Jedno pobieranie części naraz, niezależne od żądania — zerwane Wi-Fi nie traci
  gotowego wyniku.
- 60 aktywności w zapytaniu — jogi i krótkie próby odpadają dopiero po pobraniu.
- Wpis dnia według reguły dzisiejszego treningu — kafelek nie przeczy wynikowi
  „Pobierz trening”.
- Dni wybierane po dacie, a brak danych odróżniony od dnia wolnego — dane z
  wczoraj zaczynają się od wczoraj.
- Ekran z pobranym planem bez kafelków — brak miejsca.
- Historia od najstarszego do najnowszego — czas biegnie w prawo, jak w dolnym
  wierszu.
- Nazwa i czas dzisiejszego treningu przed pobraniem — dane są już na NAS, więc
  nie wymaga to pytania do Garmina, które było powodem ich braku w tl-bua.3.
- Odmowa `POST` z obcego `Origin` — obca strona w przeglądarce nie może
  wywoływać pytań do Garmina.

## Do rozstrzygnięcia w planie

- Podział nowego kodu usługi na pakiety i wspólne użycie reguły dnia oraz
  ponowienia z tokenem.
- Wspólny trwały zapis pliku z tokenem i zapisem treningów (tl-eav) albo osobny.
- Podział skryptów i stylów nowego ekranu wobec limitu 500 linii i ticketu
  tl-2fr.
- Wymiary i rozmiary liter trzech wierszy według zaakceptowanego projektu
  graficznego.
