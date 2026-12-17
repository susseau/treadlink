# mDNS tread.local - plan implementacji (tl-uvm)

**Cel:** Urządzenie ogłasza się w sieci jako `tread.local` (mDNS) pod nazwą
ustawianą przed buildem, a OTA z tego komputera używa tej nazwy.

**Architektura:** `wifi_manager` dostaje zależność `espressif/mdns` i opcję
Kconfig `TREADLINK_HOSTNAME` (domyślnie `tread`). `wifi_manager_init()`
startuje responder mDNS z tą nazwą i usługą `_http._tcp` na porcie 80; ta sama
nazwa idzie do DHCP w AP i STA.

**Stack:** ESP-IDF 5.5.3 przez PlatformIO, komponent `espressif/mdns`
^1.16.0, Kconfig.

**Spec:** brak — plan-only z ticketu tl-uvm

**Waga review:** dwójka — T1: nie (hostname `"treadlink"` ustawiają tylko
`components/wifi_manager/wifi_manager.c:78,93`; pozostałe trafienia
`git grep '"treadlink"'` — hasło AP `wifi_manager.c:68`, namespace NVS
`config_store.c:7`, TAG `main/main.c:20` — to nie hostname i zostają); T1z: tak (hostname DHCP
`treadlink` mogą znać router albo DNS na NAS); T2: nie (nowy responder, bez
istniejących danych)

## Global constraints

- Dodać komponent espressif/mdns: mdns_init, mdns_hostname_set("treadlink"),
  usługa \_http.\_tcp na porcie 80.
- Opcjonalnie alias tl.local (mdns_delegate_hostname_add).
- Kryteria: ping/curl treadlink.local z Linuxa działa; flash-firmware/OTA może
  używać treadlink.local.
- Uwaga: Android 10 (tablet konsoli) nie rozwiązuje .local — tam DNS na NAS.

## Odstępstwa

- **Nazwa urządzenia** — ticket: `mdns_hostname_set("treadlink")` → plan:
  `mdns_hostname_set(CONFIG_TREADLINK_HOSTNAME)`, opcja Kconfig z domyślną
  wartością `tread`, ta sama nazwa w DHCP. Powód: decyzja użytkownika
  w notatkach ticketu (nazwa `tread` wszędzie, zmieniana w sdkconfig w repo).
  Constraint: „Dodać komponent espressif/mdns: mdns_init,
  mdns_hostname_set("treadlink"), usługa \_http.\_tcp na porcie 80.”
  Taski: 1.
- **Kryteria na nowej nazwie** — ticket: ping/curl i OTA na `treadlink.local`
  → plan: na `tread.local`, a `~/.config/treadlink/host` = `tread.local` po
  weryfikacji. Powód: decyzja użytkownika w notatkach ticketu. Constraint:
  „Kryteria: ping/curl treadlink.local z Linuxa działa; flash-firmware/OTA może
  używać treadlink.local.” Taski: 2.
- **Bez aliasu** — ticket: opcjonalny alias `tl.local` → plan: bez aliasu.
  Powód: decyzja użytkownika (jedna nazwa); delegat wymagałby śledzenia IP
  z DHCP. Constraint: „Opcjonalnie alias tl.local
  (mdns_delegate_hostname_add).” Taski: 1.

## File Structure

- `components/wifi_manager/idf_component.yml` (nowy) — deklaruje zależność
  komponentu od `espressif/mdns`; zależy od: brak
- `components/wifi_manager/Kconfig` (nowy) — definiuje nazwę urządzenia
  w sieci; zależy od: brak
- `components/wifi_manager/CMakeLists.txt` — rejestruje komponent
  z wymaganiami; zależy od: `components/wifi_manager/idf_component.yml`
- `components/wifi_manager/wifi_manager.c` — zarządza Wi-Fi urządzenia;
  zależy od: `components/wifi_manager/Kconfig`,
  `components/wifi_manager/CMakeLists.txt`
- `sdkconfig.seeed_xiao_esp32s3` — przechowuje konfigurację builda płytki;
  zależy od: `components/wifi_manager/Kconfig`
