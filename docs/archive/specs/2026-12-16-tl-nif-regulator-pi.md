# Regulator tętna PI i zapis przebiegu - spec (tl-nif)

**Waga review:** solo — T1: nie (`git grep hr_reg_` i `HR_REG_`: tylko
`components/hr_regulator`, `components/workout`, `components/workout_service`
i testy, wszystkie zmieniane tutaj; `/api/status` tylko rozszerzane); T1z: nie;
T2: nie (zapis przebiegu to nowy bufor w RAM, bez istniejących danych)

## Cel

TreadLink ma prowadzić treningi Garmin Coach z celem tętna (Baza 36 min
115–138 bpm, bieg 20 min 138–148 bpm w Tempie) spokojnie: drobne, rzadkie
korekty prędkości dociągające tętno do środka zakresu, bez oscylacji z testu
tl-z8m.1 i bez skoków marsz ↔ trucht jak w aplikacji Centr. Przebieg treningu
do pobrania z panelu ma pozwolić sprawdzić wynik i dostroić regulator.

## Zakres

- Nowy algorytm regulatora: PI w postaci przyrostowej do środka zakresu,
  ze strefą ±2 bpm i ograniczeniem częstości i wielkości zmian.
- Start regulacji od prędkości z konsoli, bez komendy minimum po ruszeniu pasa.
- Zapis przebiegu treningu w RAM i pobranie go z panelu jako CSV.
- Pomiar wolnej pamięci w logu na starcie i końcu treningu.
- Symulator biegacza bliższy rzeczywistości i testy odporności regulatora.
- Limit endpointów serwera WWW z zapasem na nowy endpoint i OTA.
- README: opis regulatora i pobierania przebiegu.

## Poza zakresem

- Trening wielokrokowy i skok prędkości na zmianie kroku — tl-z8m.2.
- Nachylenie, marsz jako cel regulacji — poza epikiem tl-z8m.
- Zmiany reakcji bezpieczeństwa (`hr_lost`, `hr_high`, Stop, koniec czasu)
  poza startem — działają jak w tl-z8m.1.
- Zapis przebiegu w pamięci flash albo przetrwanie restartu ESP — RAM wystarcza
  do strojenia; partycje zmienia OTA tl-6r7.
- Parametry regulatora w ustawieniach użytkownika — strojone w kodzie.
- Kolejność komendy regulatora i komendy bezpieczeństwa w kolejce — tl-aqt.
- Ponowny bieg na bieżni po wdrożeniu — krok weryfikacji, nie kod; KA-16
  sprawdza go ręcznie po wydaniu, plan go nie spełnia.

## Global constraints

- Prędkości i obliczenia regulatora w km/h; przeliczenie na mph tylko tuż przed
  zapisem do Control Point (jak w tl-z8m.1).
- Żadna komenda TreadLink nie ustawia prędkości ponad `speed_max_kmh` ani
  poniżej dolnej granicy (poza Stop), jak w tl-z8m.1.
- Regulator, trening i symulator nie zależą od ESP-IDF ani FreeRTOS; czas
  dostają jako parametr; testy na PC przez `pio test -e native`.
- Pobieranie przebiegu nie wstrzymuje regulacji ani obsługi telemetrii dłużej
  niż na skopiowanie porcji danych.
- Kod i komentarze po angielsku, teksty panelu i logu po polsku.

## Podejścia

**Wybrane:** regulator PI w postaci przyrostowej — co cykl do bieżącej
prędkości z telemetrii dochodzi zmiana z członu proporcjonalnego (zmiana
uchybu) i całkującego (uchyb × czas); tak sterują bieżnią prace Hunta i Wanga
(`docs/archive/discovery/specs/2026-12-16-tl-nif-research.md`), a postać przyrostowa
sama przejmuje ręczną zmianę prędkości i powrót po trybach bezpieczeństwa i nie
nabija całki przy obciętym kroku.

**Odrzucone:**

- obecny krok proporcjonalny z prognozą z trendu tętna — żadne źródło go nie
  stosuje; prognoza z tętna odświeżanego co ~5 s z szumem 1–2 bpm dawała
  oscylacje na bieżni;
- schodki ±0,1 km/h do środka (jak qdomyos, ESPHome) — wolne dojście po zmianie
  warunków, piłowanie, nie znosi dryfu tętna;
