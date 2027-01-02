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
- README opisuje nowy ekran i codzienne pobieranie, a `DESIGN.md` rozmiary i
  role jego tekstów.

## Poza zakresem

- Wybór i uruchomienie biegu z kafelka — osobny ticket tl-ave.
- Zmiana ekranu z pobranym planem — nie ma na nim miejsca na kafelki.
- Stary panel pod `/` — działa bez zmian do domknięcia epiku tl-bua.
- Zmiana `GET /api/workout/today` — „Pobierz trening” nadal pyta Garmina po
  dotknięciu.
- Dodatkowe pobranie planu po północy — decyzja użytkownika: do 9:00 ostatni
  kafelek bez wpisu dla swojej daty ma `Brak danych`.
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
oddaje tyle, ile jest. Starszych aktywności niż te 60 nie szuka.

**Plan:** to samo zapytanie o plan, którego używa dzisiejszy trening, z
dzisiejszą datą w Warszawie. Garmin zwraca dni od tej daty. Dla każdej daty z
odpowiedzi powstaje jeden dzień z polem `kind`:

- `run`: jest bieg, czyli wpis z `workoutType` równym `running` i bez flagi
  `isRestDay`; nazwa i czas z pierwszego takiego wpisu,
- `rest`: wszystkie wpisy mają flagę `isRestDay`; nazwa i czas `null`,
- `none`: biegu nie ma, a choć jeden wpis nie ma flagi `isRestDay`, także z
  pustym albo nieznanym sportem; nazwa i czas `null`.

To ta sama reguła, według której usługa wybiera dzisiejszy trening. Daty bez
wpisu w odpowiedzi nie ma.

Odrzucenie tokenu (401) usługa obsługuje ponowieniem z odnowionym tokenem.
Drugie 401 przy planie znaczy, jak dziś, że potrzebne jest logowanie. Drugie 401
przy historii to zwykły błąd Garmina i nie blokuje „Pobierz trening”. Gdy już
samo uzyskanie albo odnowienie tokenu kończy się potrzebą logowania, pobierana
część ma błąd `login_required`, a przy innym błędzie tokenu `garmin_error`.

### Codzienne pobieranie

- Część danych jest nieaktualna, gdy jej ostatnie udane pobranie jest sprzed
  ostatniej godziny 9:00 w strefie `Europe/Warsaw` albo gdy nie było żadnego.
  Liczy się chwila rozpoczęcia pobrania, a pobranie zaczęte dokładnie o 9:00
  jest już aktualne.
- Usługa pobiera nieaktualną część najpóźniej minutę po tym, jak stała się
  nieaktualna, a po starcie najpóźniej w minutę.
- Wyjątek: po nieudanym pobraniu części, samoczynnym albo ręcznym, następna
  samoczynna próba jest godzinę po końcu tej nieudanej, także gdy w tym czasie
  minie 9:00. Po przerwie usługa pobiera tylko część, która jest nieaktualna.
  Przerwę kończy wcześniej udane ręczne odświeżenie albo restart usługi.
  Pobieranie zaczęte przed 9:00, które o 9:00 jeszcze trwa, dobiega końca; po
  sukcesie usługa pobiera tę część ponownie najpóźniej minutę po jego końcu, a
  po błędzie obowiązuje godzina przerwy.
- Każda część ma w danej chwili najwyżej jedno pobieranie. Żądanie odświeżenia w
  jego trakcie czeka na jego wynik, zamiast zaczynać drugie, a drugą część
  pobiera od nowa. Historia i plan mogą się pobierać równocześnie.
- Pobieranie trwa najwyżej 60 s i nie przerywa go rozłączenie tabletu.
- Dane leżą w `/data/overview.json` i są dostępne po restarcie usługi. Brak
  pliku albo plik uszkodzony znaczy brak danych. Każdy zapis obejmuje obie
  części w najnowszym stanie z pamięci. Nieudany zapis trafia do dziennika i
  zostawia poprzedni plik, a usługa oddaje nowe dane z pamięci; utrwala je
  następny udany zapis, także drugiej części.

### API usługi

`GET /api/overview` nie pyta Garmina i zawsze odpowiada 200:

