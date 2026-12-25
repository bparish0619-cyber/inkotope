<p align="center">
  <img src="assets/Parchment_OS.jpg" alt="Parchment OS Logo — E-Ink · Voice · Smart Hub" width="760">
</p>

<h3 align="center">Open E-Ink, Voice AI &amp; Smart Hub firmware for the Seeed Studio reTerminal Sticky</h3>

<p align="center">
  <a href="https://bparish0619-cyber.github.io/parchment-os/"><img src="https://img.shields.io/badge/Install-Web%20Flasher-111111?style=for-the-badge" alt="Web Flasher"></a>
  <a href="https://bparish0619-cyber.github.io/parchment-os/ble-ota.html"><img src="https://img.shields.io/badge/Update-BLE%20OTA-222222?style=for-the-badge" alt="BLE OTA Updater"></a>
  <a href="https://github.com/bparish0619-cyber/parchment-os/actions/workflows/build.yml"><img src="https://img.shields.io/github/actions/workflow/status/bparish0619-cyber/parchment-os/build.yml?branch=main&style=for-the-badge&label=Build" alt="Build Status"></a>
  <a href="https://github.com/bparish0619-cyber/parchment-os/releases"><img src="https://img.shields.io/github/v/release/bparish0619-cyber/parchment-os?style=for-the-badge&color=444444" alt="Latest Release"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-MIT-555555?style=for-the-badge" alt="MIT License"></a>
</p>

<p align="center">
  <a href="#install--update-in-60-seconds">Install</a> ·
  <a href="#why-parchment-os">What's New</a> ·
  <a href="#features">Features</a> ·
  <a href="#voice-notes--ai-setup">Voice AI</a> ·
  <a href="#battery-life-architecture">Battery</a> ·
  <a href="#home-assistant-dashboard">Home Assistant</a> ·
  <a href="#lua-apps">Lua Apps</a> ·
  <a href="CONTRIBUTING.md">Contribute</a>
</p>

---

**Parchment OS** turns the **Seeed Studio reTerminal Sticky** (ESP32-S3, 800×480 e-paper, touch, 3 buttons, PDM microphone, microSD) into a low-power magnetic desk/fridge companion — combining **AI voice notes** (OpenAI, Gemini, or Claude), **Home Assistant dashboards**, an **EPUB/TXT reader**, a **Lua 5.4 app runtime**, and **wireless Web Bluetooth OTA updates**.

