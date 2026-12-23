# Inkotope

![Inkotope on the reTerminal Sticky](assets/Inkotope_OS.jpg)

**Inkotope** is an open firmware for the **Seeed Studio reTerminal Sticky** (ESP32-S3, 800×480 e-paper, touch, three buttons, PDM microphone).
It is built with [ESPHome](https://esphome.io) and adds a **Lua 5.4 app runtime**, so apps can be added or updated from
the SD card without reflashing. Originally created by Atomlabor; this fork is maintained in English with additional wireless,
clock, UI, and voice-note features.

## Features

- **Clock home screen** – classic, minimal or analog, optional logo, night mode, **12-hour / 24-hour** toggle, and runtime **time zone** selector (`PT`, `MT`, `CT`, `ET`, `AZ`, `AK`, `HI`, `UTC`, `CET`). A note or the to-do list can be pinned next to the clock.
- **Voice Notes with AI (Notes app)** – record up to 30 s from the Sticky's onboard PDM microphone (`GPIO19`/`GPIO20`, power enable `GPIO38`) and send audio to your choice of **OpenAI**, **Gemini**, or **Claude** for transcription, title, summary, and action items. Optional `.wav` backup to `/notes/` on the SD card.
- **Improved Wi-Fi** – defaults to `power_save_mode: none` and `20 dBm` TX power for lower latency and stronger 2.4 GHz link margin, exposes live RSSI quality labels (`Excellent` / `Good` / `Fair` / `Weak`), includes a **Max Power / Power Save** toggle (in both *Settings → Wireless* and the *Wi-Fi* app), exposes a `Wi-Fi Signal` diagnostic sensor, and temporarily boosts to `WIFI_PS_NONE` during file transfers and AI uploads.
- **Bluetooth LE & Wireless OTA Updates** – supports BLE HID keyboards (US QWERTY, key repeat, throttled 20 s reconnect to reduce 2.4 GHz contention) **and** a built-in **BLE OTA firmware updater** (`Inkotope-OTA`) toggled from *Settings → Wireless*. Flash `.ota.bin` updates straight from Chrome/Edge via the Web Bluetooth page without a USB cable.
- **Unified Settings UI** – consistent **3-tab (`General` | `Clock` | `Wireless`) × 5-row** layout with capped ergonomic button heights, row-uniform font sizing, and hairline dividers in both portrait and landscape orientations.
- **Home Assistant** – dashboard driven by `/dashboard.json` on the SD card (toggles, sensors, blinds, actions, sub-pages),
  Spotify "now playing" with cover, calendar & weather page, departures page. Works on the local network via the ESPHome API
  and, optionally, remotely through your Home Assistant URL with a long-lived access token (stored on the device only).
- **SD card** – EPUB and TXT reader (hyphenation, justification, footnotes, bookmarks, go to %), image viewer and photo frame
  (fit or fill), bookshelf with covers, file manager (rename, move, copy, multi-select).
- **Files & Voice AI via Wi-Fi** – browser manager at `http://inkotope.local/files`: upload, download, view, rename, move, copy,
  automatic photo resizing, a to-do list editor, and the **Voice Notes AI Settings** card for configuring API keys and models.
- **Apps included** – Notes & to-dos (with Voice Notes), calculator, *10,000* dice game (shake the Sticky to roll), Wi-Fi setup, Teletext viewer.
- **More** – improved automatic rotation (accelerometer smoothing, tilt/angle hysteresis, shake suppression, and full e-ink refresh on rotate), timer and Pomodoro, quick-settings bar (Wi-Fi, Bluetooth), battery level.

## Screenshots

<table>
  <tr>
    <td align="center" width="33%"><img src="docs/screenshots/IMG_20261214_100705983_HDR.jpg" alt="Clock home screen with logo" width="260"><br><sub>Clock home screen</sub></td>
    <td align="center" width="33%"><img src="docs/screenshots/IMG_20261214_100710245_HDR.jpg" alt="Main menu with bookshelf" width="260"><br><sub>Menu with bookshelf</sub></td>
    <td align="center" width="33%"><img src="docs/screenshots/IMG_20261214_100716696_HDR.jpg" alt="Home Assistant dashboard" width="260"><br><sub>Home Assistant dashboard</sub></td>
  </tr>
  <tr>
    <td align="center" width="33%"><img src="docs/screenshots/IMG_20261214_100817753.jpg" alt="Spotify now playing with cover" width="260"><br><sub>Spotify – now playing</sub></td>
    <td align="center" width="33%"><img src="docs/screenshots/IMG_20261214_100824017.jpg" alt="App list" width="260"><br><sub>Lua apps</sub></td>
    <td align="center" width="33%"><img src="docs/screenshots/IMG_20261214_100842769_HDR.jpg" alt="Settings screen" width="260"><br><sub>Settings</sub></td>
  </tr>
</table>

## Hardware

- Seeed Studio reTerminal Sticky (ESP32-S3R8, 8 MB octal PSRAM, 32 MB flash, SSD1677 e-paper display controller).
- **Not yet tested** on units with the newer **SSD2677** display controller (Seeed ships these since about November 2026).
- microSD card (FAT32) for books, pictures, optional voice `.wav` backups, apps, and `dashboard.json`.
- **RF note:** The reTerminal Sticky's slim magnetic/glass enclosure places the internal 2.4 GHz antenna close to the battery and magnet, which can attenuate weak Wi-Fi signals. Keeping **Max Power** enabled reduces latency and drops, though physical placement and keeping distance from metal mounts still help.

## Install & Update from the Browser

### First install or update (USB-C)
Open **[bparish0619-cyber.github.io/inkotope](https://bparish0619-cyber.github.io/inkotope/)** in Chrome or Edge, connect the Sticky via USB-C, and click *Install*. The page always serves the latest build from `main`.

**Should you check "Erase device"?**
- **Updating Inkotope:** Leave **Erase device** **unchecked** — preserves your Wi-Fi networks, notes, to-dos, time zone, 12h/24h preference, Home Assistant settings, and saved AI API keys.
- **First install, switching from other firmware, or troubleshooting:** Check **Erase device** to start from clean NVS/flash.

### Wireless update over Bluetooth (BLE OTA)
1. On the Sticky, open **Settings → Wireless** and tap **Start BLE OTA** (it advertises as `Inkotope-OTA`).
2. Open **[bparish0619-cyber.github.io/inkotope/ble-ota.html](https://bparish0619-cyber.github.io/inkotope/ble-ota.html)** in Chrome or Edge (desktop or Android; iOS Safari does not support Web Bluetooth).
3. Connect to `Inkotope-OTA`, click **Fetch Latest Build** (or choose a local `inkotope.ota.bin` — never the factory image), and tap **Start Wireless Update**.
4. The Sticky verifies the CRC32 checksum before committing the new partition and reboots automatically.

### Wireless update over Wi-Fi
Open `http://inkotope.local/` (or `http://<device-ip>/`) and upload `inkotope.ota.bin`.

## Battery Life Tips

Inkotope runs continuously with Wi-Fi connected by default (for instant clock sync, Home Assistant, and `/files`), and `power_save_mode: none` + `20 dBm` TX power prioritize signal reliability. Additional levers to extend battery life:

- **Enable Wi-Fi Power Save** (*Settings → Wireless* or the *Wi-Fi* app): switches to `WIFI_PS_MIN_MODEM` when idle while `/files` uploads/downloads and Voice AI requests still auto-boost to `WIFI_PS_NONE`.
- **Keep Bluetooth off** when not using a BLE keyboard or BLE OTA (off by default).
- **Disable Spotify Cover on Clock** (*Settings → Clock*) when not actively watching media — avoids polling every 15 s on the clock screen.
- **Use Night Mode `Sleep`** (*Settings → Clock*) — reduces unnecessary screen refreshes overnight.
- **Future deep-sleep / low-power options:** lowering idle CPU from 240 MHz to 160 MHz (keeping the 240 MHz boost only inside Lua apps), auto-disabling Wi-Fi during Night Mode, and true RTC-alarm deep sleep between clock ticks can dramatically increase battery life on desk/wall setups at the trade-off of delaying Home Assistant / `/files` reachability.

## Build and flash

Requires ESPHome 2026.11 or newer.

```sh
esphome compile inkotope.yaml
esphome upload inkotope.yaml          # first time via USB-C
```

The GitHub workflow in `.github/workflows/build.yml` compiles the firmware, publishes both `inkotope.bin` (factory, USB installer) and `inkotope.ota.bin` (BLE/Wi-Fi OTA) to GitHub Pages on `main`, and attaches release binaries for every tag `v*`.

## First start

1. The Sticky opens the Wi-Fi access point **Inkotope-Setup**. Connect to it and choose your Wi-Fi network.
2. Follow the setup on the device screen (optional Home Assistant).
3. Set your time zone and 12h/24h preference in **Settings → Clock**.
4. Copy books, pictures, and apps to the SD card — or use `http://inkotope.local/files` in your browser.

## Voice Notes & AI Setup

All API keys and model overrides are stored **strictly on-device in NVS flash** (never in firmware or git). The browser API returns only masked `saved` / `missing` status flags.

**Easiest setup:** Open `http://inkotope.local/files` and scroll to **Voice Notes AI Settings** (you can also enter keys on-device via **Notes → Voice → AI Setup**). The web UI includes dropdown suggestions for current models while still allowing any custom model ID.

| Provider | How it works | Default models (as of Dec 2026) | Other suggested models |
|---|---|---|---|
| **OpenAI** | Transcribes audio via `/v1/audio/transcriptions`, then summarizes via `/v1/chat/completions` (`max_completion_tokens`) | STT: `gpt-transcribe`, Summary: `gpt-5.6-luna` | STT: `gpt-live-transcribe`, `gpt-4o-transcribe`, `whisper-1`<br>Summary: `gpt-5.6-terra`, `gpt-5.6-sol`, `gpt-5.4-mini`, `gpt-5-mini`, `gpt-4o-mini` |
| **Gemini** | Single multimodal audio request to `:generateContent` (skips thinking parts) returning title, summary, action items, and transcript | `gemini-helium` | `gemini-4-hydrogen`, `gemini-4-neon`, `gemini-4-carbon`, `gemini-4-argon`, `gemini-3.5-transcribe` |
| **Claude** | Anthropic's Messages API does **not** accept raw audio/WAV directly. Claude mode transcribes first using your saved **OpenAI** (preferred if both are set) or **Gemini** key, then summarizes via `/v1/messages` (extracts `text` blocks cleanly alongside adaptive thinking). | `claude-sonnet-5-6` | `claude-opus-5-6`, `claude-sonnet-5-5`, `claude-haiku-5-5`, `claude-sonnet-4-5` |

Audio capture runs in PSRAM (16 kHz, 16-bit mono PCM WAV) and HTTPS uploads run on a dedicated background task so the Lua runtime heap stays light.

## Recent Changes

- **AI model refresh & API compatibility** — updated default models to `gemini-helium`, `gpt-5.6-luna` (with `gpt-transcribe` STT), and `claude-sonnet-5-6`; added model dropdown datalists on `/files`; switched OpenAI summaries to `max_completion_tokens: 1024`; updated Gemini and Claude parsers to skip thinking blocks cleanly and raised Claude `max_tokens` to `1536`.
- **Flashing & battery docs** — added clear **Erase device vs. keep data** guidance to both the web installer (`docs/index.html`) and this README, plus a **Battery Life Tips** section.
- **Wireless, BLE OTA, Settings & Voice Notes (`ec69b3d`)** — set Wi-Fi default to `power_save_mode: none` / `20 dBm` with **Max Power / Power Save** toggle, RSSI quality display, and transfer boost; added Bluedroid BLE OTA (`Inkotope-OTA`) + `docs/ble-ota.html`; redesigned Settings into a uniform 3-tab (`General` | `Clock` | `Wireless`) × 5-row layout; added PDM Voice Notes with OpenAI/Gemini/Claude transcription & summary.
- **Clock & timezone (`2d165b6`)** — fixed SNTP timezone handling with runtime selector (`PT/MT/CT/ET/AZ/AK/HI/UTC/CET`) and persistent 12-hour / 24-hour clock format.
- **English conversion & auto-rotation (`c3862db`)** — converted codebase and UI to English only and improved accelerometer smoothing/hysteresis auto-rotation.

> **Maintainer note:** Update `README.md` (including **Recent Changes**) with every update pushed to GitHub.

## Home Assistant dashboard

Copy [`dashboard.example.json`](dashboard.example.json) to the SD card as `/dashboard.json` and adjust the entity IDs.
Special pages:

| Page id | Keys | Shows |
|---|---|---|
| `blinds` | `covers`: up to 3 `{ "entity", "label" }` | blinds with open / stop / close |
| `calendar` | `weather_entity` | calendar and weather |
| `bus` | `stops`: up to 2 `{ "entity", "label" }`, `refresh_service` | departures |

Music playback integration uses `sensor.sticky_music` and `script.sticky_music` (parameter `command`: `previous`, `play_pause`, `next`, `volume_down`, `volume_up`, `player`).

Your personal `dashboard.json` is listed in `.gitignore` and never belongs in the repository.

### Remote access

In the **Wi-Fi** app, choose *HA Remote* and enter your Home Assistant URL and a long-lived access token
(Home Assistant → Profile → Security). Both are stored in the device's flash only, never in the firmware.

## Lua apps

Apps live in `/apps/<name>/index.lua` on the SD card (a ZIP uploaded to `/apps` is installed automatically).
The runtime offers drawing, touch and key input, storage, SD access, Wi-Fi RF status/power mode (`ctx.wifi`), PDM audio recording & AI transcription (`ctx.audio`), HTTP, Home Assistant calls, the on-screen keyboard, the accelerometer (`ctx.motion`, including a `"shake"` key event), and pinning text to the clock (`ctx.clock_pin`).
See `components/inkapp/prelude.lua` for the full API and the bundled apps in `apps/` for examples.

## Security note

The setup access point, BLE OTA service (only advertised while toggled on), and web interface (including firmware upload and `/files/api/ai`) are not password-protected, so anyone on the same network or nearby during BLE OTA can reach them. Use Inkotope on a trusted network, keep BLE OTA off when not updating, or add passwords in `inkotope.yaml` (`wifi: ap: password`, `web_server: auth`).

## License

Inkotope is released under the [MIT License](LICENSE). Third-party components and their licenses are listed in
[THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).
