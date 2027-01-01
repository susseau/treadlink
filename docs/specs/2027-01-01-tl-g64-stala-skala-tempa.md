# Stała skala tempa na wykresie fazy - spec (tl-g64)

**Waga review:** solo — T1: nie (`GET /api/workout/plan` dostaje tylko nowe
pola, a jedyny czytelnik w repo, `workout-record.js`, zmienia się razem z nim);
T1z: nie; T2: nie (zapis pamięci prędkości bez zmian)

## Cel

Na wykresie fazy użytkownik widzi swoje tempo na tle tego, co dla niego zwykłe
w danym zakresie tętna. Dziś minimum i maksimum skali zmieniają się w trakcie
fazy i przesuwają całą linię.

## Zakres

- Stała skala tempa w fazie, według zwykłej prędkości dla zakresu tętna
- Skala z granic prędkości, gdy zwykłej prędkości brak
- Tempo poza skalą na krawędzi wykresu
- Zwykła prędkość kroków i granice prędkości w `GET /api/workout/plan`
- Opis nowych pól i znaczenia linii tempa na wykresie w `README.md`

## Poza zakresem

- Trening z celem tempa — tl-6av
- Podpisy tempa na wykresie — użytkownik wybrał wykres bez nich
- Skala tętna, pasma, średnia i podziałka czasu — zostają bez zmian
- Regulator, skok prędkości i zapis pamięci prędkości — zmienia się tylko
  rysunek
- Zwykła prędkość z wcześniejszych powtórzeń tego samego treningu — skala ma
  być znana od startu

## Global constraints

- Prędkości w API i obliczeniach są w km/h.
- Sterowanie bieżnią działa tak samo jak przed zmianą.
- Kod i komentarze po angielsku, dokumenty po polsku, `README.md` po angielsku.

## Podejścia

**Wybrane:** pasmo celu to zwykłe tempo, od tempa przy dolnym tętnie zakresu do
tempa przy górnym — linia w paśmie znaczy, że użytkownik biegnie jak zwykle

**Odrzucone:**

- stałe ±1,5 km/h na całą wysokość wykresu — pasmo nic nie mówi wtedy o tempie
- bez pamięci: szacunek z innego zakresu tętna — może być mocno przesunięty
- bez pamięci: ukryta linia tempa — po zamianie tętna i tempa nie ma głównej
  linii

## Projekt

### Zwykła prędkość kroku

Zwykła prędkość to prędkość dla środka zakresu tętna kroku,
`(hr_low + hr_high) / 2`. Urządzenie liczy ją tak jak cel skoku prędkości
z pamięci:

1. bierze zapamiętany punkt (tętno, prędkość) najbliższy środkowi, najdalej
   10 uderzeń od niego;
2. przelicza go na środek: 1 km/h na każde 5 uderzeń różnicy;
3. zaokrągla do 0,1 km/h i ogranicza do prędkości minimalnej i maksymalnej
   treningu.

Bez takiego punktu krok nie ma zwykłej prędkości.

Liczą się pamięć i granice prędkości z chwili startu treningu. Koniec treningu,
który dopisuje nowe punkty, i zmiana ustawień nie zmieniają wartości podawanych
dla tego treningu.

### Odpowiedź `GET /api/workout/plan`

```json
{
  "id": "00000000000000aa",
  "speed_min_kmh": 1.6,
  "speed_max_kmh": 11.0,
  "steps": [
    {
      "hr_low": 138,
      "hr_high": 148,
      "duration_s": 480,
      "kind": "interval",
      "usual_speed_kmh": 9.4
    }
  ]
}
```

- `speed_min_kmh`, `speed_max_kmh` — granice prędkości treningu, raz na
  odpowiedź.
- `usual_speed_kmh` — zwykła prędkość kroku albo `null`, gdy jej brak.
- Prędkości mają jedno miejsce po przecinku.
- Plan z 64 kroków z nowymi polami mieści się w odpowiedzi.
- Dotychczasowe pola i błędy `no_workout` i `plan_too_long` zostają bez zmian.

Tablet odrzuca cały plan z ostrzeżeniem w konsoli, tak jak dziś przy złym
kroku, gdy `usual_speed_kmh` nie jest liczbą ani `null`, granica prędkości nie
jest liczbą albo minimalna jest większa od maksymalnej. Równe granice są
poprawne: ustawienia przyjmują np. 2,0 i 2,04 km/h, a w odpowiedzi obie to 2,0.

### Skala na wykresie

Skala zależy tylko od planu i numeru fazy, nie od pomiarów. Obowiązuje dla
całej widocznej linii tempa, także dla końcówki poprzedniej fazy po lewej.

**Ze zwykłą prędkością:** prędkość leży na wysokości tętna
`środek zakresu + (prędkość − zwykła) × 5` w skali tętna tej fazy. Zwykła
prędkość jest więc w połowie pasma, a na jego krawędziach prędkości przy
`hr_low` i `hr_high`. Przykład: 138–148 i zwykłe 9,4 km/h daje pasmo
8,4–10,4 km/h.

**Bez zwykłej prędkości:** `speed_min_kmh` leży na y 296, `speed_max_kmh` na
y 172, a prędkości między nimi proporcjonalnie. Przy równych granicach ta
prędkość leży na y 234, wolniejsze na y 312, a szybsze na y 146.