> Built with [ESPHome](https://esphome.io) and evolved from **[Inkotope](https://github.com/atomlabor/inkotope)** by Atomlabor (MIT License). Fully maintained in English with major wireless, power, UI, and AI upgrades.

## Install & Update in 60 Seconds

### Option 1 — USB-C Web Installer (first install or update)
Open **[bparish0619-cyber.github.io/parchment-os](https://bparish0619-cyber.github.io/parchment-os/)** in Chrome or Edge, connect the Sticky via USB-C, and click **Install**. Always serves the latest build from `main`.

**Should you check "Erase device"?**
- **Updating Parchment OS (or upgrading from Inkotope):** Leave **Erase device** **unchecked** — preserves your Wi-Fi networks, notes, to-dos, time zone, 12h/24h preference, Home Assistant settings, and saved AI API keys.
- **First install, switching from other firmware, or troubleshooting:** Check **Erase device** for a clean flash.

### Option 2 — Wireless Update over Bluetooth (BLE OTA)
1. On the Sticky, open **Settings → Wireless** and tap **Start BLE OTA** (`Parchment-OTA`).
2. Open **[bparish0619-cyber.github.io/parchment-os/ble-ota.html](https://bparish0619-cyber.github.io/parchment-os/ble-ota.html)** in Chrome or Edge (desktop or Android; iOS Safari does not support Web Bluetooth).
3. Click **Connect to Sticky**, click **Fetch Latest Build** (or pick a local `parchment-os.ota.bin` — never the factory image), and tap **Start Wireless Update**.
4. The Sticky verifies CRC32 checksums before committing the new partition and reboots automatically.

### Option 3 — Wireless Update over Wi-Fi
Open `http://parchment-os.local/` (or `http://<device-ip>/`) and upload `parchment-os.ota.bin`.

## Why Parchment OS

How Parchment OS goes beyond the original Inkotope firmware:

| Area | Original Inkotope | Parchment OS (`v2.0+`) |
|---|---|---|
| **Language & Docs** | German UI / comments | **6 languages** (`English`, `Español`, `Français`, `Deutsch`, `日本語`, `中文`) selectable in Setup & Settings + 8-section Guide |
| **Voice Notes & AI** | Text notes only | PDM mic (**up to 30 min** via microSD, 2 min RAM fallback) → chunked **OpenAI**, **Gemini** (`gemini-helium`), or **Claude** transcription, summary & action items |
| **Wireless Updates** | USB-C / Wi-Fi only | Built-in **Web Bluetooth OTA** (`Parchment-OTA`) with 512 KB PSRAM ring buffer & CRC32 check |
| **Wi-Fi RF Tuning** | Default driver settings | `HT20` (+3 dB SNR), `11b/g/n` fallback, `12 s` inactive timeout, `20 dBm` max TX, **Power Save / Max Power** toggle, transfer auto-boost |
| **Battery & CPU** | Always-awake Wi-Fi / higher idle draw | **80 MHz idle CPU** w/ 240 MHz refcounted boost, default **`WIFI_PS_MIN_MODEM`**, IMU low-power/PD (`~3 µA`), **Night Mode Wi-Fi Off**, **Auto Deep Sleep**, **Sleep Now**, **BQ27220 Battery & Power screen** |
| **Clock & Time** | Fixed locale | Visual **6-face Clock Design Picker**, **18-zone Time Zone Picker**, **12h / 24h** toggle + improved accelerometer hysteresis auto-rotation |
| **Settings UI** | Mixed button sizing | Uniform **3-tab (`General` \| `Clock` \| `Wireless`) × 5-row** layout in portrait & landscape |
| **Flashing UX** | Manual compile | One-click GitHub Pages USB-C Web Installer + Web Bluetooth OTA updater + Erase-vs-Keep guidance |

## Features

- **Multi-language UI (6 languages)** – switch anytime between **English**, **Español**, **Français**, **Deutsch**, **日本語**, and **中文** on Step 1 of **Initial Setup** or in **Settings → General → Language**. Includes compact subsetted `Noto Sans CJK JP/SC` font extras (`552` disjoint glyphs), locale-aware date formats, and UTF-8 character wrapping for Japanese and Chinese.
- **Clock home screen (6 faces + 18 world time zones)** – **Classic**, **Minimal**, **Analog**, **Flip** (split-flap desk tiles), **Words** (typographic word clock + 4 minute dots), and **Dial** (Bauhaus 60-tick railway dial with digital pill). Tap the style name or `TZ` badge in *Settings → Clock* to open the full-screen **Clock Design Picker** (with miniature previews and descriptions) or the **18-zone World Time Zone Picker** (`PT`, `MT`, `CT`, `ET`, `AZ`, `AK`, `HI`, `UTC`, `CET`, `AT`, `BRT`, `GMT`, `EET`, `IST`, `CST+8`, `JST`, `AEST`, `NZST` — with DST & Southern Hemisphere support). Optional Parchment OS logo, night mode, and **12-hour / 24-hour** toggle. Pin a note or to-do list next to the clock.
- **Google, iOS & Multi-Calendar app** – sync **up to 10 named calendars** (mix private **Google Calendar**, **Apple iCloud / iOS**, or any **subscribed** `webcal://` / `webcals://` / `.ics` feed; `webcal(s)://` auto-converts to `https://` and self-hosted `http://` LAN feeds are preserved). **Easy mobile setup:** scan the **Calendar QR code** (*Menu → Files → Calendar QR ›*) or open the live `http://<ip>/calendar` manager to add named feeds, auto-detect provider, toggle On/Off, rename, or remove (URLs stay masked strictly in NVS), with dedicated guides for **subscribed** iOS/Mac/Google/Outlook calendars. Automatically migrates legacy single-slot feeds, merges all enabled calendars chronologically into a 14-day agenda with **`[Name]`** badges, live sequential progress (`Syncing 2/4: Work…`), roomy 3-button top bar (`Filter: … ›`, `Setup`, `Sync`) + full-screen **Filter Picker**, and NVS cache for instant offline opens.
- **Voice Notes with AI (Notes app)** – record **up to 30 minutes** (16 kHz, 16-bit mono PCM WAV) streamed directly to **microSD** via a 256 KB PSRAM lock-free ring buffer (falls back to **2 min** in PSRAM without a card). Long clips automatically upload in **2-minute chunks** to **OpenAI**, **Gemini**, or **Claude** for transcription, title, summary, and action items. Includes explicit Wi-Fi readiness checks, NVS-safe transcript overflow to `/notes/`, and optional O(1) `.wav` backup rename.
- **Tuned 2.4 GHz Wi-Fi** – forces **20 MHz (`HT20`)** bandwidth (~+3 dB effective SNR vs HT40), keeps **802.11b/g/n** enabled for long-range fallback, sets a **12 s** STA inactive timeout, caps TX at **`20 dBm`**, re-applies RF parameters on `WIFI_EVENT_STA_START`/`WIFI_EVENT_STA_CONNECTED` (logging `bw`, `tx_max`, `ch`, `rssi`, and `ps`), defaults to `power_save_mode: light` (`WIFI_PS_MIN_MODEM`) with automatic `WIFI_PS_NONE` boost during transfers/AI uploads, and exposes a **Max Power / Power Save** toggle.
- **Bluetooth LE & Wireless OTA** – supports BLE HID keyboards (US QWERTY, key repeat, throttled 20 s reconnect) **and** the built-in **BLE OTA firmware updater** (`Parchment-OTA`) toggled from *Settings → Wireless*.
- **Unified Settings UI** – consistent **3-tab (`General` | `Clock` | `Wireless`) × 5-row** layout with capped button heights, row-uniform font sizing, and hairline dividers in both portrait and landscape orientations (portrait Row 4 uses a roomy 2×2 grid so labels never clip).
- **Home Assistant** – dashboard driven by `/dashboard.json` on the SD card (toggles, sensors, blinds, actions, sub-pages), generic media player (**Music**) with album cover, calendar & weather page, and departures page. Works locally via the ESPHome API and optionally remotely with a long-lived access token (stored on-device only).
- **SD card** – EPUB and TXT reader (hyphenation, justification, footnotes, bookmarks, go to %), image viewer and photo frame (fit or fill), bookshelf with covers, file manager (rename, move, copy, multi-select).
- **Browser Manager (`http://parchment-os.local/files` & `/calendar`)** – upload, download, view, rename, move, copy, automatic photo resizing, to-do list editor, **Voice Notes AI Settings**, and a dedicated mobile-friendly **Multi-Calendar Manager** (`/calendar`) supporting up to 10 named feeds with auto-detect paste, On/Off toggle, rename, remove, and collapsible setup guides.
- **Built-in Apps (alphabetical)** – sorted alphabetically with dedicated icons: Calculator, **Calendar (Google & iOS)**, Dashboard, Notes & To-Do (with Voice Notes), SD Card, Teletext, Wi-Fi setup.
- **More** – improved automatic rotation (1 Hz low-power polling, smoothing, tilt/angle hysteresis, shake suppression, full e-ink refresh on rotate), timer and Pomodoro, quick-settings bar (Wi-Fi, Bluetooth, Sleep), built-in **8-section Guide** explaining every Settings tab, BQ27220 **Battery & Power** telemetry screen.

## Hardware

- **Seeed Studio reTerminal Sticky** (ESP32-S3R8, 8 MB octal PSRAM, 32 MB flash, SSD1677 e-paper display controller, 750 mAh LiPo).
- **SSD2677 panels:** Not yet verified on newer SSD2677 display controllers (shipped since ~Nov 2026). If you have one, please open an [SSD2677 compatibility report](.github/ISSUE_TEMPLATE/ssd2677_report.yml)!
- **microSD card (FAT32)** for books, photos, optional `.wav` voice backups, Lua apps, and `dashboard.json`.
- **RF note:** `20 dBm` is the ESP32-S3's regulatory TX power ceiling — it helps the Sticky reach the router, but **cannot** raise the received RSSI reported from the router. The Sticky's internal 2.4 GHz PCB antenna sits close to the battery and corner magnets; mounting flat on steel/a refrigerator can detune it by ~6–15 dB. For best results, set your router's 2.4 GHz channel width to **20 MHz** on channel `1`, `6`, or `11`, keep BLE off when unused, add a thin non-metal spacer if mounted on steel, and try **Max Power** (*Settings → Wireless*) if weak links drop under modem sleep.

## Battery Life Architecture

The reTerminal Sticky uses a **750 mAh** single-cell lithium battery. Parchment OS **defaults to both Wi-Fi Power Save and Auto Deep Sleep ON** (and `v2.4.0` performs a one-time NVS migration via `pwr_def_v2` so upgraded devices flip both ON even when *Erase device* is unchecked; subsequent manual toggles persist):

- **Idle 80 MHz CPU clock:** base clock runs at `80 MHz` (minimum valid Wi-Fi/APB frequency) when idle, with a mutex-guarded refcounted auto-boost to `240 MHz` during **Lua apps**, **Voice AI uploads**, and **active BLE OTA transfers**.
- **Default Wi-Fi Modem Sleep (`WIFI_PS_MIN_MODEM`):** sleeps between AP beacons while keeping `20 dBm` TX power and `HT20` SNR; transfers and Voice AI uploads auto-boost to `WIFI_PS_NONE`.
- **LSM6DS3TR-C IMU low-power & power-down:** `XL_HM_MODE = 1`, **1 Hz** polling when upright (halved I²C wakeups), powered down (`~3 µA`) when auto-rotate is off, in Night Mode, or in deep sleep.
- **Event-driven background tasks & reduced polling:** `ink_ble_ota` and `ha_worker` block indefinitely (`portMAX_DELAY`) when idle; `ha_loop()` throttled to 500 ms; `battery_level` & `wifi_signal` polled every **10 min** (live refresh on Page 20 open/tap); integer/float audio RMS math and nibble-LUT BLE OTA CRC32.
- **Night Mode Wi-Fi Off** (*Settings → Clock*) – disables Wi-Fi automatically during Night Mode hours and restores it on wake.
- **Auto Deep Sleep (ON by default)** (*Settings → Wireless*) – sleeps after **3 min** idle on battery (skipped while USB-C power is attached on `GPIO9`), wakes every **15 min** daytime / **30 min** in Night Mode with a short **25 s** reachable window on timer wake (full **3 min** on button press!), and calls `esp_wifi_stop()` before entering sleep. Power-hold latches stay asserted while touch (`GPIO42`), SD rail (`GPIO10`/`GPIO8`), and IMU shut down.
- **Sleep Now** (*Quick Bar* or *Settings → Wireless*) – immediate deep sleep until a button press.
- **Bluetooth off by default** – enable only when pairing a BLE keyboard or running BLE OTA.

## First Start

1. The Sticky opens the Wi-Fi access point **Parchment-Setup**. Connect to it and select your Wi-Fi network.
2. Follow the setup wizard on screen (standalone or Home Assistant).
3. Set your time zone and 12h/24h format in **Settings → Clock**.
4. Upload books, photos, apps, or `dashboard.json` via `http://parchment-os.local/files`.

## Voice Notes & AI Setup

All API keys and model overrides are stored **strictly on-device in NVS flash** (never in firmware or git). The browser API returns only masked `saved` / `missing` status flags.

**Easiest setup:** Open `http://parchment-os.local/files` and scroll to **Voice Notes AI Settings** (or enter keys on-device via **Notes → Voice → AI Setup**).

| Provider | How it works | Default models (as of Dec 2026) | Other suggested models |
|---|---|---|---|
| **OpenAI** | Transcribes audio via `/v1/audio/transcriptions`, then summarizes via `/v1/chat/completions` (`max_completion_tokens`) | STT: `gpt-transcribe`, Summary: `gpt-5.6-luna` | STT: `gpt-live-transcribe`, `gpt-4o-transcribe`, `whisper-1`<br>Summary: `gpt-5.6-terra`, `gpt-5.6-sol`, `gpt-5.4-mini`, `gpt-5-mini`, `gpt-4o-mini` |
| **Gemini** | Single multimodal audio request to `:generateContent` (`thinkingLevel: "MINIMAL"` on `gemini-helium*`, skips thinking parts) returning title, summary, action items & transcript | `gemini-helium` | `gemini-4-hydrogen`, `gemini-4-neon`, `gemini-4-carbon`, `gemini-4-argon`, `gemini-3.5-transcribe` |
| **Claude** | Anthropic's Messages API does **not** accept raw audio/WAV directly. Claude mode transcribes first using your saved **OpenAI** (preferred) or **Gemini** key, then summarizes via `/v1/messages`. | `claude-sonnet-5-6` | `claude-opus-5-6`, `claude-sonnet-5-5`, `claude-haiku-5-5`, `claude-sonnet-4-5` |

Audio capture streams 16 kHz, 16-bit mono PCM WAV directly to **microSD** (`/notes/_voice_tmp.wav`, up to **30 min**) through a 256 KB PSRAM ring buffer flushed safely from the main loop (falling back to **2 min** in PSRAM without an SD card). Recordings longer than 2 minutes are streamed from SD in **2-minute chunks** (3.84 MB raw / 5.12 MB base64, well below OpenAI's 25 MB and Gemini's 20 MB limits) on a dedicated 16 KB FreeRTOS task, then summarized in a single call. Full transcripts over 3.5 KB are stored on SD to avoid overflowing ESP32 NVS.

## Home Assistant Dashboard

Copy [`dashboard.example.json`](dashboard.example.json) to the SD card as `/dashboard.json` and adjust the entity IDs.

| Page id | Keys | Shows |
|---|---|---|
| `blinds` | `covers`: up to 3 `{ "entity", "label" }` | blinds with open / stop / close |
| `calendar` | `weather_entity` | calendar and weather |
| `bus` | `stops`: up to 2 `{ "entity", "label" }`, `refresh_service` | departures |

Music playback uses `sensor.sticky_music` and `script.sticky_music` (parameter `command`: `previous`, `play_pause`, `next`, `volume_down`, `volume_up`, `player`). Remote access tokens can be entered in the **Wi-Fi** app → *HA Remote* (stored in NVS only).

## Lua Apps

Apps live in `/apps/<name>/index.lua` on the SD card (a ZIP uploaded to `/apps` installs automatically).
The runtime exposes drawing, touch/key input, NVS storage, SD card access, Wi-Fi RF status/power mode (`ctx.wifi`), PDM audio recording & AI transcription (`ctx.audio`), HTTP, Home Assistant calls, the on-screen keyboard, the accelerometer (`ctx.motion`), and clock pinning (`ctx.clock_pin`). See [`components/inkapp/prelude.lua`](components/inkapp/prelude.lua) and `apps/` for examples.

## Build from Source

Requires ESPHome 2026.11 or newer.

```sh
esphome compile parchment-os.yaml
esphome upload parchment-os.yaml          # first time via USB-C
```

GitHub Actions (`.github/workflows/build.yml`) compiles both `parchment-os.factory.bin` (USB installer) and `parchment-os.ota.bin` (BLE/Wi-Fi OTA), deploys the installer + BLE updater to GitHub Pages on `main`, and attaches release binaries for every tag `v*`.

## Security Note

The setup access point (`Parchment-Setup`), BLE OTA service (`Parchment-OTA`, advertised only while toggled on), and web interface (including firmware upload and `/files/api/ai`) are not password-protected. Use Parchment OS on a trusted network, keep BLE OTA off when not updating, or add passwords in `parchment-os.yaml` (`wifi: ap: password`, `web_server: auth`).

## Recent Changes

- **Calendar touch input & Back button fix (`v2.5.2`)** — fixed why tapping *Filter*, *Setup*, *Sync*, and every other button in `apps/calendar/index.lua` did nothing: `on_input` previously checked `ev.type == "tap"` instead of InkApp's `ev.type == "pointer" and ev.phase == "up"` event; also moved `key` handling (`back`/`esc`, `up`/`down`/`left`/`right`, `ok`) to `ev.phase == "up"` so pressing Back inside Setup/Filter returns to Agenda instead of exiting the app (matching `InkApp::back()`), reversed zone hit-testing order (`topmost first`), and added swipe left/right paging on Agenda.
- **BLE OTA version number & build timestamp** — `.github/workflows/build.yml` now stamps an ISO-8601 UTC `built_at` timestamp into `manifest.json`; `docs/ble-ota.html` fetches `manifest.json` (`cache: 'no-store'`) alongside `parchment-os.ota.bin` (with `Last-Modified` fallback) and displays the **version number plus formatted local build date & time** in both the status line and log (and shows file timestamps when selecting a local `.bin`).
- **Larger Calendar touch targets, Filter Picker, subscription calendar guides & BLE OTA cleanup (`v2.5.1`)** — replaced the cramped 5-button Calendar top bar and 30 px filter chips with **3 large `56 px` buttons** (`Filter: … ›`, `Setup`, `Sync`) and a full-screen **Filter Picker** (`All Calendars`, `Google Only`, `iOS / iCloud Only`, `Subscribed / ICS`, and each named calendar); enlarged footer (`52 px`) and Setup (`48–52 px`, wider `ON/OFF` & `Del`) touch targets; added **`webcals://`** → `https://` normalization in both `/calendar` and `apps/calendar/index.lua`; added dedicated **Subscribed Calendar** guides across `/calendar` and the Calendar app (covering iPhone/iPad *Subscribed Calendar*, Mac *Get Info*, Google *Other calendars*, Outlook *Publish a calendar*, sports/school/Airbnb/Nextcloud feeds, and read-only Exchange URL notes); labeled generic feeds as **`Sub / ICS`**; removed legacy `Inkotope-OTA` log/UI/name-filter text from `docs/ble-ota.html` and `README.md` (older builds remain discoverable via the shared BLE OTA service UUID).
- **Multi-Calendar support — up to 10 named calendars (`v2.5.0`)** — upgraded Calendar storage from 2 single provider slots to **10 indexed NVS slots (`cal_0`–`cal_9`)** with automatic one-time migration (`cal_v2`) from legacy `cal_google_url` / `cal_icloud_url` (works with or without an SD card and stays well under per-key NVS limits); upgraded `/files/api/calendar` with `add`, `toggle`, `rename`, and `delete` actions (raw secret URLs remain masked strictly on-device), auto-detecting **Google**, **iOS / iCloud**, and generic **`.ics`** feeds (`webcal://` → `https://`, preserving `http://` for local LAN feeds); upgraded **`/calendar`** to a full mobile-friendly multi-calendar manager with live count, On/Off toggle, rename, remove, and collapsible guides (plus a tidy summary card on `/files`); upgraded `apps/calendar/index.lua` with sequential sync progress (`Syncing 2/4: Work…`), `[Name]` badges and `C` icon for generic ICS feeds, per-calendar filter chips when `>= 2` calendars exist, compact slot-aware NVS cache, and a 2-tab Setup view (`Calendars (N/10)` list + `Setup Guide`).
- **Easy Calendar QR setup, alphabetical Apps, one-time power-default migration & expanded Clock/TZ pickers (`v2.4.0`)** — added a dedicated mobile-friendly **`/calendar`** web page (smart auto-detect paste box for Google `.ics` and Apple iCloud `webcal://` links + collapsible guides), a scannable **Calendar Setup QR page (Page 24)** linked from *Menu → Files* (`Calendar QR ›`), and live `http://<ip>/calendar` display inside the Calendar app (via new `sys.wifi_ip()` / `ctx.wifi:ip()` bridge); sorted the **Apps page (Page 14)** alphabetically by name with a dedicated `mdi-calendar` icon; added a **one-time NVS migration (`pwr_def_v2`)** in `on_boot` forcing **Wi-Fi Power Save = ON** and **Auto Deep Sleep = ON** on devices upgraded without erasing NVS (subsequent manual toggles persist); expanded *Settings → Clock* with full-screen **Page 22: Clock Design Picker** (6 cards with miniature vector previews & descriptions) and **Page 23: Time Zone Picker** (18 world time zones including `AT`, `BRT`, `GMT`, `EET`, `IST`, `CST+8`, `JST`, `AEST`, `NZST` with verified POSIX offsets & Southern Hemisphere DST while preserving legacy `0..8` indices); updated 6-language i18n keys (including Guide updates) and regenerated disjoint CJK subsets (`552` glyphs).
- **Calendar crash-on-open fix & BLE link fix (`v2.3.2`)** — fixed `apps/calendar/index.lua` crash immediately on launch by renaming `on_start`/`on_stop` to the InkApp runtime lifecycle hooks `on_load`/`on_leave` (previously `C` remained `nil` during `on_draw`), adding a defensive `C = ctx` assignment in `on_draw`, and switching the Wi-Fi status check to `C.device.radios().wifi_connected`. Also guarded `esp_ble_gap_set_preferred_phy` with `CONFIG_BT_BLE_50_FEATURES_SUPPORTED` so all `v2.3.1` fast BLE OTA optimizations link cleanly (Wi-Fi pause, `ESP_COEX_PREFER_BT`, MTU `517`, `7.5–15 ms` interval, `16 KB` flash batching, `495 B` probing & `16 KB` ACK pacing in `docs/ble-ota.html`).
- **Fast BLE OTA updates (`v2.3.1`)** — eliminated major Bluetooth OTA bottlenecks when Power Save & Auto Sleep are enabled: temporarily **pauses Wi-Fi (`esp_wifi_stop()`)** during active BLE OTA uploads (restoring on abort/error/disconnect) and sets **`ESP_COEX_PREFER_BT`** so BLE gets 100% of the 2.4 GHz radio; sets local GATT **MTU to `517`**, requests **BLE 2M PHY**, tightens connection interval to **`7.5–15 ms`** (`latency = 0`, `10 s` timeout), batches `esp_ota_write` in **`16 KB`** chunks with 1-tick yield, and slightly throttles status notifies (`600 ms`); updated `docs/ble-ota.html` to auto-probe **`495 / 244 / 180 / 20 B`** chunks, pace `writeValue` ACKs every **`16 KB`** (11× fewer round-trip stalls vs `1.44 KB`), retry transient queue errors, and show live **KB/s + ETA**.
- **Google & iOS Calendar app, 6 clock faces, battery & portrait fixes (`v2.3.0`)** — added built-in **Calendar** app (`apps/calendar/index.lua`) supporting **Google Calendar** and **Apple iOS / iCloud** private `.ics` feeds (`webcal://` auto-rewrite, RFC 5545 unfolding, `DAILY/WEEKLY/MONTHLY/YEARLY` recurrence, 14-day agenda, `All | Google | iOS` filter, NVS cache, step-by-step on-device setup guides) plus masked `/files/api/calendar` web setup card; raised Lua HTTP response cap to `1 MB`; added **3 new clock faces** (**Flip** split-flap tiles, **Words** typographic word clock + 4 minute dots, **Dial** 60-tick Bauhaus dial with digital pill) for **6 total** with a `‹ Prev | Style | Next ›` selector and **6-language translations** (`517` disjoint CJK glyphs); fixed **portrait mode cutoff** on *Settings → Wireless* Row 4 with a clean 2×2 grid (`222 px` buttons); defaulted **Auto Deep Sleep ON** (Power Save already ON); further **battery optimizations** (`3 min` idle / `25 s` timer-wake window, USB-present sleep skip on `GPIO9`, `30 min` Night Mode wake / `15 min` daytime, `10 min` background battery/Wi-Fi intervals, `1 Hz` IMU polling, `esp_wifi_stop()` before sleep).
- **30-minute Voice Notes & README refresh (`v2.2.0`)** — upgraded Voice Notes recording from 30 s to **30 minutes** (`1800 s`) by streaming 16 kHz 16-bit mono PCM WAV to `/notes/_voice_tmp.wav` on **microSD** through a lock-free 256 KB PSRAM ring buffer (flushed SPI2-safely via `audio_loop_step()` in `InkApp::loop()`); automatic **2-minute chunked streaming transcription** (with RFC 4648 carry-over base64 encoder, 480 KB SD staging buffer, and `PsString` transcript storage) + single-call summary for **OpenAI**, **Gemini** (`gemini_summarize_` added), and **Claude**; **2 min PSRAM fallback** when no SD card is inserted; O(1) rename for `.wav` backups; throttled e-paper refreshes (every 5 s) during recording; live chunk progress (`Transcribing part X/Y…`) and NVS-safe transcript overflow to SD in `apps/notes/index.lua`; added direct Web Flasher link to GitHub repo description, removed legacy Inkotope screenshots (`docs/screenshots/`), kept the Parchment OS logo header, and set `fetch-depth: 0` in `.github/workflows/build.yml` so `manifest.json` reports the latest tag.
- **Battery & Power telemetry screen (`v2.1.0`) & verified release binaries** — added **Page 20: Battery & Power** (*Settings → Wireless → Battery ›*) reading real hardware telemetry from the **BQ27220** fuel gauge (`0x55`: SOC `0x2C`, voltage `0x08`, signed current `0x0C` scaled `/10` for the Sticky's `100 mOhm` R46 shunt, temperature `0x06`) plus USB power detection (`GPIO9`), showing live draw (`mA` / `mW`), smoothed average draw, **estimated runtime remaining** (or time to full while charging) against the `750 mAh` cell, voltage, temp, and CPU/Wi-Fi mode — translated in all **6 languages**; exposed diagnostic Home Assistant sensors (`Battery Voltage`, `Battery Current`, `Battery Power`, `Battery Est. Runtime`); hardened `.github/workflows/build.yml` so every `v*` release verifies non-empty `parchment-os.factory.bin` and `parchment-os.ota.bin`, generates `SHA256SUMS.txt`, and sets `fail_on_unmatched_files: true`.
- **6-language localization (`en`, `es`, `fr`, `de`, `ja`, `zh`) (`99e58d6`)** — added `components/inkapp/inkapp_i18n.h` translating the Clock, Night Mode, Quick Bar, Main Menu, Timer/Pomodoro/Alarm, Apps, Files, all 3 Settings tabs, all 8 Guide sections, and Bluetooth Devices into English, Spanish, French, German, Japanese, and Simplified Chinese; added a tactile native-name **Language Picker** as **Step 1 of 5 in Initial Setup** (`apps/dashboard/index.lua`, also translated core dashboard labels) and **Page 19** (*Settings → General → Language ›*), synced via `ui_lang` + NVS `prefs["lang"]`; added strictly disjoint subsetted `fonts/parchment_cjk_jp.otf` and `fonts/parchment_cjk_sc.otf` (updated to 516 total CJK/Kana/Fullwidth glyphs) attached via ESPHome `extras:` to the 12 UI fonts; added UTF-8 CJK-aware line wrapping in Guide and locale-aware date formatting (`YYYY年M月D日`, `D. Month YYYY`, `D Month YYYY`, `Month D, YYYY`).
- **Rebrand to Parchment OS (`v2.0.0`)** — renamed project, YAML (`parchment-os.yaml`), mDNS hostname (`parchment-os.local`), setup AP (`Parchment-Setup`), BLE OTA name (`Parchment-OTA` while keeping `Inkotope-OTA` compatibility in `ble-ota.html` for cable-free upgrades), firmware artifacts, and web UI; generated a new high-contrast monochrome 4:1 e-ink splash/wordmark (`assets/Parchment_OS.jpg`); overhauled `README.md` with badges and upstream comparison; added `CONTRIBUTING.md` and GitHub issue templates (including SSD2677 panel reports). Full NVS compatibility preserved.
- **Wi-Fi HT20/RF tuning & Voice AI Wi-Fi guard (`bb074b1`)** — forced `WIFI_BW_HT20` (~+3 dB effective SNR vs HT40 on 2.4 GHz), kept `802.11b/g/n` enabled for long-range fallback, increased STA inactive timeout to `12 s`, registered `WIFI_EVENT_STA_START` / `WIFI_EVENT_STA_CONNECTED` handlers to apply RF settings pre-connect and re-apply PS/inactive/`20 dBm` TX power on connect (logging actual `bw`, `tx_max`, `ch`, `rssi`, and `ps`), avoided resetting bandwidth/protocol during runtime Power Save toggles, and added an explicit Wi-Fi check + 6 s reconnect wait in Voice Notes AI uploads with clear error messages; expanded Hardware RF guidance.
- **Remove `10,000` app, expand Help/Guide & harden Gemini voice transcription (`4efbbfd`)** — removed `apps/10000` and unused MDI glyph; expanded built-in OS Guide to **8 sections** explaining every Settings tab plus `‹ Prev` / `Next ›`; hardened Gemini audio transcription (`inlineData`/`mimeType`, `thinkingLevel: "MINIMAL"` for `gemini-helium*`, `4 KB` buffers, `EAGAIN` retries, `90 s` timeout, retry on HTTP `429`/`503`, `16 KB` AI stack, detailed error messages).
- **Deep CPU & battery optimization (`45a0f7a`)** — `80 MHz` idle CPU with refcounted `240 MHz` boost, default `power_save_mode: light` (`WIFI_PS_MIN_MODEM`), LSM6DS3TR-C IMU low-power & power-down, event-driven `ink_ble_ota` & `ha_worker` tasks, throttled `ha_loop()`, reduced NVS/RSSI polling, SD rail shutdown in deep sleep, integer/float RMS & nibble-LUT CRC32.
- **BLE OTA crash & Settings alignment fix (`add2496`)** — fixed `Settings → Wireless` BLE OTA status card alignment; moved `esp_ota_*` flash writes into a dedicated 8 KB FreeRTOS task fed by a 512 KB PSRAM ring buffer with `OTA_WITH_SEQUENTIAL_WRITES`; hardened `docs/ble-ota.html`.
- **Battery-saving suite & branding cleanup (`902e55e`, `1cf5205`)** — added **Night Mode Wi-Fi Off**, **Auto Deep Sleep**, and **Sleep Now**; removed idle clock cover polling and third-party music service branding.
- **AI model refresh (`170dec2`)** — updated defaults to `gemini-helium`, `gpt-5.6-luna` / `gpt-transcribe`, and `claude-sonnet-5-6`; added model dropdown datalists on `/files`; added Erase vs. Keep flashing guidance.
- **Wireless, BLE OTA, Settings & Voice Notes (`ec69b3d`)** — added Bluedroid BLE OTA, uniform 3×5 Settings UI, PDM Voice Notes (OpenAI/Gemini/Claude), and Wi-Fi RSSI/Power Save controls.
- **Clock & timezone (`2d165b6`)** — fixed SNTP timezone handling with runtime selector and 12h/24h toggle.
- **English conversion & auto-rotation (`c3862db`)** — converted codebase and UI to English only and improved accelerometer smoothing/hysteresis auto-rotation.

> **Maintainer note:** Update `README.md` (including **Recent Changes**) with every update pushed to GitHub.

## Credits & License

Parchment OS is released under the [MIT License](LICENSE).

- Evolved from **[Inkotope](https://github.com/atomlabor/inkotope)** by **Atomlabor** (`atomlabor.de`) — MIT License.
- Third-party libraries and fonts are listed in [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).

If Parchment OS is useful on your reTerminal Sticky, consider giving the repo a **star** ⭐ or sharing a build/setup photo in Issues!
