#!/usr/bin/env python3
from pathlib import Path

source = (Path(__file__).resolve().parents[1] / "main" / "main.cpp").read_text(encoding="utf-8")
short_start = source.index("if (key_event == KeyEvent::kShortPress)")
long_start = source.index("else if (key_event == KeyEvent::kLongPress)")
automatic_start = source.index("if (now - last_fetch >= 300)")
short_branch = source[short_start:long_start]
long_branch = source[long_start:automatic_start]
automatic_branch = source[automatic_start:]

assert "panel::toggle_right_mode(data);" in short_branch
assert "flush_display_regions(kRegionKimi01 | kRegionKimi02);" in short_branch
assert "fetch_panel_data" not in short_branch
assert "panel::clear_network_data(data);" not in short_branch

clear_at = long_branch.index("panel::clear_network_data(data);")
paint_at = long_branch.index("flush_display_regions(kRegionNetwork);")
fetch_at = long_branch.index("panel_network::fetch_panel_data")
assert clear_at < paint_at < fetch_at, "Long press must paint ... before blocking HTTP requests"

assert "panel::clear_network_data(data);" not in automatic_branch
print("KEY short/long and automatic-refresh source contract passed")

# BOOT runtime handling must use the same polling/debounce path that survives light sleep.
board = (Path(__file__).resolve().parents[1] / "main" / "xiaozhi_board.cpp").read_text(encoding="utf-8")
assert "boot_debounce.update" in source
assert "gpio_get_level(GPIO_NUM_0)" in source
assert "boot_polling_active" in source
key_task = source[source.index("void key_task(void *)"):source.index("void start_key_task()")]
assert "ToggleLowPowerMode()" in key_task
normal_boot_callback = board[board.index("boot_button_.OnClick"):board.index("InitializeMemoTools();")]
assert "ToggleLowPowerMode()" not in normal_boot_callback, "ISR and polling must not double-toggle BOOT"
print("BOOT polling and single-toggle source contract passed")

# Stopping music must publish the visible stopped state before waiting for HTTP/decoder teardown.
application = (Path(__file__).resolve().parents[1] / "components" / "xiaozhi" / "application.cc").read_text(encoding="utf-8")
stop_music = application[application.index("void Application::StopMusicPlayback"):application.index("void Application::UpdateMusicLyric")]
request_stop_at = stop_music.index("stop_music_playback_.store(true)")
visible_stop_at = stop_music.index("music_playing_.store(false)", request_stop_at)
wait_at = stop_music.index("while (handle != nullptr)")
assert request_stop_at < visible_stop_at < wait_at, "Music title/date and AI slash must update before potentially slow HTTP teardown"
print("BOOT music-stop immediate UI state source contract passed")

# Audio restart must reuse persistent PSRAM stacks instead of requiring 34 KB internal RAM.
audio = (Path(__file__).resolve().parents[1] / "components" / "xiaozhi" / "audio" / "audio_service.cc").read_text(encoding="utf-8")
audio_start = audio[audio.index("void AudioService::Start()"):audio.index("void AudioService::Stop()")]
assert audio_start.count("xTaskCreateStatic") >= 3
assert "MALLOC_CAP_SPIRAM" in audio_start
assert "xTaskCreate(" not in audio_start
print("Audio restart persistent PSRAM stack source contract passed")
