# Ustalenia: tl-uvm

## Obszary

### Przepływ startu sieci (gdzie wpiąć mDNS)

- `wifi_manager_init()` robi `esp_netif_init`, `esp_event_loop_create_default`,
  tworzy netif AP i STA, rejestruje handlery (`components/wifi_manager/wifi_manager.c:42-60`).
- Tryb AP: hostname `treadlink` best-effort na netif AP
  (`components/wifi_manager/wifi_manager.c:78`).
- Tryb STA: hostname DHCP `treadlink` z `ESP_ERROR_CHECK`
  (`components/wifi_manager/wifi_manager.c:93`).
- `app_main` woła `wifi_manager_init()`, potem `start_ap` albo `start_sta` według
  `s_config.wifi_mode`, potem serwer HTTP (`main/main.c:199-208`).
- Serwer HTTP na `HTTPD_DEFAULT_CONFIG()`, czyli port 80
  (`components/web_server/web_server.c:480`).

### Kontrakt API `espressif/mdns` (v1.16.0, wymaga IDF >=5.0)

- `esp_err_t mdns_init(void);` — wymaga domyślnej pętli zdarzeń (`mdns.h:215`).
- `esp_err_t mdns_hostname_set(const char *hostname);` (`mdns.h:234`).
- `esp_err_t mdns_instance_name_set(const char *instance_name);` (`mdns.h:336`).
- `esp_err_t mdns_service_add(const char *instance_name, const char *service_type,
  const char *proto, uint16_t port, mdns_txt_item_t txt[], size_t num_items);` (`mdns.h:360`).
- Alias: `mdns_delegate_hostname_add(const char *hostname,
  const mdns_ip_addr_t *address_list)` wymaga listy adresów IP, bez śledzenia
  DHCP (`mdns.h:282`); zmiana IP wymaga `mdns_delegate_hostname_set_address`
  (`mdns.h:297`).

### Budowanie i zależności

- PlatformIO `espressif32@6.13.0`, ESP-IDF 5.5.3 (`platformio.ini:8`,
  `~/.platformio/packages/framework-espidf/version.txt`).
- Brak `idf_component.yml` w repo; `.gitignore` już pomija `managed_components/`
  i `dependencies.lock` (`.gitignore:12-13`).
- Builder PIO ustawia `IDF_COMPONENT_OVERWRITE_MANAGED_COMPONENTS`, czyli
  obsługuje menedżer komponentów (`~/.platformio/platforms/espressif32/builder/frameworks/espidf.py:286`).
- `wifi_manager` REQUIRES: `esp_wifi esp_netif esp_event config_store`
  (`components/wifi_manager/CMakeLists.txt:4`).
- sdkconfig ma tylko `CONFIG_LWIP_DNS_SUPPORT_MDNS_QUERIES=y` (klient), brak respondera
  (`sdkconfig.seeed_xiao_esp32s3:1993`).

### Testy i komendy jakości

- Brama: `pio run` (`.aby/settings.json` `gates.check`).
- Testy natywne obejmują tylko czystą logikę; `wifi_manager` poza `env:native`
  (`platformio.ini:16-29`) — mDNS weryfikowany ręcznie na urządzeniu.
- Linux tego komputera rozwiązuje `.local` (`/etc/nsswitch.conf:10` `mdns4_minimal`);
  dostępne `avahi-browse`, `avahi-resolve`.

### Narzędzia OTA i dokumentacja

- `tools/flash/wifi.sh` bierze host z argumentu albo `~/.config/treadlink/host`
  (`tools/flash/wifi.sh:14-16`); dziś plik zawiera IP `192.168.0.94`.
- Testy `ota_upload.test.sh` już używają `treadlink.local` jako hosta
  (`tools/flash/ota_upload.test.sh:62`).
- Skill: „Host bierze z argumentu albo `~/.config/treadlink/host`”
  (`skills/flash-firmware/SKILL.md:18-19`).
- README: przykłady z `192.168.4.1` (`README.md:104`, `README.md:116`, `README.md:134`).

## Zmieniane frazy

- `"treadlink"` (hostname) — `components/wifi_manager/wifi_manager.c:78`,
  `components/wifi_manager/wifi_manager.c:93`
- `192.168.4.1` — `README.md:104`, `README.md:116`, `README.md:134`, `docs/index.html:69`

## Istniejące odpowiedniki

- `esp_netif_set_hostname` — nazwa w DHCP, nie odpowiada na zapytania `.local`
  (`components/wifi_manager/wifi_manager.c:93`).
- mDNS responder: brak.

## Reguły

- `clean-code` — nowy kod C (stała hostname zamiast trzech literałów).
- `documentation` — README/skill flash wspominają adres urządzenia.
- `kaizen` — zakres: alias `tl.local` opcjonalny.
- `languages` — komentarze kodu po angielsku jak w repo.
- `tdd` — brak testowalnej logiki natywnie; weryfikacja ręczna.

## Luki

- Nie sprawdzono, czy PIO pobierze komponent przy `pio run` w tym środowisku (sieć,
  `idf-component-manager` w penv) — wyjdzie przy budowie.

## Otwarte decyzje

- Alias `tl.local` — pominąć albo delegować z aktualizacją IP na `IP_EVENT_STA_GOT_IP`
  (`mdns.h:282`, `mdns.h:297`, `components/wifi_manager/wifi_manager.c:36-40`).
- Miejsce init mDNS — w `wifi_manager_init()` (`components/wifi_manager/wifi_manager.c:44`)
  albo osobny komponent wołany z `main/main.c:200`.
- Plik `idf_component.yml` — w `main/` czy w `components/wifi_manager/`.
- Dokumentacja — czy README/skill przechodzą na `treadlink.local` jako domyślny
  przykład.
