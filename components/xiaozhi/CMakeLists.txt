set(SOURCES
    "application.cc"
    "assets.cc"
    "device_state_machine.cc"
    "mcp_server.cc"
    "ota.cc"
    "qq_music.cc"
    "settings.cc"
    "system_info.cc"
    "audio/audio_codec.cc"
    "audio/audio_service.cc"
    "audio/codecs/box_audio_codec.cc"
    "audio/processors/audio_debugger.cc"
    "audio/processors/afe_audio_processor.cc"
    "audio/wake_words/afe_wake_word.cc"
    "audio/wake_words/custom_wake_word.cc"
    "protocols/protocol.cc"
    "protocols/mqtt_protocol.cc"
    "protocols/websocket_protocol.cc"
    "display/display.cc"
    "display/lcd_display.cc"
    "display/oled_display.cc"
    "display/emote_display.cc"
    "display/lvgl_display/lvgl_display.cc"
    "display/lvgl_display/emoji_collection.cc"
    "display/lvgl_display/lvgl_theme.cc"
    "display/lvgl_display/lvgl_font.cc"
    "display/lvgl_display/lvgl_image.cc"
    "display/lvgl_display/gif/lvgl_gif.cc"
    "display/lvgl_display/gif/gifdec.c"
    "display/lvgl_display/jpg/image_to_jpeg.cpp"
    "display/lvgl_display/jpg/jpeg_to_image.c"
    "led/single_led.cc"
    "led/circular_strip.cc"
    "led/gpio_led.cc"
    "boards/common/board.cc"
    "boards/common/wifi_board.cc"
    "boards/common/button.cc"
    "boards/common/i2c_device.cc"
    "boards/common/backlight.cc"
)

set(INCLUDE_DIRS
    "."
    "display"
    "display/lvgl_display"
    "display/lvgl_display/jpg"
    "audio"
    "protocols"
    "boards/common"
)

file(GLOB LANG_SOUNDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/locales/zh-CN/*.ogg")
file(GLOB EN_US_SOUNDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/locales/en-US/*.ogg")
foreach(EN_SOUND ${EN_US_SOUNDS})
    get_filename_component(SOUND_NAME ${EN_SOUND} NAME)
    list(FIND LANG_SOUNDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/locales/zh-CN/${SOUND_NAME}" SOUND_INDEX)
    if(SOUND_INDEX EQUAL -1)
        list(APPEND LANG_SOUNDS ${EN_SOUND})
    endif()
endforeach()
file(GLOB COMMON_SOUNDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/common/*.ogg")

idf_component_register(
    SRCS ${SOURCES}
    EMBED_FILES ${LANG_SOUNDS} ${COMMON_SOUNDS}
    INCLUDE_DIRS ${INCLUDE_DIRS}
    WHOLE_ARCHIVE
    REQUIRES
        78__esp-ml307
        78__esp-wifi-connect
        78__xiaozhi-fonts
        espressif__button
        espressif__esp-sr
        espressif__esp_audio_codec
        espressif__esp_audio_effects
        espressif__esp_codec_dev
        espressif__esp_image_effects
        espressif__esp_lvgl_port
        espressif__esp_mmap_assets
        espressif__esp_new_jpeg
        espressif__led_strip
        espressif2022__esp_emote_expression
        espressif2022__image_player
        lvgl__lvgl
        spi_flash
    PRIV_REQUIRES
        esp_pm
        esp_psram
        esp_netif
        esp_driver_gpio
        esp_driver_uart
        esp_driver_spi
        esp_driver_i2c
        esp_driver_i2s
        esp_driver_jpeg
        esp_driver_ppa
        esp_app_format
        app_update
        console
        efuse
        bt
        esp_http_client
        esp_lcd
        json
        esp_adc
        fatfs
        sdmmc
)

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    BOARD_TYPE="ink-board"
    BOARD_NAME="ink-board"
    BUILTIN_TEXT_FONT=font_puhui_basic_14_1
    BUILTIN_ICON_FONT=font_awesome_14_1
)

set(LANG_JSON "${CMAKE_CURRENT_SOURCE_DIR}/assets/locales/zh-CN/language.json")
set(LANG_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/assets/lang_config.h")
add_custom_command(
    OUTPUT ${LANG_HEADER}
    COMMAND python ${PROJECT_DIR}/scripts/gen_lang.py --language zh-CN --output ${LANG_HEADER}
    DEPENDS ${LANG_JSON} ${PROJECT_DIR}/scripts/gen_lang.py
    COMMENT "Generating zh-CN language config"
)
add_custom_target(lang_header ALL DEPENDS ${LANG_HEADER})
add_dependencies(${COMPONENT_LIB} lang_header)

idf_build_get_property(BUILD_COMPONENTS BUILD_COMPONENTS)
foreach(COMPONENT ${BUILD_COMPONENTS})
    if(COMPONENT MATCHES "espressif__esp-sr")
        idf_component_get_property(ESP_SR_COMPONENT_PATH ${COMPONENT} COMPONENT_DIR)
    elseif(COMPONENT MATCHES "xiaozhi-fonts")
        idf_component_get_property(XIAOZHI_FONTS_PATH ${COMPONENT} COMPONENT_DIR)
    endif()
endforeach()

set(GENERATED_ASSETS_BIN "${CMAKE_BINARY_DIR}/generated_assets.bin")
add_custom_command(
    OUTPUT ${GENERATED_ASSETS_BIN}
    COMMAND python ${PROJECT_DIR}/scripts/build_default_assets.py
        --sdkconfig ${SDKCONFIG}
        --output ${GENERATED_ASSETS_BIN}
        --esp_sr_model_path ${ESP_SR_COMPONENT_PATH}/model
        --xiaozhi_fonts_path ${XIAOZHI_FONTS_PATH}
    DEPENDS ${SDKCONFIG} ${PROJECT_DIR}/scripts/build_default_assets.py
    COMMENT "Building Xiaozhi wake-word assets"
    VERBATIM
)
add_custom_target(generated_default_assets ALL DEPENDS ${GENERATED_ASSETS_BIN})
esptool_py_flash_to_partition(flash "assets" "${GENERATED_ASSETS_BIN}")