```json
{
  "history": {
    "fetched_at": "2027-01-02T09:00:12+01:00",
    "error": null,
    "workouts": [
      {"date": "2026-12-31", "name": "Baza", "duration_s": 1813,
       "distance_m": 3326, "hr_avg_bpm": 124}
    ]
  },
  "plan": {
    "fetched_at": "2027-01-02T09:00:12+01:00",
    "error": null,
    "days": [
      {"date": "2027-01-02", "kind": "run", "name": "Baza", "duration_s": 3000},
      {"date": "2027-01-03", "kind": "rest", "name": null, "duration_s": null}
    ]
  }
}
```

- `workouts` jest od najstarszego do najnowszego, `days` rosnąco po dacie.
- `date` w historii to dzień z `startTimeLocal`. Czas i dystans są obcięte do
  liczb całkowitych, a tętno zaokrąglone.
- Wartość, której Garmin nie podał, to `null`; dotyczy to `name`, `distance_m`,
  `hr_avg_bpm` i `duration_s` w planie.
- `fetched_at` to chwila rozpoczęcia ostatniego udanego pobrania części albo
  `null`, gdy go nie było; wtedy lista jest pusta.
- `error` to wynik ostatniej próby od startu usługi: `null`, `login_required`
  albo `garmin_error`. Po błędzie lista i `fetched_at` zostają z ostatniego
  udanego pobrania.

`POST /api/overview/refresh`, bez treści, pobiera obie części od nowa i
odpowiada:

- pobieranie się skończyło, także z błędem części: 200 i treść jak w
  `GET /api/overview`,
- od przyjścia tego żądania minęło 15 s, a choć jedna część jeszcze się pobiera:
  502 `{"error":"garmin_error"}`, a pobieranie trwa dalej,
- nagłówek `Origin` jest spoza `PANEL_ORIGINS`: 403
  `{"error":"forbidden_origin"}`. Żądanie bez `Origin` jest przyjmowane.

Wynik każdej części widać w `GET /api/overview` od razu po jej pobraniu, także
gdy druga część jeszcze trwa.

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

1. Ostatnie „Pobierz trening” nie dało treningu. Teksty są takie jak dziś:
   - w planie nie ma biegu: tytuł `Dziś bez treningu`, opis
     `W Garminie nie ma planu na dziś. Sprawdzono o 8:55.` z godziną odpowiedzi,
     przycisk `Sprawdź ponownie`,
   - inny błąd: tytuł `Nie udało się pobrać`, opis to przyczyna, przycisk
     `Spróbuj ponownie`.

   Ten stan kończy się o północy, przy następnym „Pobierz trening” albo gdy
   ręczne odświeżenie, dotknięte po tej odmowie, dostanie odpowiedź 200 z planem
   bez błędu. Sam odczyt `GET /api/overview` go nie kończy.
2. Dziś `run`: tytuł to nazwa (bez nazwy `Trening`), opis to czas, np. `50 min`.
3. Dziś `rest`: tytuł `Dziś wolne`, opis `Plan z Garmina nie ma dziś biegu`.
4. Dziś `none`: tytuł `Dziś bez biegu`, opis `Plan z Garmina nie ma dziś biegu`.
5. Brak danych o dziś: tytuł `Gotowy do pobrania`, opis
   `Dzisiejszy trening z Garmina`.

W stanach 2-5 przycisk to `Pobierz trening`. W każdym stanie w trakcie
pobierania treningu ma tekst `Pobieranie…` i jest nieaktywny, jak dziś. Bez
czasu z Garmina opis dnia `run` to `Dzisiejszy trening z Garmina`. Przycisk
działa tak jak dotąd i nie zależy od odświeżania kafelków.

### Dolny wiersz: kolejne dni

Sześć kafelków, od jutra, wybranych po dacie, nie po kolejności w danych. Każdy
ma dzień tygodnia i datę, a pod nimi:

- `run`: nazwa (bez nazwy `Trening`) i czas, np. `50 min`; bez czasu z Garmina
  sama nazwa,
- `rest`: `Wolne`,
- `none`: `Bez biegu`,
- brak daty w danych: `Brak danych`.

Po północy kafelki przesuwają się o dzień bez przeładowania strony. Ostatni z
nich ma `Brak danych` tylko wtedy, gdy danych nie ma dla jego daty.

