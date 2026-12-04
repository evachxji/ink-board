#!/usr/bin/env python3
from pathlib import Path

source = (Path(__file__).resolve().parents[1] / "main" / "main.cpp").read_text(encoding="utf-8")
key_task = source[source.index("void key_task(void *)"):source.index("void start_key_task()")]
assert "if (event == KeyEvent::kShortPress)" not in key_task
assert "kKeyEventBit" not in source
assert "panel::toggle_right_mode(data);" not in source
long_start = source.index("if (key_event == KeyEvent::kLongPress)")
automatic_start = source.index("if (now - last_fetch >= 300)")
long_branch = source[long_start:automatic_start]
automatic_branch = source[automatic_start:]

assert "panel::clear_network_data(data);" not in long_branch
assert "data.weather_valid = false;" not in long_branch
assert "panel_network::fetch_panel_data" in long_branch

assert "panel::clear_network_data(data);" not in automatic_branch
print("KEY ignores short presses and long press refreshes without clearing old values")

# Completing portal configuration can happen after the initial 20 s Wi-Fi wait.
# The subsequent offline -> online transition must force every network service.
panel_loop = source[source.index("void panel_task(void *)"):source.index('extern "C" void app_main')]
assert "panel::clear_network_data(data);" not in panel_loop, "Wi-Fi loss must retain the last successful values"
network = (Path(__file__).resolve().parents[1] / "main" / "network.cpp").read_text(encoding="utf-8")
fetch_panel = network[network.index("bool fetch_panel_data("):network.index("}  // namespace panel_network")]
for invalidation in (
    "panel::clear_network_data(data);",
    "data.weather_valid = false;",
    "data.gold_valid = false;",
    "data.breadth_valid = false;",
    "data.indices_valid[i] = false;",
):
    assert invalidation not in fetch_panel, f"Refresh must not invalidate old data before requesting: {invalidation}"
print("Failed refresh and Wi-Fi loss preserve previous network values")

# Sina returns all four quotes in one request and requires this Referer.
request_json = network[network.index("bool request_json("):network.index("namespace {", network.index("bool request_json("))]
assert 'esp_http_client_set_header(client, "Referer", "https://finance.sina.com.cn/");' in request_json
assert 'fetch_json(FetchRegion::kMarket, "Market", MARKET_API_URL);' in fetch_panel
assert 'Authorization' not in request_json
assert 'market_secids' not in fetch_panel
print("Market combined Sina endpoint source contract passed")
# Quote requests must not overlap the weather/calendar TLS workers.
assert 'const bool market_due = !weather_only && (force_all || trading_session_now());' in fetch_panel
assert '!market_due && parallel_fetch_available(' in fetch_panel
assert 'third_fetch_available' not in fetch_panel
print("Market serial-fetch source contract passed")
reconnect_check = "if (panel_network::wifi_connected() && !wifi_was_connected)"
assert reconnect_check in panel_loop, "Wi-Fi reconnection must trigger an immediate full refresh"
reconnect_start = panel_loop.index(reconnect_check)
periodic_start = panel_loop.index("if (now - last_fetch >= 300)")
assert reconnect_start < periodic_start
reconnect_branch = panel_loop[reconnect_start:periodic_start]
assert "fetch_panel_data(data, on_fetch_region, nullptr, true, false)" in reconnect_branch
assert "last_fetch = esp_timer_get_time() / 1000000;" in reconnect_branch
assert "wifi_was_connected = true;" in reconnect_branch
print("Wi-Fi provisioning reconnect full-refresh source contract passed")

# BOOT uses a 5 s long press for provisioning and a short press for AI mode.
board = (Path(__file__).resolve().parents[1] / "main" / "xiaozhi_board.cpp").read_text(encoding="utf-8")
assert "boot_debounce.update" in source
assert "gpio_get_level(GPIO_NUM_0)" in source
assert "boot_polling_active" in source
key_task = source[source.index("void key_task(void *)"):source.index("void start_key_task()")]
boot_gpio_config = "(1ULL << GPIO_NUM_18) | (1ULL << GPIO_NUM_0)"
assert boot_gpio_config in key_task, "Polling must explicitly configure BOOT and KEY as pulled-up inputs"
boot_long_check = "if (boot_event == KeyEvent::kLongPress)"
assert boot_long_check in key_task, "BOOT long press must enter Wi-Fi configuration mode"
assert "KeyDebounce boot_debounce(kBootLongPressMs);" in key_task
boot_long_start = key_task.index(boot_long_check)
boot_short_start = key_task.index("if (boot_event == KeyEvent::kShortPress)")
assert boot_long_start < boot_short_start
boot_long_branch = key_task[boot_long_start:boot_short_start]
assert "EnterWifiConfigMode();" in boot_long_branch
assert "ToggleLowPowerMode()" in key_task
assert "EnterWifiConfigMode" not in board, "Starting-state BOOT click must no longer enter provisioning"
sleep_guard = "else if (app.CanPanelSleep() && app.GetDeviceState() != kDeviceStateWifiConfiguring)"
assert sleep_guard in panel_loop, "Wi-Fi configuration AP must not enter panel light sleep"
print("BOOT 5-second provisioning and short-toggle source contract passed")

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

# The boss variant has no Kimi quota code or configuration entry points.
for relative in (
    "main/main.cpp", "main/network.cpp", "main/network.h",
    "main/panel_data.cpp", "main/panel_data.h",
    "main/provider_json.cpp", "main/provider_json.h",
    "main/dashboard.cpp", "config.example.h",
    "README.md", "AGENTS.md", "docs/data-sources.md",
):
    content = (Path(__file__).resolve().parents[1] / relative).read_text(encoding="utf-8")
    assert "kimi" not in content.lower(), f"Kimi quota residue in {relative}"
utils = (Path(__file__).resolve().parents[1] / "main" / "panel_utils.h").read_text(encoding="utf-8")
assert "format_quota_caption" not in utils
print("Kimi quota removal source contract passed")