- strefa martwa na cały zakres — użytkownik wybrał dociąganie do środka;
- PI w postaci pozycyjnej (prędkość = baza + P + I) — nadpisuje ręczną zmianę
  albo daje skok po trybach bezpieczeństwa;
- zapis przebiegu w przeglądarce panelu — ginie przy przeładowaniu albo
  uśpieniu karty Chrome na tablecie konsoli;
- komenda prędkości co 30 s albo 60 s — użytkownik wybrał 15 s.

## Projekt

### Regulator

Cel tętna to środek zakresu: `(hr_low + hr_high) / 2`. Uchyb = cel − średnie
tętno ze świeżych odczytów z ostatnich kilku sekund; uchyb w strefie ±2 bpm
wokół celu liczy się jako 0.

Co cykl obliczeń (5 s) regulator dolicza do prędkości zadanej przyrost
`Kp · Δuchyb + Ki · uchyb · Δt`. Prędkość zadana startuje od prędkości
z telemetrii i wraca do niej, gdy trening przyjmuje ręczną zmianę z konsoli
(reguła 0,3 km/h z tl-z8m.1) albo wraca z `hr_lost`/`hr_high` do `running`.

Komenda do bieżni idzie, gdy:

- od poprzedniej komendy regulatora minęło co najmniej 15 s;
- prędkość zadana zaokrąglona do 0,1 km/h różni się od prędkości z telemetrii
  o co najmniej 0,1 km/h.

Wielkość jednej komendy: najwyżej 0,1 km/h, gdy średnie tętno jest
w `[hr_low, hr_high]`, najwyżej 0,5 km/h poza zakresem. Wynik zawsze
w `[dolna granica, speed_max_kmh]`.

Prędkość zadana między komendami:

- cykle bez komendy (bramka 15 s albo różnica < 0,1 km/h) dokładają swoje
  przyrosty do prędkości zadanej;
- prędkość zadana po każdym cyklu mieści się w
  `[dolna granica, speed_max_kmh]`;
- po wysłaniu komendy prędkość zadana równa się wartości komendy po obcięciu
  limitem wielkości; nadmiar przepada, więc obcięty krok nie nabija całki.

Wartości `Kp`, `Ki`, okna średniej i strefy ±2 bpm są stałymi w kodzie,
strojonymi na symulatorze; nie ma ich w ustawieniach.

Kontrakt `hr_reg_init`, `hr_reg_set_range`, `hr_reg_add_sample`, `hr_reg_step`
zostaje; zmienia się zawartość `hr_reg_params_t` i `HR_REG_DEFAULT_PARAMS`.
Regulator udostępnia składowe ostatniego cyklu (średnie tętno, przyrost P,
przyrost I) do zapisu przebiegu.

### Start treningu

`armed` → `running`, gdy czas biegu zaczyna rosnąć: odliczanie `duration_s`
od tej chwili, bez komendy `speed_min_kmh`. Regulator zaczyna od prędkości
ustawionej na konsoli. Prędkość z konsoli ponad `speed_max_kmh` dalej daje
komendę bezpieczeństwa `speed_max_kmh`, a poniżej `speed_min_kmh` staje się
dolną granicą, jak w tl-z8m.1. Pozostałe przejścia stanów bez zmian.

### Zapis przebiegu

Bufor w RAM na jeden trening, poza strukturą treningu, na co najmniej 1440
wierszy (2 h co 5 s). `POST /api/workout/start` zakończony sukcesem czyści
bufor. Wiersz co 5 s w stanach `running`, `hr_lost`, `hr_high`, `finished`;
po zapełnieniu bufora zapis staje, a trening trwa dalej. Bufor zostaje po
końcu treningu (także w `idle`) do następnego startu albo restartu ESP.

`GET /api/workout/trace` zwraca `200`, `Content-Type: text/csv`,
`Content-Disposition: attachment; filename="przebieg-treningu.csv"`, CSV
z kropką dziesiętną i nagłówkiem:

```text
t_s,state,hr_bpm,hr_avg_bpm,speed_kmh,target_kmh,hr_low,hr_high,dv_p_kmh,dv_i_kmh
```

