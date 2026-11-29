#include "xiaozhi_board.h"

#include "application.h"
#include "codecs/box_audio_codec.h"
#include "button.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "mcp_server.h"
#include "wifi_board.h"
#include "xiaozhi_display.h"
#include "xiaozhi_ui.h"

namespace {

class InkBoard : public WifiBoard {
public:
    InkBoard() : boot_button_(GPIO_NUM_0) {
        i2c_master_bus_config_t config = {};
        config.i2c_port = I2C_NUM_0;
        config.sda_io_num = GPIO_NUM_13;
        config.scl_io_num = GPIO_NUM_14;
        config.clk_source = I2C_CLK_SRC_DEFAULT;
        config.glitch_ignore_cnt = 7;
        config.flags.enable_internal_pullup = 1;
        ESP_ERROR_CHECK(i2c_new_master_bus(&config, &i2c_bus_));
        shared_i2c_bus_ = i2c_bus_;

        boot_button_.OnClick([this]() {
            auto &app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateStarting) {
                EnterWifiConfigMode();
                return;
            }
            // 运行状态下的 AI 开关由 key_task 轮询处理，保证 light sleep 后仍可恢复。
        });
        InitializeMemoTools();
    }

    AudioCodec *GetAudioCodec() override {
        static BoxAudioCodec codec(
            i2c_bus_, 24000, 24000,
            GPIO_NUM_16, GPIO_NUM_9, GPIO_NUM_45, GPIO_NUM_8, GPIO_NUM_10,
            GPIO_NUM_46, ES8311_CODEC_DEFAULT_ADDR, ES7210_CODEC_DEFAULT_ADDR, true);
        return &codec;
    }

    Display *GetDisplay() override {
        return &display_;
    }

    static i2c_master_bus_handle_t shared_bus() {
        return shared_i2c_bus_;
    }

private:
    void InitializeMemoTools() {
        auto &mcp = McpServer::GetInstance();
        mcp.AddTool("self.memo.add",
            "Add a memo / reminder / todo item, persist it on this device and display it on the right panel.\n"
            "Use for: '提醒我下午3点开会', '记住买牛奶', '待办写周报'.\n"
            "Args: content (short text); time (strict HH:MM 24-hour, empty = display only, no alarm);\n"
            "date (strict YYYY-MM-DD, empty = today, or tomorrow if that time has passed).\n"
            "With time set, the device rings and shows a notification at that time (alarm clock).\n"
            "Convert relative times before calling; call self.memo.now first if you need today's date.",
            PropertyList({
                Property("content", kPropertyTypeString),
                Property("time", kPropertyTypeString, std::string("")),
                Property("date", kPropertyTypeString, std::string(""))
            }),
            [](const PropertyList &properties) -> ReturnValue {
                return xiaozhi_ui_memo_add(properties["content"].value<std::string>(),
                                           properties["time"].value<std::string>(),
                                           properties["date"].value<std::string>());
            });
        mcp.AddTool("self.memo.now",
            "Get the device current local date and time. Call before computing relative dates like 'tomorrow'.",
            PropertyList(),
            [](const PropertyList &) -> ReturnValue {
                return xiaozhi_ui_memo_now();
            });
        mcp.AddTool("self.memo.list",
            "List all memos / reminders / todos on the device and show them on the right panel.",
            PropertyList(),
            [](const PropertyList &) -> ReturnValue {
                return xiaozhi_ui_memo_list();
            });
        mcp.AddTool("self.memo.done",
            "Mark a memo as done and remove it. Args: index (1-based). Call self.memo.list first if unsure.",
            PropertyList({Property("index", kPropertyTypeInteger, 1, 10)}),
            [](const PropertyList &properties) -> ReturnValue {
                return xiaozhi_ui_memo_done(properties["index"].value<int>());
            });
        mcp.AddTool("self.memo.clear",
            "Clear ALL memos / reminders / todos from this device and the right panel.",
            PropertyList(),
            [](const PropertyList &) -> ReturnValue {
                return xiaozhi_ui_memo_clear();
            });
    }

    i2c_master_bus_handle_t i2c_bus_ = nullptr;
    Button boot_button_;
    InkBoardDisplay display_;
    static i2c_master_bus_handle_t shared_i2c_bus_;
};

i2c_master_bus_handle_t InkBoard::shared_i2c_bus_ = nullptr;

}  // namespace

DECLARE_BOARD(InkBoard);

i2c_master_bus_handle_t xiaozhi_board_i2c_bus() {
    return InkBoard::shared_bus();
}
