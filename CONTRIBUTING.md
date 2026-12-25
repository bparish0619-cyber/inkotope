# Contributing to Parchment OS

Thanks for your interest in **Parchment OS**! Whether you're testing on newer hardware, building a Lua app, tuning battery life, or tightening up documentation, contributions are very welcome.

## Ways to Help

- **Report SSD2677 panel compatibility:** Newer Seeed Studio reTerminal Sticky units ship with the SSD2677 display controller. Use the *SSD2677 Panel Report* issue template to share whether it boots, refreshes, and rotates cleanly.
- **Share Lua apps:** Apps live in `apps/<name>/index.lua` (see `components/inkapp/prelude.lua` for the API). Feel free to open a PR or link your app in an issue.
- **Report bugs or rough edges:** Include your firmware version (shown in the Web Installer / `manifest.json`), hardware panel revision if known, and serial logs if available.
- **Improve docs & guides:** Clear setup notes, Home Assistant `dashboard.json` examples, and battery measurements from real units help everyone.

## Pull Request Guidelines

1. **Keep everything in English** — code, comments, UI text, and documentation.
2. **Update `README.md`** (including the **Recent Changes** section) when changing user-facing features or behavior.
3. **Never commit secrets or personal data** — API keys, Wi-Fi passwords, Home Assistant tokens, and personal `dashboard.json` files belong strictly on-device in NVS or ignored locally.
4. **Preserve NVS & BLE OTA compatibility** — avoid renaming existing NVS namespaces/keys or changing BLE OTA GATT service UUIDs unless absolutely necessary, so users can upgrade without losing data.
5. **Attribution:** Parchment OS builds on [Inkotope](https://github.com/atomlabor/inkotope) by Atomlabor under the MIT License; please keep existing license and credit notices intact.

## Local Development

Requires ESPHome 2026.11 or newer:

```sh
esphome compile parchment-os.yaml
esphome upload parchment-os.yaml
```

PRs automatically run the GitHub Actions firmware build check (`build.yml`).