- `README.md` — opisuje użycie urządzenia; zależy od: brak
- `skills/flash-firmware/SKILL.md` — prowadzi agenta przez wgranie firmware;
  zależy od: brak

---

## Task 1: Responder mDNS z nazwą z Kconfig

**Pliki:**

- Utwórz: `components/wifi_manager/idf_component.yml`
- Utwórz: `components/wifi_manager/Kconfig`
- Zmodyfikuj: `components/wifi_manager/CMakeLists.txt:1-5`
- Zmodyfikuj: `components/wifi_manager/wifi_manager.c:1-8`
- Zmodyfikuj: `components/wifi_manager/wifi_manager.c:42-58`
- Zmodyfikuj: `components/wifi_manager/wifi_manager.c:78`
- Zmodyfikuj: `components/wifi_manager/wifi_manager.c:93`
- Zmodyfikuj: `sdkconfig.seeed_xiao_esp32s3` — wpisy dopisuje build
- Zmodyfikuj: `README.md:89`
- Zmodyfikuj: `README.md:134-140`
- Zmodyfikuj: `skills/flash-firmware/SKILL.md:18-22`

**Interfejsy:**

- Konsumuje: brak
- Produkuje: opcja `CONFIG_TREADLINK_HOSTNAME` (string, domyślnie `"tread"`);
  urządzenie odpowiada na `<CONFIG_TREADLINK_HOSTNAME>.local` i ogłasza
  `_http._tcp` na porcie 80 (Task 2)

**Wzorce:**

- `components/wifi_manager/wifi_manager.c` — tag logu `TAG`, komentarze po
  angielsku, wcięcie 4 spacje; `ESP_ERROR_CHECK` zostaje tam, gdzie był.

**Reguły stosowalne:**

- `clean-code` — nazwa z jednej opcji zamiast dwóch literałów `"treadlink"`;
  awaria mDNS nie restartuje urządzenia, bo panel działa dalej po IP.
- `documentation` — README i skill mówią, pod jaką nazwą szukać urządzenia
  i gdzie ją zmienić.
- `languages` — kod, komentarze i README po angielsku, skill po polsku jak
  dotąd.

**Tryb wykonania (rekomendacja):** inline-batch — mała zmiana, a build pobiera
komponent z sieci i przepisuje `sdkconfig.seeed_xiao_esp32s3`, co warto
zobaczyć w sesji prowadzącej.

**Wykonawca (rekomendacja):** claude / cheap — plan podaje cały kod, wykonawca
nie projektuje.

**Bez TDD:** `wifi_manager` działa tylko na ESP32 i jest poza `env:native`
(`platformio.ini:16-29`); zachowanie mDNS sprawdza Task 2 na urządzeniu. Tu
weryfikacją jest build i wpis w sdkconfig.

Bez zmian zostają `README.md:104`, `README.md:116` i `docs/index.html:69`
z adresem `192.168.4.1`: to adres trybu AP, nadal poprawny.

- [ ] **Krok 3: Zaimplementuj minimalnie**

Utwórz `components/wifi_manager/idf_component.yml`:

```yaml
dependencies:
  espressif/mdns: "^1.16.0"
```

Utwórz `components/wifi_manager/Kconfig`:

```text
menu "TreadLink network"

    config TREADLINK_HOSTNAME
        string "Device name on the network"
        default "tread"
        help
            Hostname sent to DHCP and announced over mDNS, so the device
            answers at <name>.local. Use letters, digits and hyphens only.

endmenu
```

Zastąp całą treść `components/wifi_manager/CMakeLists.txt`:

```cmake
idf_component_register(
    SRCS "wifi_manager.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_wifi esp_netif esp_event config_store
    PRIV_REQUIRES espressif__mdns
)
```

W `components/wifi_manager/wifi_manager.c` zastąp linie 1-8 (include'y
i `TAG`):

```c
#include "wifi_manager.h"
#include "esp_check.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_log.h"
#include "mdns.h"
#include "sdkconfig.h"
#include <string.h>

static const char *TAG = "wifi_mgr";

// web_server starts httpd with HTTPD_DEFAULT_CONFIG(), i.e. on port 80
static const uint16_t PANEL_HTTP_PORT = 80;
```