Nazwa, która nie mieści się w kafelku historii, planu albo w tytule, jest ucięta
wielokropkiem.

### Odświeżanie na tablecie

- Strona czyta `GET /api/overview` przy każdym pojawieniu się kafelków i co 15
  min, dopóki je widać. Przed każdym odczytem i odświeżeniem bierze adres usługi
  na nowo z ustawień urządzenia. Nie blokuje to żadnego przycisku. Nieudany
  odczyt zostawia dane i nie pokazuje komunikatu.
- Ostatnią poprawną odpowiedź pamięta przeglądarka. Po przeładowaniu strony
  widać ją od razu, przed odczytem ustawień i także gdy NAS nie odpowiada.
  Zastępuje ją tylko następna poprawna odpowiedź, również po zmianie adresu
  usługi. Odpowiedź spod adresu innego niż w ostatnio odczytanych ustawieniach
  jest pomijana.
- Z odpowiedzi spod tego samego adresu, na odczyt i na odświeżenie, dla każdej
  części zostaje w całości stan z późniejszym `fetched_at`, niezależnie od
  kolejności odpowiedzi. `null` jest najwcześniejszy, a przy równych zostaje
  odpowiedź na później wysłane żądanie. Ta sama reguła dotyczy pamięci
  przeglądarki. Komunikat wynika tylko z odpowiedzi na odświeżenie i nie
  zasłania nowych danych.
- Odpowiedź o nieznanym kształcie jest traktowana jak brak odpowiedzi.
- Przycisk odświeżenia ma tekst z chwilą pobrania: `Z Garmina, dziś o 9:00`,
  `Z Garmina, wczoraj o 9:00` albo `Z Garmina, 28.12 o 9:00`. Przy różnych
  chwilach obu części liczy się starsza; część nigdy niepobrana się nie liczy.
  Bez żadnej tekst to `Odśwież dane z Garmina`.
- Dotknięcie wysyła `POST /api/overview/refresh`. Do odpowiedzi, najwyżej 20 s,
  przycisk jest nieaktywny i ma tekst `Odświeżanie…`.
- Po odpowiedzi 502 albo braku odpowiedzi przez 20 s strona od razu czyta
  `GET /api/overview`, więc widać część już pobraną. Część pobraną później widać
  po następnym odczycie. Ten odczyt nie zmienia komunikatu.
- Po nieudanym ręcznym odświeżeniu widać jeden komunikat, do następnego
  dotknięcia tego przycisku albo zniknięcia kafelków. Wygrywa pierwszy pasujący
  wynik:

  1. Urządzenie nie podało ustawień: `Brak połączenia z TreadLink.`
  2. Adres usługi jest pusty:
     `Wpisz adres usługi Garmin w ustawieniach starego panelu.`
  3. Brak odpowiedzi albo odpowiedź inna niż dane i `garmin_error`, także
     `forbidden_origin`:
     `Usługa treningów nie odpowiada. Sprawdź, czy NAS jest włączony.`
  4. Błąd `login_required` którejkolwiek części:
     `Zaloguj się ponownie do Garmina na komputerze`
  5. Błąd obu części albo odpowiedź `garmin_error`:
     `Garmin nie odpowiada, spróbuj później`
  6. Błąd samej historii: `Nie udało się odświeżyć historii`
  7. Błąd samego planu: `Nie udało się odświeżyć planu`

### Projekt graficzny

W `docs/prototypes/ekran-treningu.pen` powstaje ekran z trzema wierszami w
jasnym i ciemnym motywie oraz stan z brakami danych. Użytkownik akceptuje go
przed kodem strony.

### Testy

Testy usługi zastępują Garmina serwerem, który odrzuca nieoczekiwane żądania, i
sterują zegarem. Testy strony działają w Chrome z podstawioną usługą, jak
dzisiejsze testy ekranu przed treningiem. Podstawiona usługa obsługuje też oba
nowe adresy, w tym 502 i późniejszy częściowy wynik `GET`.

## Kryteria akceptacji

