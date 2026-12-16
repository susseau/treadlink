# Research: sterowanie prędkością bieżni tętnem (tl-nif)

Dowody bez rekomendacji. „(wyliczone)” = przeliczenie własne.

## qdomyos-zwift (GPL-3, tylko opis zachowania)

Commit 7061931, baza
`https://github.com/cagnulein/qdomyos-zwift/blob/706193186966813d3c08391d604307b6c35520a0/src/`.

- Nie PID: co 10 s stały krok ±0,2 km/h albo nic (`homeform.cpp#L9756`,
  `#L9988`, `#L13974`).
- Tryb HRmin/HRmax: średnia z 20 próbek (`metric.cpp#L105-114`); > HRmax
  → −0,2, < HRmin → +0,2; „pushy” w paśmie: +0,2 gdy licznik cykli
  > 30/(HRmax − HR), np. co ~40 s przy 10 bpm pod HRmax (wyliczone) —
  piła do HRmax (`homeform.cpp#L10054-10067`).
- Tryb strefowy: strefa = cała strefa % HRmax, krok ±0,2, pushy w górny pas
  (`homeform.cpp#L9746-9975`).

## Literatura

| Źródło | Warunki | Cykl | Regulator | τ HR | k bpm/(km/h) |
| --- | --- | --- | --- | --- | --- |
| [Hunt & Fankhauser 2016 a][h1] | bieg, n=24 | 5 s | — | 57,6±23,6 s | 6,7 |
| [Hunt & Fankhauser 2016 b][h2] | bieg, n=30 | 5 s | z całkowaniem, prefiltr 120 s | — | — |
| [Wang & Hunt 2023][w1] | bieg | 5 s | PI | 70,6 s; 2. rząd 18,6+38 s | 7,9 |
| [Wang & Hunt 2024][w2] | marsz ≤2,2 km/h | 5 s | PI | 35–70 s | 7,9–22 |
| [Su i in. 2010][s1] | marsz ≤2,4 km/h, n=1 | — | — | 9,5 s wzrost / 27 s spadek | 5,8 / 4,9 |
| [Su i in. 2007][s2] | marsz 3–7 km/h | 15 s | Hammerstein + H∞ | ≈35 s + opóźn. 30–45 s | nieliniowe |
| [Cheng i in. 2008][c1] | marsz 5–7 km/h | 6 s | LQ + H∞ | ≈33 s + dryf 16 min | nieliniowe |
| [Huang i in.][hu] | bieg (robot) | 5 s / wykonanie 30 s | PI + anti-windup | — | 6,9 |

- Hunt 2016 b: oscylacja ~0,01 Hz (okres ~100 s) przy zbyt dużym
  wzmocnieniu pętli, napędzana wolną zmiennością HR; rozwiązanie: wzmocnienie
  przy 0,01 Hz ≈0,063 km/h/bpm (wyliczone), RMSE 2,96 bpm, zmiany prędkości
  „ledwo odczuwalne”. HR 1 Hz, średnia z 5 próbek.
- Hunt 2016 a: k przy wzroście prędkości większe niż przy spadku (30,2 vs
  23,6), τ bez różnicy (bieg).
- Su 2010: przy marszu spadek HR ~3× wolniejszy niż wzrost; powyżej
  ~4,8 km/h silna nieliniowość.
- Su 2007: ta sama zmiana prędkości daje mniejszą zmianę HR przy 3 km/h niż
  przy 6 km/h; filtr wykładniczy α=0,35, odrzucanie odczytów spoza 50–150.
- Huang: Kp 0,0207 (m/s)/bpm, Ki 0,000544 (m/s)/(bpm·s); całka zerowana przy
  zmianie znaku błędu, |I| ≤ 450 bpm·s; korekta co 30 s, ±0,5 m/s,
  zaokrąglenie 0,1 m/s.

## Praktyki

- Całkowanie: Hunt, Wang, Huang. Anti-windup: tylko Huang.
- Strefa martwa: qdomyos, ESPHome; w literaturze brak.
- Asymetria wzrost/spadek: zmierzona (Su, Hunt), w regulatorach niestosowana.
- Ekstrapolacja trendu HR / predyktor Smitha: brak w źródłach.

## Inne open source

- [ESPHome-Treadmill-FTMS][es] (brak licencji): co 4 s, krok po 2 kolejnych
  odczytach poza strefą, ±0,1 km/h, ±0,5 gdy > 10 bpm poza; w strefie nic.
  Dokumentacja: „~0.1-0.5 km/h per 20 s, zone step <3 min will not settle”.
- GoldenCheetah: brak trybu HR.

## Luki

- Marsz 1,6–2,4 km/h: dane tylko 1 osoby (Su 2010).
- Krok 0,1 km/h ≈ 0,5–0,6 bpm statycznie (wyliczone) < szum 1–2 bpm; żadne
  źródło nie omawia tej kwantyzacji.
- Wszystkie badania: pas Polar 1 Hz; brak danych o HR z bieżni co ~5 s.
- Brak progów odczuwalności zmian prędkości przy marszu.

[h1]: https://pmc.ncbi.nlm.nih.gov/articles/PMC4687158/
[h2]: https://arbor.bfh.ch/server/api/core/bitstreams/268191f7-1620-4e9c-9a11-648def4ef191/content
[w1]: https://pmc.ncbi.nlm.nih.gov/articles/PMC10593204/
[w2]: https://www.frontiersin.org/journals/control-engineering/articles/10.3389/fcteg.2024.1343851/full
[s1]: https://pdfs.semanticscholar.org/6f83/be9fb3259ab5a21f94213b622d00ec09a1b2.pdf
[s2]: https://opus.lib.uts.edu.au/bitstream/10453/5821/3/2006015231.pdf
[c1]: https://opus.lib.uts.edu.au/bitstream/10453/10979/1/2008002924.pdf
[hu]: https://arxiv.org/pdf/2612.14487
[es]: https://github.com/samsonovss/ESPHome-Treadmill-FTMS