Bezpośrednio przed `esp_err_t wifi_manager_init(void)` (dawna linia 42)
wstaw funkcję:

```c
// Announces <hostname>.local with the panel service.
// mDNS follows the AP and STA netifs by itself.
static esp_err_t start_mdns(void)
{
    const char *host = CONFIG_TREADLINK_HOSTNAME;

    ESP_RETURN_ON_ERROR(mdns_init(), TAG, "mDNS init failed");
    ESP_RETURN_ON_ERROR(mdns_hostname_set(host), TAG,
                        "mDNS hostname failed");
    ESP_RETURN_ON_ERROR(mdns_instance_name_set("TreadLink"), TAG,
                        "mDNS instance name failed");
    ESP_RETURN_ON_ERROR(mdns_service_add(NULL, "_http", "_tcp",
                                         PANEL_HTTP_PORT, NULL, 0),
                        TAG, "mDNS service failed");
    ESP_LOGI(TAG, "mDNS: %s.local", host);
    return ESP_OK;
}

```

W `wifi_manager_init`, między rejestracją handlera `IP_EVENT_STA_GOT_IP`
(dawne linie 55-56) a `ESP_LOGI(TAG, "WiFi manager initialized");` (dawna
linia 58), wstaw:

```c
    // The panel stays reachable by IP, so a mDNS failure is not fatal
    if (start_mdns() != ESP_OK) {
        ESP_LOGW(TAG, "Continuing without mDNS");
    }

```

W `wifi_manager_start_ap` zastąp dawną linię 78
(`esp_netif_set_hostname(s_netif_ap, "treadlink"); // best-effort…`):

```c
    // best-effort, may fail on AP
    esp_netif_set_hostname(s_netif_ap, CONFIG_TREADLINK_HOSTNAME);
```

W `wifi_manager_start_sta` zastąp dawną linię 93
(`ESP_ERROR_CHECK(esp_netif_set_hostname(s_netif_sta, "treadlink"));`):

```c
    ESP_ERROR_CHECK(esp_netif_set_hostname(s_netif_sta,
                                           CONFIG_TREADLINK_HOSTNAME));
```

W `README.md` bezpośrednio przed linią 89 („After that, build from scratch
and upload from the repository root:”) wstaw akapit z pustą linią po nim:

```markdown
The device answers at `tread.local` (mDNS) on Linux and macOS, so that name
works as the host. To change it, edit `CONFIG_TREADLINK_HOSTNAME` in
`sdkconfig.seeed_xiao_esp32s3` (or run `pio run -t menuconfig`, menu
"TreadLink network") and rebuild; the same name goes to DHCP. Android does
not resolve `.local` names: use the IP address or a DNS entry there.
```

W sekcji `## Setup` zastąp punkt 3 (linia 134):

```markdown
3. Browse to `192.168.4.1` (or `http://tread.local`)
```

i akapit kończący sekcję (linie 139-140):

```markdown
To use your home WiFi instead of AP mode, configure WiFi STA credentials in
the web UI settings. The panel then stays at `http://tread.local`.
```

W `skills/flash-firmware/SKILL.md` zastąp krok 2 (linie 18-22):

```markdown
2. **Wgraj przez Wi-Fi:** `tools/flash/wifi.sh [host]`. Host bierze
   z argumentu albo `~/.config/treadlink/host`, token z `TREADLINK_OTA_TOKEN`
   albo `~/.config/treadlink/ota-token`. Urządzenie odpowiada na
   `tread.local` (nazwa z `CONFIG_TREADLINK_HOSTNAME`), więc to dobry host.
   Kod 2 z `Missing`/`Empty <plik>`: zapytaj użytkownika o adres albo token
   i zapisz go w tym pliku (token z `chmod 600`), potem ponów.