- **KA-1:** gdy lista aktywności ma jogę, spacer, biegi krótsze niż 1200 s i co
  najmniej 3 dłuższe, to `GET /api/overview` oddaje 3 najnowsze z dłuższych
  biegów, od najstarszego; bieg 1859,8 s i 3329,8 m ma na kafelku `30 min` i
  `3,32 km`.
- **KA-2:** gdy plan ma dni z biegiem, z samym odpoczynkiem, z innym sportem i z
  odpoczynkiem obok innego sportu, to `days` ma dla nich `run` z nazwą i czasem,
  `rest`, `none` i `none`; wpis `running` z flagą odpoczynku nie jest biegiem, a
  dzień z wpisem bez sportu i bez tej flagi to `none`.
- **KA-3:** ocena jest osobna dla historii i planu: gdy udane pobranie części
  zaczęło się przed ostatnią 9:00 w Warszawie i nie trwa jej przerwa po błędzie,
  to usługa pobiera tę część sama w ciągu minuty, a gdy zaczęło się o 9:00 lub
  później, nie pyta o nią Garmina, także gdy druga część jest nieaktualna; po
  pobraniu zaczętym przed 9:00 i skończonym po niej minuta liczy się od jego
  końca; działa to także po zmianie czasu.
- **KA-4:** gdy pobranie nieaktualnej części się nie uda, a nie ma restartu ani
  udanego ręcznego odświeżenia, to następna samoczynna próba tej części jest
  godzinę po końcu nieudanej, także gdy w tym czasie minie 9:00; aktualna druga
  część nie jest z tego powodu pobierana ponownie.
- **KA-5:** gdy usługa startuje ponownie, to `GET /api/overview` oddaje dane z
  ostatniego udanego zapisu, a bez pliku albo z uszkodzonym plikiem puste listy
  z `fetched_at` `null`, i pobiera dane; restart zachowuje obie części po ich
  równoczesnym pobraniu oraz gdy zapis jednej się nie udał, a późniejszy zapis
  drugiej tak.
- **KA-6:** gdy odnowienie tokenu działa, a Garmin dwa razy odpowie 401 na
  pytanie o historię, to plan się odświeża, `/api/health` podaje `ok`, a
  `GET /api/workout/today` działa.
- **KA-7:** gdy drugie żądanie odświeżenia przyjdzie w trakcie obu pobierań
  pierwszego, to Garmin dostaje jedno pytanie o historię i jedno o plan, a po
  401 najwyżej jedno ponowienie każdej odrzuconej części, także gdy odrzucił
  obie; oba żądania dostają ten sam wynik, jeśli pobierania skończą się przed
  wcześniejszym z ich limitów, a w przeciwnym razie każde według swojego.
- **KA-8:** gdy klient rozłączy się w trakcie odświeżania, które się uda, to
  `GET /api/overview` po jego końcu oddaje nowe dane. Gdy klient czeka, jedna
  część uda się przed upływem 15 s, a druga po nim, to dostaje 502, a
  `GET /api/overview` oddaje nowe dane pierwszej, a po końcu drugiej obu.
- **KA-9:** gdy `Origin` żądania `POST` jest spoza `PANEL_ORIGINS`, to odpowiedź
  to 403, a Garmin nie dostaje pytania; z adresem z `PANEL_ORIGINS` i bez
  `Origin` żądanie działa.
- **KA-10:** gdy tablet nie ma planu na dziś, a urządzenie nie czeka na pas, to
  ekran pokazuje kafelki historii, dzisiejszy dzień z przyciskiem i 6 kolejnych
  dni, z treścią i przyciskiem według stanu z sekcji „Projekt”, także w dniu bez
  treningu i po błędzie pobrania; po pobraniu planu i w czasie czekania na pas
  kafelków nie ma.
- **KA-11:** gdy historia ma mniej niż 3 treningi albo brakuje nazwy, dystansu,
  tętna lub dnia planu, to ekran pokazuje teksty zastępcze z sekcji „Projekt” i
  żadnego `null` ani `NaN`.
- **KA-12:** gdy zegar tabletu przejdzie przez północ, to dolny wiersz zaczyna
  się od nowego jutra, a środkowy pokazuje nowe dziś, także po wczorajszej
  odmowie; ostatni dzień ma swoją treść, gdy dane mają jego datę, a bez niej
  `Brak danych` do odświeżenia, które ją przyniesie, także przed 9:00.