- `t_s` — sekundy od wejścia w `running`;
- `state` — nazwa stanu jak w `/api/status`;
- `hr_bpm` — ostatnie tętno z telemetrii (0 = brak);
- `hr_avg_bpm` — średnie tętno regulatora, puste bez świeżych odczytów;
- `speed_kmh` — prędkość z telemetrii;
- `target_kmh` — ostatnio zadana prędkość, puste bez komendy;
- `dv_p_kmh`, `dv_i_kmh` — przyrosty P i I ostatniego cyklu, puste poza
  `running`.

Pusty bufor: sam nagłówek.

`/api/status` → `workout` dostaje pole `trace_rows` (liczba wierszy, także
w `idle`). Panel pokazuje przycisk „Pobierz przebieg” w karcie „Trening”, gdy
`trace_rows` > 0; kliknięcie pobiera plik z `GET /api/workout/trace`.

Na starcie (`armed` → `running`) i raz na końcu treningu (pierwsze wyjście
z `running`, `hr_lost` albo `hr_high` do `finished`, `stopped` albo `idle`)
log `I` „Wolna pamięć: X KB (min Y KB)”.

### Serwer WWW

Limit endpointów serwera podniesiony tak, by po dodaniu
`GET /api/workout/trace` zostały co najmniej 4 wolne miejsca; nieudana
rejestracja endpointu jest logowana błędem.

### Symulator biegacza

Model domyślny: tętno spoczynkowe i wzmocnienie dobrane tak, by ~127 bpm
wypadało przy ~7 km/h (~7 bpm na km/h), pierwszy rząd ze stałą czasową
wzrostu ~60 s i wolniejszym spadkiem, szum ±2 bpm, tętno z bieżni
odświeżane co 5 s (między odświeżeniami ta sama wartość), opóźnienie bieżni
do 5 s. Testy odporności biegną na siatce: wzmocnienie 5–10 bpm na km/h,
stała czasowa 40–90 s, kilka ziaren szumu.

Miary testu: czas wejścia w zakres, najdłuższy ciągły pobyt poza zakresem po
wejściu, średnie tętno względem środka, liczba komend i zmian kierunku
prędkości. Regulator schodkowy jak qdomyos zostaje jako punkt odniesienia.

### README

Opis regulatora (dociąganie do środka, korekty co najmniej co 15 s, 0,1 km/h
w zakresie, do 0,5 km/h poza), start od prędkości z konsoli, limit min.
prędkości jako dolna granica truchtu, pobieranie przebiegu.

## Kryteria akceptacji

- **KA-1:** gdy na symulatorze z modelem domyślnym trening 36 min z celem
  115–138 bpm startuje od 6,0 km/h, to tętno wchodzi w zakres w ciągu 4 min,
  potem nie wychodzi z niego na dłużej niż 30 s naraz, a średnie tętno
  w ostatnich 20 min różni się od 126,5 bpm o najwyżej 4 bpm.
- **KA-2:** gdy w scenariuszu KA-1 tętno jest już w zakresie, to prędkość
  zmienia kierunek najwyżej 8 razy w 36 min, a każda komenda w zakresie zmienia
  prędkość o 0,1 km/h i od poprzedniej minęło co najmniej 15 s.
- **KA-3:** gdy scenariusz KA-1 biegnie na każdej kombinacji siatki odporności
  (wzmocnienie 5 i 10 bpm na km/h, stała czasowa 40 i 90 s, 3 ziarna), to
  tętno wchodzi w zakres w ciągu 6 min i potem nie wychodzi z niego na dłużej
  niż 60 s naraz, a prędkość nigdy nie przekracza `speed_max_kmh`.
- **KA-4:** gdy na symulatorze cel zmienia się z 115–138 na 138–148, to tętno
  wchodzi w nowy zakres szybciej niż z regulatorem schodkowym jak qdomyos,
  a żadna komenda poza zakresem nie zmienia prędkości o więcej niż 0,5 km/h.
- **KA-5:** gdy tętno jest w strefie ±2 bpm wokół środka przez 5 min (test
  jednostkowy z płaskim tętnem), to regulator nie wysyła żadnej komendy.
- **KA-6:** gdy w `running` telemetria pokazuje ręczną zmianę prędkości
  z konsoli, to następna komenda regulatora różni się od prędkości ręcznej
  o najwyżej 0,1 km/h przy tętnie w zakresie (bez powrotu do prędkości sprzed
  zmiany).