**Poza wykresem:** punkt powyżej y 146 staje na y 146, a punkt poniżej y 312 na
y 312, w obu skalach. Zatrzymany pas to nadal prędkość 0.

Zamiana tętna i tempa nie zmienia skali: ta sama linia tempa jest wtedy gruba
i ma kropkę.

### Testowanie

Testy native sprawdzają zwykłą prędkość i odpowiedź API, a testy strony
w Chrome położenie punktów linii przy podstawionym planie i przebiegu.

Nowa odpowiedź zmienia też istniejące testy:

- `tools/tablet_plan_strip.test.mjs` i `tools/tablet_phase_chart.test.mjs` —
  podstawione plany dostają poprawne pola prędkości
- „błędny plan nie trafia na pasek” — każdy plan jest błędny tylko w polu, które
  sprawdza
- „cienka linia tempa” — sprawdza nową skalę
- `test/test_workout_api` i `test/test_workout_plan_json` — dokładne teksty
  i długość odpowiedzi dla 64 kroków

## Kryteria akceptacji

Kryteria KA-1 do KA-6 dotyczą fazy 138–148 między fazami 115–138.

- **KA-1:** gdy `usual_speed_kmh` to 9,4, to prędkości 8,4, 9,4 i 10,4 km/h leżą
  na y 210, 191 i 172 (±1 px)
- **KA-2:** gdy w trakcie fazy przybywa pomiar wolniejszy albo szybszy od
  wszystkich poprzednich, to y wcześniejszych punktów linii tempa się nie
  zmienia
- **KA-3:** gdy strona zostaje odświeżona w trakcie fazy, to te same pomiary mają
  to samo y co przed odświeżeniem
- **KA-4:** gdy `usual_speed_kmh` to 9,4, to prędkość 1,7 km/h leży na y 312,
  a 13 km/h na y 146
- **KA-5:** gdy `usual_speed_kmh` to `null`, a granice to 1,6 i 11 km/h, to
  prędkości 1,6, 6,3 i 11 km/h leżą na y 296, 234 i 172 (±1 px), a 0 km/h na
  y 312
- **KA-6:** gdy użytkownik zamieni tętno i tempo, to gruba linia tempa ma te same
  punkty co wcześniej cienka, a kropka stoi na jej końcu
- **KA-7:** gdy przy starcie pamięć ma punkt 140 uderzeń i 9,0 km/h, a krok ma
  zakres 138–148, to `usual_speed_kmh` tego kroku to 9,6
- **KA-8:** gdy pamięć nie ma punktu w odległości do 10 uderzeń od środka zakresu,
  to `usual_speed_kmh` to `null`
- **KA-9:** gdy przeliczona prędkość wychodzi poza granice treningu, to
  `usual_speed_kmh` jest równe tej granicy
- **KA-10:** gdy trening się skończy i dopisze do pamięci nową prędkość dla
  zakresu, to odpowiedź `GET /api/workout/plan` jest identyczna jak w trakcie
  treningu
- **KA-11:** gdy po starcie treningu zmienią się granice prędkości w ustawieniach,
  to odpowiedź nadal podaje granice ze startu
- **KA-12:** gdy plan ma 64 kroki z `kind` i `usual_speed_kmh`, to
  `GET /api/workout/plan` odpowiada 200 z kompletem kroków
- **KA-13:** gdy `usual_speed_kmh` w odpowiedzi to tekst albo `speed_min_kmh` jest
  większe od `speed_max_kmh`, to tablet nie rysuje wykresu i zapisuje
  ostrzeżenie w konsoli
- **KA-14:** `README.md` opisuje `speed_min_kmh`, `speed_max_kmh`
  i `usual_speed_kmh` przy `GET /api/workout/plan`, a przy opisie wykresu podaje,
  że tempo w paśmie to zwykłe tempo dla tego zakresu tętna, a bez zapamiętanej
  prędkości wysokość linii wynika z granic prędkości
- **KA-15:** gdy `usual_speed_kmh` to `null`, a obie granice to 2,0 km/h, to
  tablet rysuje wykres, a prędkości 1,9, 2,0 i 2,1 km/h leżą na y 312, 234 i 146
  (±1 px)

## Decyzje autora

- Tempo poza skalą na krawędzi wykresu — tak działa dziś tętno
- Zwykła prędkość w odpowiedzi z planem — tablet pobiera ją raz na trening
  i ponownie po odświeżeniu
- Stan pamięci i granic ze startu treningu — odświeżenie po końcu treningu nie
  przesuwa linii
- Zwykła prędkość liczona jak cel skoku z pamięci — wykres pokazuje prędkość, do
  której regulator skacze z pamięci; skok z wcześniejszego powtórzenia może mieć
  inną
- Bardzo wąski zakres tętna bez osobnej reguły — skala tętna jest tam tak samo
  czuła
- Sukces także po odświeżeniu strony i granice zadania — założenia przyjęte
  z ticketu

## Do rozstrzygnięcia w planie

- Gdzie urządzenie trzyma wartości ze startu i jak trafiają do odpowiedzi pod
  tą samą blokadą co plan
- Jak wspólnie użyć istniejącego przeliczenia prędkości na środek zakresu
  w skoku i w odpowiedzi
- Jak powiązać przelicznik 5 uderzeń na 1 km/h na tablecie z firmware
