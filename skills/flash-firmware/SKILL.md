---
name: flash-firmware
description: Użyj gdy trzeba zbudować i wgrać firmware TreadLink na urządzenie przez Wi-Fi (OTA) albo USB, np. „wgraj firmware”, „wrzuć na urządzenie”, „zaktualizuj urządzenie”, „flash”, „OTA”.
---

# Wgrać firmware

## Zasady

Komendy uruchamiaj z katalogu głównego repo. Oba skrypty budują firmware od
zera, więc obraz ma aktualną wersję; ustawienia urządzenia zostają.

## Kroki

1. **Wybierz drogę:** USB przy pierwszym wgraniu, po zmianie `partitions.csv`,
   gdy urządzenie nie odpowiada w sieci albo nikt nie zna tokenu OTA; w
   pozostałych przypadkach Wi-Fi.
2. **Sprawdź, co nadpiszesz:** `curl -fsS http://<host>/api/status` podaje
   działającą wersję w polu `version`. Końcówka `-g<commit>` to próbny build:
   gdy `git merge-base --is-ancestor <commit> HEAD` zwraca kod inny niż 0,
   wgranie usunie z urządzenia zmiany innego brancha. Powiedz użytkownikowi,
   które, i zapytaj o zgodę.
3. **Wgraj przez Wi-Fi:** `tools/flash/wifi.sh [host]`. Host bierze
   z argumentu albo `~/.config/treadlink/host`, token z `TREADLINK_OTA_TOKEN`
   albo `~/.config/treadlink/ota-token`. Urządzenie odpowiada na
   `tread.local` (nazwa z `CONFIG_TREADLINK_HOSTNAME`), więc to dobry host.
   Kod 2 z `Missing`/`Empty <plik>`: zapytaj użytkownika o adres albo token
   i zapisz go w tym pliku (token z `chmod 600`), potem ponów.
4. **Odczytaj wynik Wi-Fi:**
   - `Running <wersja>`: gotowe; urządzenie zatrzyma obraz po 30 s pracy z
     siecią, log pokaże `Firmware confirmed`.
   - `Device already runs <wersja>`: nic nowego do wgrania; zacommituj zmianę.
   - `workout_active`: trwa trening; poproś użytkownika o jego zakończenie i
     ponów.
   - `invalid_token` albo `ota_disabled`: zły token albo brak tokenu na
     urządzeniu; zapytaj użytkownika albo wgraj przez USB.
   - `flash_failed` tuż po poprzednim wgraniu: poprzedni obraz jest jeszcze w
     30-sekundowej próbie; poczekaj na `Firmware confirmed` i ponów.
   - `invalid_image`, `invalid_size` albo `upload_failed`: zepsuty obraz albo
     transfer; ponów, a przy powtórce wgraj przez USB.
   - `Device does not run <wersja>`: obraz nie wystartował i urządzenie
     wróciło do poprzedniego; przeczytaj `http://<host>/api/log`.
5. **Wgraj przez USB:** poproś użytkownika o podłączenie urządzenia kablem USB
   do tego komputera i uruchom `tools/flash/usb.sh`; przy kilku portach
   szeregowych dodaj `--upload-port /dev/ttyACM0`.
6. **Sprawdź wersję:** `curl -fsS http://<host>/api/status` podaje działającą
   wersję w polu `version`.