- **KA-7:** gdy trening wraca z `hr_lost` albo `hr_high` do `running`, to
  pierwsza komenda regulatora różni się od prędkości z telemetrii o najwyżej
  0,5 km/h.
- **KA-8:** gdy regulator jest przez 3 min na `speed_max_kmh` z tętnem poniżej
  zakresu, a potem tętno przechodzi nad środek zakresu, to pierwsza komenda
  zwolnienia idzie w ciągu 30 s od przejścia (całka się nie nabiła).
- **KA-9:** gdy w `armed` czas biegu zaczyna rosnąć przy prędkości z konsoli
  6,5 km/h i `speed_min_kmh` 1,6, to stan jest `running` i do bieżni nie idzie
  żadna komenda prędkości.
- **KA-10:** gdy trening trwał 10 min, to `GET /api/workout/trace` zwraca CSV
  z nagłówkiem z sekcji „Zapis przebiegu” i co najmniej 120 wierszami
  z rosnącym `t_s` co 5 s; przed pierwszym treningiem zwraca sam nagłówek.
- **KA-11:** gdy trening się skończył i stan jest `idle`, to `trace_rows`
  w `/api/status` jest > 0, a panel pokazuje „Pobierz przebieg”, który pobiera
  plik `przebieg-treningu.csv`; po kolejnym starcie `trace_rows` liczy od 0.
- **KA-12:** gdy bufor przebiegu się zapełni, to trening trwa dalej, a
  `trace_rows` przestaje rosnąć.
- **KA-13:** gdy trening przechodzi z `armed` do `running` i kończy się, to
  w logu są dwa wpisy `I` „Wolna pamięć: …”.
- **KA-14:** gdy serwer WWW startuje, to wszystkie endpointy, z
  `GET /api/workout/trace`, są zarejestrowane, a limit zostawia co najmniej 4
  wolne miejsca.
- **KA-15:** README opisuje nowe zachowanie regulatora, start od prędkości
  z konsoli i pobieranie przebiegu.
- **KA-16:** (ręczna weryfikacja po wdrożeniu, poza planem) gdy
  użytkownik biegnie na bieżni trening Baza 36 min 115–138 bez ręcznej
  zmiany prędkości, to według pobranego przebiegu tętno wchodzi
  w zakres w ciągu 4 min, potem nie wychodzi z niego na dłużej niż 60 s naraz,
  a komendy w zakresie zmieniają prędkość o 0,1 km/h nie częściej niż co 15 s.

## Decyzje autora

- Strefa ±2 bpm wokół środka i komenda dopiero przy odejściu o ≥0,1 km/h —
  krok 0,1 km/h zmienia tętno o ~0,6 bpm, mniej niż szum odczytu, więc bez nich
  prędkość drgałaby ±0,1 (zastrzeżenie krytyki podejścia).
- Granice kroku symetryczne w górę i w dół; asymetria spadku tętna tylko
  w symulatorze — źródła ją mierzą, ale żaden regulator jej nie stosuje.
- Dolna granica truchtu to limit `speed_min_kmh` użytkownika; regulator nie
  zgaduje progu marsz/bieg.
- Siatka odporności i luźniejsze progi KA-3 niż KA-1 — rzeczywista odpowiedź
  tętna użytkownika przy 6–8 km/h jest nieznana; dokładne strojenie po
  pierwszym biegu z zapisu przebiegu.
- Bufor binarny i wysyłka porcjami — CSV z 2 h ma ~50–60 KB, a stos serwera
  ma 6 KB i PSRAM jest wyłączony.
- Pomiar wolnej pamięci w logu — sterta podczas treningu nie była mierzona.
- Kryterium na bieżni KA-16 z oknem 60 s zamiast 30 s z tl-z8m.1 — dociąganie
  do środka jest wolniejsze, a tętno z bieżni odświeża się co ~5 s.

## Do rozstrzygnięcia w planie

- Okno średniej tętna (5–10 s) i wartości `Kp`, `Ki` strojone na symulatorze.
- Postać danych w buforze przebiegu i wielkość porcji wysyłki.
- Kształt nieliniowości modelu symulatora (np. inne wzmocnienie dla marszu
  i truchtu) w granicach siatki odporności.
- Miejsce wpisu wiersza przebiegu (zegar treningu co 1 s czy cykl regulatora).