- **KA-13:** gdy kafelki się pojawiają albo widać je od 15 min, to strona czyta
  dane z usługi, a „Pobierz trening” da się w tym czasie dotknąć.
- **KA-14:** gdy usługa nie odpowiada po przeładowaniu strony, to kafelki
  pokazują ostatnie zapamiętane dane z chwilą ich pobrania; tak samo po zmianie
  adresu usługi, do pierwszej poprawnej odpowiedzi spod nowego adresu, o którą
  otwarta strona pyta przy następnym odczycie albo odświeżeniu.
- **KA-15:** gdy użytkownik dotknie przycisku odświeżenia, to jest on nieaktywny
  do odpowiedzi, a bez niej przez 20 s; potem widać nowe dane albo pierwszy
  pasujący komunikat z listy wyników. Gdy udała się jedna część, widać jej nowe
  dane i komunikat, a po 502 także drugą, jeśli zdążyła przed odczytem.
  Komunikat znika po następnym dotknięciu. Odświeżenie usuwa odmowę „Pobierz
  trening” tylko wtedy, gdy dotknięto go po niej, a odpowiedź to 200 z planem
  bez błędu. Ze spóźnionej odpowiedzi ekran i pamięć przeglądarki biorą tylko
  części wygrywające według reguły `fetched_at`, także przy remisie i `null`.
- **KA-16:** gdy ekran ma najdłuższe treści (3 treningi, 6 dni, długie nazwy,
  komunikat), to w 1024 × 640 px żadne elementy się nie nakładają ani nie
  wychodzą poza ekran.
- **KA-17:** `docs/prototypes/ekran-treningu.pen` ma ekran z trzema wierszami w
  obu motywach i stan z brakami danych.
- **KA-18:** README opisuje trzy wiersze ekranu, pobieranie o 9:00, ręczne
  odświeżenie i plik danych na NAS, a `DESIGN.md` ma rozmiary i role tekstów
  zgodne ze stylami nowego ekranu.

## Decyzje autora

- Ponowienie co godzinę — jeden błąd rano nie zabiera danych na cały dzień.
- Odczyt z NAS co 15 min — ekran bywa otwarty bez przerwy.
- Rozdzielone historia i plan — lista aktywności to nieoficjalne zapytanie,
  którego zmiana nie może zepsuć planu ani „Pobierz trening”.
- Jedno pobieranie części naraz — mniej pytań do Garmina. Trwa po rozłączeniu
  tabletu, by zerwane Wi-Fi nie traciło wyniku.
- 60 aktywności — jogi i krótkie próby odpadają, a zapas wystarcza na 3 biegi.
- Wpis dnia według dzisiejszej reguły — zgadza się z „Pobierz trening”.
- Historia od najstarszego do najnowszego — czas biegnie w prawo, jak w planie.
- Plik na NAS i pamięć przeglądarki — kafelki są od razu po restarcie.
- Dane zostają po zmianie adresu usługi — to zwykle ten sam NAS i konto.
- Starsza z dwóch chwil na przycisku — dane nie wyglądają na świeższe, niż są.
  Część nigdy niepobrana się nie liczy, bo jej wiersz sam ma `Brak danych`.
- Limity 15 i 20 s — jak „Pobierz trening”; 60 s mieści odnowienie tokenu.
- Cichy błąd samoczynnego odczytu — wiek danych i tak widać na przycisku.
- Odmowa „Pobierz trening” przed planem z NAS — jest od niego świeższa.
- Akceptacja projektu graficznego przed kodem — poprawka rysunku jest tańsza.
- Odmowa `POST` z obcego `Origin` — obca strona nie wywoła pytań do Garmina.

## Do rozstrzygnięcia w planie

- Podział nowego kodu usługi na pakiety i wspólne użycie reguły dnia oraz
  ponowienia z tokenem.
- Wspólny trwały zapis pliku z tokenem i zapisem treningów (tl-eav) albo osobny.
- Podział skryptów i stylów nowego ekranu wobec limitu 500 linii i ticketu
  tl-2fr.
- Wymiary i rozmiary liter według zaakceptowanego projektu graficznego.
