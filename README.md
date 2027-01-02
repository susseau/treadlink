# TreadLink

ESP32-S3 firmware that bridges a BLE treadmill (FTMS) to a Garmin watch by
presenting as a Running Speed and Cadence (RSC) footpod sensor.

Built for the [Seeed Studio XIAO ESP32-S3](https://www.seeedstudio.com/XIAO-ESP32S3-p-5627.html).

## Install

Build and flash over USB with PlatformIO (`tools/flash/usb.sh`, see
[Building](#building)), or download the binaries from the
[latest release](https://github.com/susseau/treadlink/releases/latest).

## What it does

Most Garmin watches don't natively support BLE treadmill data (FTMS).
TreadLink sits between your treadmill and watch:

```text
Treadmill ──BLE FTMS──> TreadLink ──BLE RSC──> Garmin Watch
                            │
                        WiFi Web UI
```

- Connects to any BLE FTMS treadmill as a client
- Advertises as a footpod sensor that Garmin watches discover natively
- Converts speed, cadence, distance, and incline data in real time
- Provides a web UI for setup, monitoring, and treadmill control

## Features

- **Dual-role BLE** — simultaneous GATT client (treadmill) and GATT server (Garmin)
- **Auto-reconnect** — listens for the saved treadmill's advertisements and
  connects within seconds of it powering on
- **Treadmill control** — set speed, incline, start/stop via FTMS Control
  Point from the web UI
- **WiFi web UI** — responsive single-page interface for configuration and
  live data. The old panel stays at /; the tablet page is at /tablet.
  Before a workout it fetches today's workout from the Garmin service and starts
  it; during the workout it shows the live numbers under a strip of the whole
  plan: one block per phase with its minutes, filled up to the present moment.
  Behind the numbers a chart shows the target heart rate of the current phase as
  a band and the measured heart rate as a line that ends in a dot at the present
  moment; a thin line shows the pace, which inside the band is your usual pace
  for that heart rate range. Without a remembered speed for the range, the
  height of the line comes from the speed limits. The chart also gives the name
  of the phase, its target range, a ruler of the time left in it, the average
  heart rate since its start, and the target range and length of the next phase.
  Touching the big numbers swaps the heart rate and the pace, both in the
  numbers and in the lines, until the next touch or a page refresh. The strip
  and the chart come back after the page is refreshed.
  Without a connected
  treadmill, "Szukaj bieżni" (find the treadmill) connects the saved one or the
  only one found; when it finds several, choose yours in the old panel. The page
  is designed for 1024 × 640 px and shrinks to fit a smaller browser window;
  a button in its top bar turns the full screen on and off, and "Rozpocznij"
  (start) turns it on.
  To change the tablet colors, edit components/web_server/web/tablet/theme.css.
  Each color has a light and a dark value.
  The rules of the page's look (roles of the colors, type, spacing, chart lines)
  are in [DESIGN.md](DESIGN.md).
- **Speed unit support** — km/h and mph throughout
- **Simulated data** — diagnostics mode to test Garmin integration without a treadmill
- **Status LED** — blink patterns indicate connection state
- **Persistent config** — NVS storage for treadmill address, WiFi
  credentials, cadence settings, the address of the Garmin service

## Hardware

- Seeed Studio XIAO ESP32-S3
- USB-C cable for power and initial flashing
- Optional: 3D printed case (see [3D Printed Case](#3d-printed-case))

## 3D Printed Case

The XIAO ESP32-S3 fits the case **"Seeed ESP32-C3/C6/S3 case with room for
antenna"** by **Choffa** on MakerWorld (it also holds the included antenna).
It is not redistributed here because of its MakerWorld license; get it from
[MakerWorld](https://makerworld.com/en/search/models?keyword=Seeed%20ESP32-C3%2FC6%2FS3%20case%20with%20room%20for%20antenna).

## Building

Requires [PlatformIO](https://platformio.org/).

```bash
# Build
pio run

# Clean build and flash over USB
tools/flash/usb.sh

# Monitor serial output
pio device monitor
```

### Updating over Wi-Fi (OTA)

The device keeps two firmware slots and accepts a new image at
`POST /api/ota`. The first flash of a firmware with this feature must go over
USB (`pio run -t upload`): it installs the two-slot partition table. Saved
settings survive it.

OTA is off until you set an OTA token (8–64 characters, no spaces) in the
settings of the web UI. Requests without the matching `X-OTA-Token` header
are rejected; the token is never shown again, leaving the field empty keeps
it. Changing the token or ticking "Wyłącz OTA" (turn OTA off) needs the
current token.

The device answers at `tread.local` (mDNS) on Linux and macOS, so that name
works as the host. To change it, edit `CONFIG_TREADLINK_HOSTNAME` in
`sdkconfig.seeed_xiao_esp32s3` (or run `pio run -t menuconfig`, menu
"TreadLink network") and rebuild; the same name goes to DHCP. Android before
12 does not resolve `.local` names: use the IP address or a DNS entry there.

Once the token is set, build from scratch and upload from the repository root:

```bash
tools/flash/wifi.sh [host]
```

It reads the host from `~/.config/treadlink/host` when no argument is given,
and the token from `TREADLINK_OTA_TOKEN` or `~/.config/treadlink/ota-token`
(keep that file `chmod 600`). The clean build matters: CMake computes the
version stored in the image only when it configures, so without it the version
would not change after a new commit. Agents use the project skill
`skills/flash-firmware` (linked from `.claude/skills`).

To upload a ready image, call the upload script directly:

```bash
TREADLINK_OTA_TOKEN=<token> tools/flash/ota_upload.sh 192.168.4.1
```

The script sends `.pio/build/seeed_xiao_esp32s3/firmware.bin` (or the file
given as the second argument) and waits until `/api/status` reports the
version stored in the image. It refuses an image whose version the device
already runs: after a rollback the result could not be told apart, so commit
the change first.

The version comes from the `VERSION` file. A build of the commit that last
changed it, in a full clone without local changes, reports that version
alone (`0.1.11`); any other build with git history, including a shallow
clone, adds the commit (`0.1.11-g72c1705`) and `-dirty`
for uncommitted changes, so every clean commit uploads as a new version.
Without git, or when a git query fails, the build warns and uses the
`VERSION` file alone.

A plain request works too:

```bash
curl -H "X-OTA-Token: <token>" \
  --data-binary @.pio/build/seeed_xiao_esp32s3/firmware.bin \
  http://192.168.4.1/api/ota
```

The web installer writes the firmware to the first slot and switches the
device back to it, keeping the saved settings.

The upload is refused (409) while a heart-rate workout runs. A new image is
kept once it has run for 30 seconds with the network up (in station mode an IP
from the router, or the fallback access point). One that resets earlier goes
back to the previous image; one without network after 2 minutes does too. The
script then reports the old version and fails, unless the reset comes after it
saw the new version. The next upload is accepted once the image is kept.

## Setup

1. Flash firmware over USB (`tools/flash/usb.sh`)
2. Connect to the **TreadLink** WiFi AP (password: `treadlink`)
3. Browse to `192.168.4.1` (or `http://tread.local`)
4. Scan for your treadmill and connect
5. On your Garmin watch: Settings > Sensors > Add > search for "TreadLink"
6. Start a treadmill run on Garmin — speed and cadence data will flow automatically.
   The cadence is an estimate from the belt speed, not a measurement: while TreadLink
   is connected, the watch does not use its own cadence measurement

To use your home WiFi instead of AP mode, configure WiFi STA credentials in
the web UI settings. The panel then stays at `http://tread.local`.

If the device gets no IP from your home WiFi for 30 seconds (wrong password,
router off), it also opens the **TreadLink** AP, so the panel stays at
`192.168.4.1`. It keeps trying your WiFi every minute and closes the AP once
connected.

The **WiFi** row in the panel's connection card shows the network state:
grey "TreadLink AP" in AP mode, green "Connected to" your network, yellow
"Connecting to" your network while waiting for an IP, and yellow "No
connection to … — TreadLink AP on" once the fallback AP is up.

### HTTPS through a reverse proxy

The device serves plain HTTP only, and no public certificate authority signs
`.local` names. To open the panel over HTTPS without browser warnings and
without installing certificates on each device, put a reverse proxy in front
of it, for example on a home NAS or router, under a domain you own:

1. Reserve the device's IP address in the router's DHCP settings.
2. Get a Let's Encrypt certificate for the domain through the DNS-01
   challenge (e.g. with acme.sh and the DNS provider's API). It needs no
   open port; a wildcard certificate (`*.example.com`) covers later names
   too.
3. Add a DNS A record `tread.example.com` pointing to the proxy's LAN
   address. Public DNS may hold a private address; the name then works only
   at home.
4. Forward `https://tread.example.com` on the proxy to
   `http://<device IP>:80`, with that certificate.

This also works on devices that do not resolve `.local`, such as Android
before 12. Do not expose the proxy to the internet: the panel has no login.

Over HTTPS the panel installs as an app: in Chrome choose "Install app", in
Safari "Add to Home Screen". It then opens full screen with its own icon.
Over plain HTTP (`tread.local`) browsers only add a bookmark shortcut.
Over HTTPS the panel also keeps the screen on while the treadmill is connected.

## Garmin Coach workouts

`garmin-sync` is a small Go service for a home NAS. When the panel asks, it
reads today's Garmin Coach run from Garmin Connect and returns it as TreadLink
steps. It listens only on `127.0.0.1` of the NAS, so other devices at home
reach it only through a reverse proxy. TreadLink works without it.

### Deploying to a NAS

You need:

- on the computer: `podman` and `jq`
- on the NAS: Docker with Compose v2 as `/usr/local/bin/docker`, and ssh login
  with a key for a user in the `docker` group
- that user's UID and GID in `garmin-sync/deploy/compose.yaml`: the file has
  `1026:100`; if `id` on the NAS shows other numbers, change `user` and commit

The service lives in `/volume2/docker/garmin-sync/` on the NAS. Before the
first deployment, put its configuration there, based on the example:

```bash
ssh ds220 mkdir -p /volume2/docker/garmin-sync
ssh ds220 'cat > /volume2/docker/garmin-sync/garmin-sync.env' \
  < garmin-sync/deploy/garmin-sync.env.example
```

Then edit `garmin-sync.env` on the NAS: `PANEL_ORIGINS` lists every address you
open the panel at, exactly as in the browser's address bar. Other pages cannot
read the workout.

The deployment is configured by the `deploy` section of `.aby/settings.json` and
run by `aby`, a private tool of the author. From an up-to-date `main`:

```bash
~/projects/aby/src/aby deploy
```

It connects to `ds220`; set `NAS_HOST` for another ssh host. It builds the
image, sends it to the NAS, starts it and succeeds once the service reports the
new version. It never touches the saved Garmin token in `data/`. When nothing in
`garmin-sync/` changed, it does nothing.

Without `aby`, run the same steps by hand:

```bash
version="$(cat VERSION)-$(git rev-parse --short HEAD)"
image="localhost/garmin-sync:$version"
dir=/volume2/docker/garmin-sync
docker=/usr/local/bin/docker
podman build --platform linux/amd64 --build-arg "VERSION=$version" \
  -t "$image" garmin-sync &&
  podman save "$image" | ssh ds220 "$docker load" &&
  ssh ds220 "mkdir -p $dir/data && chmod 700 $dir/data" &&
  ssh ds220 "cat > $dir/compose.yaml" < garmin-sync/deploy/compose.yaml &&
  echo "GARMIN_SYNC_VERSION=$version" | ssh ds220 "cat > $dir/.env" &&
  ssh ds220 "cd $dir && $docker compose up -d"
```

The service starts again by itself after the NAS restarts.

To change the panel addresses, edit `garmin-sync.env` on the NAS and restart the
service with the new file:

```bash
ssh ds220 'cd /volume2/docker/garmin-sync && /usr/local/bin/docker compose up -d'
```

### Saving workouts

TreadLink keeps the last workout only until a restart or the next start. The
service can save every workout to the NAS: set `TREADLINK_URL` in
`garmin-sync.env` to the fixed address of TreadLink, such as
`http://192.168.1.50`, and restart the service as above. An empty address turns
saving off.

Each finished workout gets its own directory in
`/volume2/docker/garmin-sync/data/workouts/`, named with the date of saving and
the workout id. It holds the workout trace (`workout-trace.csv`), the event log
(`log.json`), the status with the firmware version (`status.json`) and the
settings (`config.json`), without passwords. Nothing is deleted automatically.

The service asks TreadLink for its state every 10 minutes, and every minute
during a workout. Leave TreadLink powered for a minute after the run, or for 10
minutes when the workout was shorter than that. Wait as long before starting the
next workout: a new start erases the previous one from TreadLink.

### Proxy

In DSM open Control Panel > Login Portal > Advanced > Reverse Proxy and add:

| Source | Destination |
| --- | --- |
| `https://garmin.example.com` | `http://127.0.0.1:8090` |

The name needs a DNS record pointing to the NAS and a certificate, as in
[HTTPS through a reverse proxy](#https-through-a-reverse-proxy); assign the
certificate in Control Panel > Security > Certificate > Settings.

A panel opened over HTTPS needs the service over HTTPS too: browsers block
plain HTTP requests from such a page. Do not expose the proxy to the internet:
the service has no login.

### Signing in

The first time, go in this order: deploy the service, add the proxy, sign in,
and enter the service address, such as `https://garmin.example.com`, in the
panel settings under "Adres usługi Garmin". The address is saved on the device
and works in every browser and on `/tablet`.

Sign in on a computer with a web browser, Go, `jq` and ssh access to the NAS:

```bash
tools/garmin/login.sh
```

The script opens the Garmin sign-in page in the browser and waits up to 10
minutes. Enter the password and the MFA code only on that page: the script and
the NAS never see them. The NAS receives only a token, saved in `data/`, and
the service uses it without a restart. The script succeeds once the service
reports `ok`. Like the deployment, it connects to `ds220` unless you set
`NAS_HOST`.

The service renews the token every day. Sign in again when the panel shows
"Zaloguj się ponownie do Garmina na komputerze", for example after the NAS was
off for 30 days. A failed sign-in keeps the old token.

## Web UI

The web interface provides:

- **Live data** — speed, cadence, distance, incline updated in real time
- **Treadmill scan & connect** — discover and pair BLE FTMS treadmills
- **Treadmill control** — speed/incline sliders, presets, start/stop (when supported)
- **Configuration** — WiFi mode, speed units, cadence estimation parameters
- **Simulate** — test Garmin integration without a treadmill
- **Log viewer** — real-time event log for debugging
- **Heart-rate workout** — set a heart-rate range and a duration, then start
  the belt from the treadmill console; TreadLink adjusts the speed to keep your
  heart rate in range. Without a fresh heart rate for 15 s it slows to the
  minimum speed and waits; above the maximum heart rate it slows to the minimum
  speed and stops the belt if the heart rate stays too high. A workout can
  also have many steps, sent as JSON to `POST /api/workout/start`:

  ```json
  {
    "jump": "boost",
    "steps": [
      { "hr_low": 115, "hr_high": 138, "duration_s": 420 },
      {
        "repeat": 3,
        "steps": [
          { "hr_low": 138, "hr_high": 148, "duration_s": 480 },
          { "hr_low": 115, "hr_high": 138, "duration_s": 180 }
        ]
      }
    ]
  }
  ```

  - `name` — optional, up to 63 bytes (a longer one is cut); the tablet shows it
    during the workout
  - `jump` — how the speed goes up when a step changes the range: `boost`
    (the default) overshoots the target speed for a moment so the heart rate
    rises faster, `direct` goes straight to the target speed
  - `repeat` — makes a group: its `steps` run 1–64 times in a row; a group
    cannot contain another group
  - `kind` — optional in each step, what it is for: `warmup`, `interval`,
    `recovery`, `rest` or `cooldown`; any other value is ignored and does not
    reject the workout
  - limits — up to 64 steps after the groups are expanded, each step at least
    30 s, the whole workout 60–7200 s, the body up to 6144 bytes (a longer one
    gets 413)

  `GET /api/workout/plan` returns the plan of the last started workout, with its
  groups expanded, until TreadLink restarts. The `id` is the same as in
  `/api/status`, and `kind` is `null` in a step without a known one:

  ```json
  {
    "id": "00000000000000aa",
    "speed_min_kmh": 1.6,
    "speed_max_kmh": 11.0,
    "steps": [
      {
        "hr_low": 115,
        "hr_high": 138,
        "duration_s": 420,
        "kind": "warmup",
        "usual_speed_kmh": 6.5
      }
    ]
  }
  ```

  `speed_min_kmh` and `speed_max_kmh` are the speed limits of that workout in
  km/h, taken at its start.

  `usual_speed_kmh` is the speed in km/h remembered from earlier workouts for
  the middle of the heart rate range, or `null` when there is none. It stays as
  it was at the start of the workout.

  Before the first workout it answers 404 with `{"error":"no_workout"}`.

  In the panel, paste the JSON under "Trening z kroków (JSON)" in the workout
  card. A preview shows the steps and groups, the number of steps, the total
  time and the kind of jump; then press "Rozpocznij z kroków". The panel
  remembers the last text that started a workout and fills it in after a
  reload.

  "Pobierz z Garmina" in the same place fetches today's Garmin Coach run from
  the `garmin-sync` service and shows it in the preview without starting it.
  Enter the address of the service in the settings under "Adres usługi
  Garmin"; it is saved at once on the device, so it works in every browser and
  on `/tablet`. A failed fetch clears the steps field, so an earlier workout
  cannot be mistaken for today's:

  | Message | What to do |
  | --- | --- |
  | Wpisz adres usługi Garmin w ustawieniach | Enter the address |
  | Dziś dzień odpoczynku | Nothing: the plan has only rest today |
  | Brak biegu w planie na dziś | Check today's plan in Garmin Connect |
  | Zaloguj się ponownie do Garmina na komputerze | [Sign in](#signing-in) from the computer |
  | Garmin nie odpowiada, spróbuj później | Try again later |
  | Trening ma krok bez zakresu tętna | Run it from the watch |
  | Trening ma krok bez czasu trwania | Run it from the watch |
  | Krok albo trening jest za krótki | Run it from the watch |
  | Trening jest dłuższy niż 2 godziny | Run it from the watch |
  | Trening ma ponad 64 kroki | Run it from the watch |
  | Garmin nie podał kroków treningu | Run it from the watch |
  | Nieznany układ kroków treningu | Run it from the watch |
  | Brak połączenia z usługą Garmin | Check the address and the service |

  "Run it from the watch" means that TreadLink cannot run this workout: a
  step has no heart-rate range or no set time, the workout breaks the limits
  above, or its steps are missing or in an unknown layout. A missing address
  leaves the steps field as it was.

  During a workout with more than one step the view shows the current step
  and its repetition ("Krok 4/7 · powt. 2/3"), a large countdown of the step,
  the time left in the whole workout and the next step ("Dalej: 115–138 ·
  3:00", or "Dalej: koniec" in the last step).
- **Workout trace** — after a workout, "Pobierz przebieg" in the workout
  card downloads `przebieg-treningu.csv`: every 5 s the heart rate, its
  average, the speed, the target speed and the regulator's corrections. The
  last two columns are `step`, the number of the workout step counted from 1,
  and `phase`, what drives the speed: `boost` (overshoot after a step change),
  `target` (the target speed of the new step) or `regulator`; it is empty when
  the state is not `running`. The trace stays in memory until the next workout
  starts or TreadLink restarts; it holds up to 2 hours.

  `GET /api/workout/trace` gives the same file. The optional `from`, such as
  `/api/workout/trace?from=98`, leaves out the rows before that index, counted
  from 0; past the last row only the header comes. `from` is a whole number
  from 0 to 65535 of at most 5 digits and the only parameter: any other query
  gets 400 with `{"error":"invalid_from"}`.

## Heart-rate regulation

- **Starts from your speed** — when the belt starts, TreadLink keeps the
  speed set on the console and regulates from there. The first correction
  comes with the first heart-rate readings.
- **Gets going quickly** — while the average heart rate is below the range,
  a belt slower than 2.5 km/h goes to 2.5 km/h in one step. From there up to
  5 km/h it speeds up by up to 0.5 km/h every 10 s. This also applies after a
  slowdown. The maximum speed from the settings still holds.
- **Pulls towards the middle of the range** — every 5 s TreadLink compares
  the average heart rate with the middle of the range (±2 bpm counts as on
  target). Apart from getting going, it corrects the speed at most every
  15 s: by 0.1 km/h while the heart rate is inside the range, by up to
  0.5 km/h outside it.
- **Follows you** — a speed change on the console, or the return after a
  lost or too high heart rate, becomes the new starting point.
- **Jumps on a step change** — when a step brings a new range, TreadLink
  estimates the speed for its middle and goes there at once instead of
  creeping. Upwards it overshoots that speed for at most 60 s, until the
  heart rate reaches the middle of the range; downwards it goes straight.
  While it has no remembered speed for the range, the way up is careful: at
  most 1 km/h faster and no overshoot, then the regulator adds the rest. The
  first entry into a new range can therefore take over 3 minutes.
  A workout with `jump` set to `direct` never overshoots. A speed change on
  the console ends the jump.
- **Remembers your speeds** — a step of at least 3 minutes that ends inside
  its range leaves the speed you ran at that heart rate. TreadLink keeps
  these speeds, also after a restart, and uses them for the next jumps
  instead of estimating.
- **Minimum speed as the floor** — the minimum speed from the settings is
  the lowest speed the regulator chooses, e.g. your slowest jog.

## Workout safety

- **Limits in settings** — maximum speed (2–16 km/h, default 11), minimum
  speed (1.6–8 km/h, default 1.6) and maximum heart rate (120–220 bpm,
  default 175). No speed command sent by TreadLink exceeds the maximum,
  including manual control; a console speed above the maximum is cut back
  right away. The limits cannot be changed during a workout.
- **Heart rate above the limit** — TreadLink drops to the minimum speed; if the
  heart rate is still above the maximum 60 s later, it stops the belt.
- **Losing the treadmill does not stop the belt** — when the Bluetooth
  connection to the treadmill drops, TreadLink can no longer send commands and
  the belt keeps running. Always clip on the treadmill safety key during a
  heart-rate workout: only the key stops the belt then.
- **Ending a workout does not stop the belt** — "Zakończ" on the tablet asks
  once more for 3 s, then TreadLink ends the workout and slows the belt to the
  minimum speed, repeating the command until the treadmill confirms it. Without
  control of the treadmill the belt keeps its speed and only the device log says
  so. Stopping the workout in the panel does the same, without the question.
- **Downgrading firmware** — once settings are saved by this firmware, going
  back to an older version resets the configuration (WiFi AP mode, no saved
  treadmill).

## Treadmill trial page

`tools/tablet-probe/treadlink-trial.html` guides a phone user through the nine
checks of a treadmill trial, sends the speed, incline and stop commands itself
and saves a report on the computer. Run it on a computer in the same network:

```bash
python3 tools/tablet-probe/trace_server.py tmp/ftms-trace <phone-ip>
```

Then open `http://<computer-ip>:8000/treadlink-trial.html` on the phone. Only
that phone can reach TreadLink through the server. The recording and the report
land in `tmp/ftms-trace/`. TreadLink's speed limits must allow 2.0 and 2.5 km/h.
When `tread.local` does not resolve, pass the port and the TreadLink address:
`trace_server.py tmp/ftms-trace <phone-ip> 8000 <treadlink-ip>`.

## Architecture

```text
components/
├── event_log/           # Device event log and ms clock
├── ble_common/          # Shared NimBLE stack init
├── ble_ftms_client/     # GATT client — connects to treadmill
├── ble_rsc_server/      # GATT server — advertises as footpod
├── treadmill_telemetry/  # FTMS → km/h, distance and RSC values (pure, tested native)
├── telemetry_service/    # Telemetry state behind a mutex for BLE and HTTP tasks
├── ftms_parse/          # FTMS Treadmill Data parser incl. heart rate
├── config_model/        # Config layout, limits, MAC parsing, migration
├── treadmill_limits/    # Panel command → request in limits (pure, native)
├── cmd_queue/           # Control Point queue, safety first, confirmed
├── api_json/           # JSON objects of the HTTP API (pure, tested native)
├── hr_regulator/        # Heart rate → speed regulator
├── wifi_policy/         # Fallback AP rule (pure, tested native)
├── rsc_adv_policy/      # When to advertise RSC to Garmin (pure, tested native)
├── workout/             # Workout state machine and safety reactions
├── workout_service/     # Runs the workout on telemetry and a 1 s tick
├── workout_trace/       # Workout trace rows in RAM and their CSV format
├── settings/            # Settings in RAM, change rules and NVS (core tested native)
├── wifi_manager/        # WiFi AP/STA management
├── web_server/          # HTTP REST API + embedded HTML UI
├── device_status/       # Device state for the panel and LED (rules tested native)
└── led_status/          # Status LED blink patterns
main/
├── main.c               # Orchestration + callbacks
└── image_confirmation.c # Keeps or rolls back a new OTA image
garmin-sync/             # Go service for a NAS: today's Garmin Coach run as steps
test/                    # Native PC tests: pio test -e native
tools/
├── flash/               # Build and flash over USB or Wi-Fi (OTA), with tests
├── garmin/              # Signs in to Garmin, stores the token on the NAS; tests
├── tablet-probe/        # Treadmill probe and trial pages with their server
├── panel_gzip.py        # Bundles and gzips the web UI before every pio run build
├── panel_bundle.py      # Joins the panel scripts listed in app.js.list
├── panel_size.test.mjs  # Fails when a panel file exceeds 500 lines
├── headless_chrome.mjs  # Runs a page in a headless Chrome for the tests
├── mobile_chrome.mjs    # The same in a Chrome that acts like the one on a tablet
├── tablet_harness.mjs   # Opens the tablet page in Chrome with a substituted status
├── tablet_harness_page.mjs # The part of the harness that runs in the browser
├── tablet_chart_harness.mjs # Opens the workout screen with its chart for the tests
├── tablet_page.test.mjs # Tests: node --test tools/tablet_page.test.mjs
├── tablet_workout.test.mjs # Tests of the workout screen
├── tablet_workout_clock.test.mjs # Tests of the workout times between two statuses
├── tablet_plan_strip.test.mjs # Tests of the plan strip above the workout numbers
├── tablet_phase_chart.test.mjs # Tests of the chart of the current phase
├── tablet_measure_swap.test.mjs # Tests of swapping the heart rate and the pace
├── tablet_pace_line.test.mjs # Tests of the scale of the pace line
├── tablet_before_workout.test.mjs # Tests of fetching and starting a workout
├── tablet_plan.test.mjs # Tests of the plan: phases, limits, start, wait
├── tablet_treadmill_search.test.mjs # Tests of finding and connecting the treadmill
├── tablet_fonts.test.mjs # Tests that the tablet fonts come from the device
├── tablet_colors.test.mjs # Fails when a tablet color is outside theme.css
├── cmake_reconfigure.py # Forces a CMake reconfigure after component CMake changes
├── cmake_cache_guard.py # Decides whether the CMake cache is stale
└── cmake_cache_guard_test.py # Tests: python3 tools/cmake_cache_guard_test.py
```

## LED Status

| Pattern | Meaning |
| ------- | ------- |
| Slow blink (1s) | No connection |
| Fast blink (100ms) | Scanning / connecting |
| Double blink | Treadmill connected, waiting for Garmin |
| Triple blink | Home WiFi unreachable, TreadLink AP on, nothing connected |
| Solid on | Both connected — data flowing |

## Credits

TreadLink started as a fork of
[nathanmarlor/treadlink](https://github.com/nathanmarlor/treadlink) by Nathan
Marlor. Many thanks to Nathan for the starting point: the FTMS → RSC bridge idea
and the original firmware this project grew from.

## License

MIT — see [LICENSE](LICENSE). The original copyright notice is kept as the
license requires.
