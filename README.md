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
  <a href="#install--update">Install</a> ·
  <a href="#features">Features</a> ·
  <a href="#voice-notes--ai-setup">Voice AI</a> ·
  <a href="#multi-calendar-setup">Calendars</a> ·
  <a href="#battery-life">Battery</a> ·
  <a href="#home-assistant-dashboard">Home Assistant</a> ·
  <a href="https://github.com/bparish0619-cyber/parchment-os/releases">Releases</a>
</p>

---

**Parchment OS** turns the **Seeed Studio reTerminal Sticky** (ESP32-S3, 800×480 e-paper, touch, 3 buttons, PDM microphone, microSD) into a low-power magnetic desk/fridge companion — with **AI voice notes** (OpenAI, Gemini, or Claude), **multi-calendar sync**, **Home Assistant dashboards**, an **EPUB/TXT reader**, a **Lua 5.4 app runtime**, and **wireless Web Bluetooth OTA updates**.

> Built with [ESPHome](https://esphome.io) and evolved from **[Inkotope](https://github.com/atomlabor/inkotope)** by Atomlabor (MIT License).

## Install & Update

### USB-C Web Installer
Open **[bparish0619-cyber.github.io/parchment-os](https://bparish0619-cyber.github.io/parchment-os/)** in Chrome or Edge, connect the Sticky via USB-C, and click **Install**.

- **Updating:** leave **Erase device** **unchecked** to keep your Wi-Fi networks, notes, calendars, time zone, Home Assistant settings, and API keys.
- **First install or troubleshooting:** check **Erase device** for a clean flash.

### Bluetooth OTA (Wireless)
1. On the Sticky, open **Settings → Wireless** and tap **Start BLE OTA** (`Parchment-OTA`).
2. Open **[bparish0619-cyber.github.io/parchment-os/ble-ota.html](https://bparish0619-cyber.github.io/parchment-os/ble-ota.html)** in Chrome or Edge (desktop or Android; iOS Safari does not support Web Bluetooth).
3. Click **Connect to Sticky**, click **Fetch Latest Build** (shows the version and build timestamp) or select a local `parchment-os.ota.bin` — never the factory image — and start the update.

### Wi-Fi OTA (Wireless)
Open `http://parchment-os.local/` (or `http://<device-ip>/`) and upload `parchment-os.ota.bin`.

## Features

- **6 languages** — English, Español, Français, Deutsch, 日本語, and 中文 (with subsetted CJK fonts), selectable in **Initial Setup** or **Settings → General → Language**.
- **6 clock faces & 18 time zones** — Classic, Minimal, Analog, Flip, Words, and Dial with a visual **Clock Design Picker**, **18-zone World Time Zone Picker** (including DST & Southern Hemisphere zones), **12h / 24h** toggle, night mode, and pinnable notes/to-dos.
- **Multi-Calendar app** — syncs up to **10 named calendars** (Google, iOS/iCloud, or subscribed `webcal://`, `webcals://`, and `.ics` feeds) into one chronological 14-day agenda with provider badges, a full-screen **Filter Picker**, large touch-friendly controls, swipe paging, and offline NVS cache.
- **Voice Notes with AI** — records up to **30 min** to microSD (2 min PSRAM fallback) and transcribes/summarizes in 2-minute chunks via **OpenAI**, **Gemini**, or **Claude**.
- **Unified Settings UI** — consistent **3-tab (`General` | `Clock` | `Wireless`) × 5-row** layout across portrait and landscape, plus an **8-section built-in Guide** and **Battery & Power** telemetry screen (BQ27220).
- **Tuned Wi-Fi & Bluetooth LE** — `HT20` 2.4 GHz RF tuning, `20 dBm` max TX, `11b/g/n` fallback, **Power Save / Max Power** toggle, BLE HID keyboard support, and fast **Web Bluetooth OTA** (`Parchment-OTA`).
- **Home Assistant & SD Card** — `/dashboard.json` dashboard, media player, EPUB/TXT reader, photo viewer/frame, bookshelf, and file manager.
- **Browser Manager** — upload files, resize photos, edit to-dos, configure AI keys (`/files`), and manage all calendars (`/calendar`).
- **Built-in Apps (alphabetical)** — Calculator, Calendar, Dashboard, Notes & To-Do, SD Card, Teletext, Wi-Fi setup.
- **Essentials** — smoothed auto-rotation with hysteresis, Timer & Pomodoro, quick-settings bar, and QR setup pages.

## First Start

1. Connect to the **Parchment-Setup** Wi-Fi AP and choose your network.
2. Complete the on-screen setup wizard (language, Standalone or Home Assistant).
3. Pick your clock style, time zone, and 12h/24h format in **Settings → Clock**.
4. Open `http://parchment-os.local/files` to upload books, photos, apps, or `dashboard.json` — or `http://parchment-os.local/calendar` to add calendars.

## Multi-Calendar Setup

Scan the QR code under **Menu → Files → Calendar QR ›** on the Sticky (or open `http://<device-ip>/calendar` / `http://parchment-os.local/calendar` on your phone) to add up to **10 named feeds**:

- **Google Calendar:** `calendar.google.com` → Settings → pick a calendar → *Integrate calendar* → copy the **Secret** (or **Public** for subscribed) **iCal** address.
- **iPhone / iPad (iCloud & Subscribed):** *Calendar → Calendars → (i)* → enable **Public Calendar** → *Share Link → Copy*, or copy the **Subscription URL** (`webcal://` / `webcals://`). On Mac: right-click → *Get Info*. *(Read-only Exchange/school feeds may hide their URL on iOS.)*
- **Other `.ics` feeds:** Outlook (*Publish a calendar*), sports, school, holidays, Airbnb, Nextcloud, and Radicale all work directly.

All URLs stay strictly in device flash (NVS) and are never sent back to the browser.

## Voice Notes & AI Setup

Configure keys at `http://parchment-os.local/files` (**Voice Notes AI Settings**) or on-device in **Notes → Voice → AI Setup**. Keys are stored strictly in NVS flash and never returned to the browser.

| Provider | Default models | Notes |
|---|---|---|
| **OpenAI** | STT: `gpt-transcribe`, Summary: `gpt-5.6-luna` | Supports `gpt-live-transcribe`, `gpt-4o-transcribe`, `whisper-1`, `gpt-5.6-terra/sol`, `gpt-5.4-mini`, `gpt-4o-mini`. |
| **Gemini** | `gemini-helium` | Single multimodal audio request; also supports `gemini-4-hydrogen/neon/carbon/argon`, `gemini-3.5-transcribe`. |
| **Claude** | `claude-sonnet-5-6` | Transcribes using your OpenAI or Gemini key first, then summarizes via `/v1/messages` (`opus-5-6`, `sonnet-5-5`, `haiku-5-5`). |

## Battery Life

The Sticky runs on a **750 mAh** LiPo. **Wi-Fi Power Save** and **Auto Deep Sleep** both default **ON**:

- **80 MHz idle CPU**, boosted to `240 MHz` only while a Lua app, AI upload, or BLE OTA is actually working.
- **Wi-Fi Modem Sleep (`WIFI_PS_MIN_MODEM`)** with automatic `WIFI_PS_NONE` boost during transfers.
- **Auto Deep Sleep** on battery after about 1 min idle on the clock, 2 min on other pages, and 5 min in the SD card reader. It is skipped on USB-C power, while a timer, Pomodoro, recording, transfer, or update is running, and right before an alarm.
- **Waking up:** press **OK / Up / Down**. The first press only wakes the Sticky, unlocks touch, and reopens the app you were using. Touch cannot wake it because the touch panel is powered off.
- **Clock refresh while asleep:** every 30 min by day and 60 min in Night Mode, with Wi-Fi off except for one time sync a day. The footer shows how old the displayed time is.
- **Backup wake timer:** always set, including after **Sleep Now** (8 h) and at 5 % battery or less (12 h).
- **Alarms** wake the Sticky and beep for up to 2 min.
- **Low-power IMU** (`~3 µA` power-down when disabled/sleeping), **Night Mode Wi-Fi Off**, **Sleep Now**, and **Bluetooth off by default**.

## Hardware

- **Seeed Studio reTerminal Sticky** (ESP32-S3R8, 8 MB PSRAM, 32 MB flash, SSD1677 e-paper, 750 mAh LiPo) + **FAT32 microSD**.
- **SSD2677 panels:** Not yet verified on newer SSD2677 controllers — please file an [SSD2677 compatibility report](.github/ISSUE_TEMPLATE/ssd2677_report.yml) if you have one.
- **Wi-Fi RF tip:** Metal/fridge mounting can detune the internal 2.4 GHz antenna by 6–15 dB. Use a **20 MHz** channel (`1`, `6`, or `11`), add a thin non-metal spacer on steel, keep BLE off when unused, and try **Max Power** (*Settings → Wireless*) on weak links.

## Home Assistant Dashboard

Copy [`dashboard.example.json`](dashboard.example.json) to `/dashboard.json` on the SD card and adjust entity IDs:

| Page id | Keys | Shows |
|---|---|---|
| `blinds` | `covers`: up to 3 `{ "entity", "label" }` | blinds with open / stop / close |
| `calendar` | `weather_entity` | calendar and weather |
| `bus` | `stops`: up to 2 `{ "entity", "label" }`, `refresh_service` | departures |

Music uses `sensor.sticky_music` and `script.sticky_music` (`previous`, `play_pause`, `next`, `volume_down`, `volume_up`, `player`). Remote access tokens can be entered in the **Wi-Fi** app → *HA Remote*.

## Lua Apps

Place apps in `/apps/<name>/index.lua` on the SD card (ZIPs uploaded to `/apps` install automatically). See [`components/inkapp/prelude.lua`](components/inkapp/prelude.lua) and `apps/` for API details and examples.

## Build from Source

Requires ESPHome 2026.11 or newer:

```sh
esphome compile parchment-os.yaml
esphome upload parchment-os.yaml
```

GitHub Actions (`.github/workflows/build.yml`) builds `parchment-os.factory.bin` and `parchment-os.ota.bin`, publishes the web installer + BLE OTA updater to GitHub Pages on `main`, and attaches release binaries and `SHA256SUMS.txt` on every `v*` tag.

## Security Note

The setup AP (`Parchment-Setup`), BLE OTA service (`Parchment-OTA`, active only while toggled on), and web interface are unauthenticated. Use on a trusted network, keep BLE OTA off when unused, or add credentials in `parchment-os.yaml`.

## Changelog

Change notes and version history live on the **[GitHub Releases](https://github.com/bparish0619-cyber/parchment-os/releases)** page.

## Credits & License

Parchment OS is licensed under the [MIT License](LICENSE).

- Evolved from **[Inkotope](https://github.com/atomlabor/inkotope)** by **Atomlabor** (`atomlabor.de`) — MIT License.
- Third-party libraries and fonts: [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).

If Parchment OS is useful on your reTerminal Sticky, consider giving the repo a **star** or opening a [feature/bug issue](https://github.com/bparish0619-cyber/parchment-os/issues)!