```

- [ ] **Krok 4: Uruchom, potwierdź pass**

Build pobiera `espressif/mdns` do `managed_components/` (ignorowane przez
git) i dopisuje do `sdkconfig.seeed_xiao_esp32s3` opcję
`CONFIG_TREADLINK_HOSTNAME` oraz opcje `CONFIG_MDNS_*`.

```bash
pio run &&
  grep -q 'CONFIG_TREADLINK_HOSTNAME="tread"' sdkconfig.seeed_xiao_esp32s3 &&
  ! grep -q 'set_hostname(.*"treadlink"' components/wifi_manager/wifi_manager.c &&
  git status --short
```

Oczekiwany output: `SUCCESS` z `pio run`, potem `git status` pokazuje tylko
pliki z listy plików tasku (bez `managed_components/`
i `dependencies.lock`).

- [ ] **Krok 5: Commit**

```bash
git add components/wifi_manager sdkconfig.seeed_xiao_esp32s3 &&
  git add README.md skills/flash-firmware/SKILL.md &&
  git commit -m "feat(wifi): mDNS tread.local z nazwą z Kconfig (tl-uvm)"
```

---

## Task 2: Weryfikacja na urządzeniu i host OTA

**Pliki:** brak nowych/zmienionych — task zmienia tylko `~/.config/treadlink/host`

**Interfejsy:**

- Konsumuje: firmware z Task 1 — urządzenie odpowiada na `tread.local`,
  usługa `_http._tcp:80`
- Produkuje: `~/.config/treadlink/host` z pierwszą linią `tread.local`

**Wzorce:**

- `skills/flash-firmware/SKILL.md` — kroki 2-3: wgranie przez
  `tools/flash/wifi.sh` i odczyt wyniku (`Running <wersja>`,
  `workout_active`, `invalid_token`).

**Reguły stosowalne:**

- Brak — task tylko uruchamia istniejące skrypty i sprawdza sieć, nie pisze
  kodu ani dokumentacji.

**Tryb wykonania (rekomendacja):** inline-batch — wgrywa firmware na fizyczne
urządzenie użytkownika i może wymagać jego reakcji (trening w toku, token).

**Wykonawca (rekomendacja):** claude / trivial — komendy podane w całości,
bez zmian kodu.

- [ ] **Krok 1: Wgraj firmware OTA**

`~/.config/treadlink/host` ma dziś IP urządzenia (`192.168.0.94`), więc
skrypt trafi na nie bez mDNS.

```bash
tools/flash/wifi.sh
```

Oczekiwany output: `Running <wersja>`. Inny wynik obsłuż według kroku 3
`skills/flash-firmware/SKILL.md`; przy `workout_active` albo braku tokenu
zapytaj użytkownika.

- [ ] **Krok 2: Sprawdź nazwę z Linuxa**

```bash
getent hosts tread.local &&
  ping -c 3 tread.local &&
  curl -fsS http://tread.local/api/status &&
  avahi-browse -rpt _http._tcp
```

Oczekiwany output: `getent` zwraca IP urządzenia, `ping` 3 odpowiedzi, `curl`
JSON z polem `version` równym wersji z Kroku 1, `avahi-browse` linię
z `TreadLink` i portem `80`.

Przy porażce `getent` albo `ping` sprawdź urządzenie po IP (plik hosta nadal
je zawiera):

```bash
IP="$(head -n 1 "$HOME/.config/treadlink/host")" &&
  curl -fsS "http://$IP/api/status" &&
  curl -fsS "http://$IP/api/log" | grep -i mdns
```

`mDNS: tread.local` w logu przy działającym `curl` po IP: zapisz w raporcie,
że sieć blokuje multicast. `Continuing without mDNS`: zapisz, że responder
nie wystartował. Brak obu linii (bufor logu się przewinął): zapisz to.
W każdym z tych przypadków nie wykonuj Kroku 3.

- [ ] **Krok 3: Przełącz host OTA na nazwę**

```bash
printf 'tread.local\n' > "$HOME/.config/treadlink/host" &&
  test "$(head -n 1 "$HOME/.config/treadlink/host")" = tread.local
```

Oczekiwany output: brak, exit 0. Wynik Kroków 1-3 (wersja, IP z `getent`)
zapisz w raporcie tasku.
