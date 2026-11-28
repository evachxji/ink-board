# Xiaozhi integration design

## Source and scope

Port the proven local `D:\Document\code-ai\xiaozhi-esp32` source at commit
`88115fa3f9fe3e2193470b3888fe5f6228b2bdf8`. Keep the existing 400x300 1-bit
dashboard, its data sources and its GPIO18 refresh behavior. Do not port the
reference weather/music UI, persistent assistant icon or LVGL chat screen.

## Architecture

- Import the Xiaozhi application, audio, protocol, display-base and assets code
  as an ESP-IDF component, including its MIT license.
- Add a small board adapter using the proven ES8311/ES7210 pins and
  `BoxAudioCodec`: MCLK16, BCLK9, WS45, DIN10, DOUT8, PA46, shared I2C 13/14.
- Run the existing panel scheduler in its own task and run `Application::Run()`
  in `app_main`. Share the I2C bus between the audio codecs and SHTC3.
- Replace direct Wi-Fi initialization in `network.cpp` with `WifiManager` from
  `78/esp-wifi-connect`. Saved NVS credentials are used first; missing or failed
  credentials open `Xiaozhi-xxxx` and `http://192.168.4.1`.
- Keep one 8 MiB factory application partition. Add a 6 MiB assets partition at
  `0x810000` and flash the generated wake-word/assets image.

## Display and controls

- `PanelData` owns a bounded UTF-8 user message and assistant message plus a
  visibility flag. Connecting/listening/speaking shows the bottom bar; idle and
  `ClearChatMessages()` hide it. Empty incremental messages do not clear it.
- The bar overlays only y=216..299 while active. It has two clipped, pixel-width
  bounded lines labelled `我` and `小智`. No assistant emotion or icon is drawn.
- STT `user` messages update the first line and TTS `assistant` sentence starts
  update the second. System status/activation messages use the second line.
- Extend only the 16 px Chinese font with GB2312 glyphs and use ordered glyph
  lookup. Other dashboard fonts and pixels remain unchanged while chat is hidden.
- GPIO0 BOOT keeps the reference behavior: provisioning while starting,
  `ToggleChatState()` otherwise, including `AbortSpeaking(kAbortReasonNone)` in
  speaking state and channel close in listening state. GPIO18 remains refresh.

## Verification

1. Host tests first prove hidden-by-default chat, STT/TTS updates, clipping,
   arbitrary Chinese glyphs and unchanged hidden-dashboard pixels.
2. Generate the host preview and inspect it at 3x nearest-neighbor scale.
3. Build with ESP-IDF 5.5.6 and resolve all compile/link/partition errors.
4. Flash application, partition table, bootloader and assets; inspect hashes and
   boot logs. Test AP provisioning, activation, wake word, STT/TTS, BOOT abort,
   and ordinary dashboard refresh separately. Any unexecuted check is reported
   as unverified.
