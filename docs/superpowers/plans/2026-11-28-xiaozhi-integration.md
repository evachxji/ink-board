# Xiaozhi integration implementation plan

> **Worker instruction:** Use test-driven development and execute inline. Do not
> commit or push unless the user explicitly asks.

**Goal:** Add the proven Xiaozhi voice conversation and captive-portal flow to
the existing dashboard without changing its idle appearance.

**Architecture:** A Xiaozhi component owns voice/protocol/provisioning. A small
board/display adapter updates bounded `PanelData` chat fields. The existing panel
task continues to fetch and render dashboard data.

**Stack:** ESP-IDF 5.5.6, C++17, ESP-SR, Opus, WebSocket/MQTT, WifiManager,
existing host C++ tests.

---

### Task 1: Conversation state, renderer and font

**Files:** `main/panel_data.*`, `main/dashboard.cpp`, `main/canvas.cpp`,
`tools/generate_fonts.py`, `tests/host_dashboard_test.cpp`.

- [x] Add failing tests for hidden chat, role updates, idle hiding, long UTF-8
  clipping, and arbitrary Chinese glyph lookup.
- [x] Run `python tests/run_host_tests.py`; confirm the expected failure.
- [x] Add bounded chat helpers and bottom rendering, extend 16 px GB2312
  generation, regenerate fonts, and use ordered glyph lookup.
- [x] Run all host tests and inspect the 3x preview. Compare hidden-chat pixels
  against the pre-change baseline.

### Task 2: Import the proven Xiaozhi core

**Files:** `components/xiaozhi/**`, `scripts/gen_lang.py`,
`scripts/build_default_assets.py`, `main/idf_component.yml`.

- [x] Copy only required application/audio/protocol/display/assets/common-board
  code from the local proven checkout, including its MIT license.
- [x] Register sources/dependencies. Exclude reference `app_main`, unrelated
  boards, and weather/music UI. Add Chinese language/default assets generation.

### Task 3: Board/display adapters and task integration

**Files:** `main/xiaozhi_board.*`, `main/xiaozhi_display.*`, `main/main.cpp`,
`main/shtc3.*`, `main/CMakeLists.txt`.

- [x] Implement `WifiBoard` with `BoxAudioCodec` and exact proven pins.
- [x] Map status/chat/clear methods to host-tested helpers; make `SetEmotion` a
  no-op and protect framebuffer/SPI updates with a mutex.
- [x] Share I2C0 with SHTC3, start the panel task, then initialize/run Xiaozhi.
- [x] Register GPIO0 with starting/ToggleChatState behavior; keep GPIO18 refresh.

### Task 4: Unified NVS Wi-Fi and assets partition

**Files:** `main/network.cpp`, `partitions.csv`, `sdkconfig.defaults`,
`config.example.h`, `README.md`, `docs/data-sources.md`.

- [x] Replace direct STA setup/compile-time SSID with `WifiManager` polling/RSSI;
  retain existing HTTP scheduling.
- [x] Keep factory at 8 MiB, add assets in remaining flash, and match the proven
  AFE, device AEC and hotspot provisioning settings.
- [x] Document AP onboarding and BOOT/KEY behavior without exposing credentials.

### Task 5: Build, flash and hardware acceptance

**Files:** `tools/build_flash.ps1`, `docs/verification-2026-11-28.md`.

- [x] Include imported sources/scripts in fingerprints and generated assets in
  flashing alongside bootloader/table/application.
- [x] Run host tests and `idf.py build`; record exact results.
- [x] Detect the port, flash all images, inspect hashes and boot logs.
- [ ] Separately verify AP, activation, wake/STT/TTS, BOOT abort, KEY refresh,
  dashboard pixels and audio. Mark unperformed checks unverified.
