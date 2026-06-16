// gpschat — GPS info + a simple LoRa chat over the SX1262 Cap. Third app in the
// cardputer-launcher suite. Tab swaps between the chat and a full GPS view;
// type + Enter sends; received packets scroll in. G0/BOOT returns to the launcher.
#include <cstdio>
#include <cstring>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "nvs_flash.h"
#include "M5Cardputer.h"
#include "gps.h"
#include "sx1262.h"

static void return_to_launcher() {
    const esp_partition_t* f = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    if (f && esp_ota_set_boot_partition(f) == ESP_OK) esp_restart();
}

// Drive the Cap's PI4IOE5V6408 (I2C 0x43) P0 high -> antenna/PA power, on a TEMPORARY
// I2C master created before M5Cardputer.begin() and torn down right after, so it never
// collides with the keyboard's I2C (same SDA/SCL 8/9). The expander latches P0.
static void lora_antenna_power_raw(void) {
    i2c_master_bus_config_t bc = {};
    bc.i2c_port = I2C_NUM_0;
    bc.sda_io_num = GPIO_NUM_8;
    bc.scl_io_num = GPIO_NUM_9;
    bc.clk_source = I2C_CLK_SRC_DEFAULT;
    bc.glitch_ignore_cnt = 7;
    bc.flags.enable_internal_pullup = true;
    i2c_master_bus_handle_t bus = nullptr;
    if (i2c_new_master_bus(&bc, &bus) != ESP_OK) return;
    i2c_device_config_t dc = {};
    dc.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dc.device_address = 0x43;
    dc.scl_speed_hz = 400000;
    i2c_master_dev_handle_t dev = nullptr;
    if (i2c_master_bus_add_device(bus, &dc, &dev) == ESP_OK) {
        uint8_t w1[] = {0x03, 0x01}, w2[] = {0x07, 0x00}, w3[] = {0x05, 0x01};
        i2c_master_transmit(dev, w1, 2, 50);
        i2c_master_transmit(dev, w2, 2, 50);
        i2c_master_transmit(dev, w3, 2, 50);
        i2c_master_bus_rm_device(dev);
    }
    i2c_del_master_bus(bus);
}

// Scrolling chat history (4 lines, oldest at top).
static char s_hist[4][22];
static void hist_add(const char* s) {
    for (int i = 0; i < 3; i++) std::memmove(s_hist[i], s_hist[i + 1], 22);
    std::snprintf(s_hist[3], 22, "%s", s);
}

enum View { V_CHAT, V_GPS };

static void app_task(void*) {
    lora_antenna_power_raw();   // before M5 begin: keep the PI4IO off M5's keyboard I2C
    auto cfg = M5.config();
    M5Cardputer.begin(cfg);
    M5.Display.setRotation(1);
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setTextSize(2);
    gpio_set_direction(GPIO_NUM_0, GPIO_MODE_INPUT);   // G0/BOOT = launcher-return
    gpio_set_pull_mode(GPIO_NUM_0, GPIO_PULLUP_ONLY);

    nvs_flash_init();
    gps_start(115200);

    bool lora_ok = sx1262_init(915000000);             // US 915 MHz ISM
    if (lora_ok) sx1262_start_rx();

    for (int i = 0; i < 4; i++) s_hist[i][0] = 0;
    View view = V_CHAT;
    char input[40] = {0};
    int  inlen = 0;
    char last_key = 0;
    char prev[6][22] = {{0}};
    bool redraw_all = true;

    while (true) {
        M5Cardputer.update();
        if (gpio_get_level(GPIO_NUM_0) == 0) return_to_launcher();
        M5Cardputer.Keyboard.updateKeysState();
        auto& kb = M5Cardputer.Keyboard.keysState();
        char key = 0;
        if (kb.enter)            key = '\n';
        else if (kb.del)         key = 0x08;
        else if (kb.tab)         key = '\t';
        else if (!kb.word.empty()) key = kb.word.back();

        gps_tick();
        gps_state_t g = gps_get_state();

        if (key && key != last_key) {
            if (key == '\t') {
                view = (view == V_CHAT) ? V_GPS : V_CHAT;
                redraw_all = true;
            } else if (view == V_CHAT) {
                if (key == '\n') {
                    if (lora_ok && inlen > 0) {
                        sx1262_send((const uint8_t*)input, (uint8_t)inlen);
                        sx1262_start_rx();
                        char me[22];
                        std::snprintf(me, 22, ">%s", input);
                        hist_add(me);
                        inlen = 0; input[0] = 0;
                    }
                } else if (key == 0x08) {
                    if (inlen > 0) input[--inlen] = 0;
                } else if ((unsigned char)key >= 0x20 && (unsigned char)key < 0x7F &&
                           inlen < (int)sizeof(input) - 1) {
                    input[inlen++] = key; input[inlen] = 0;
                }
            }
        }
        last_key = key;

        if (lora_ok) {                                  // poll for a received packet
            uint8_t buf[48]; int rssi = 0, snr = 0;
            int n = sx1262_poll(buf, sizeof(buf) - 1, &rssi, &snr);
            if (n > 0) { buf[n] = 0; hist_add((char*)buf); }
        }

        char line[6][22];
        if (view == V_CHAT) {
            for (int i = 0; i < 4; i++) std::snprintf(line[i], 22, "%s", s_hist[i]);
            std::snprintf(line[4], 22, ">%s", input);
            std::snprintf(line[5], 22, "LoRa%s  Tab=GPS", lora_ok ? "" : " X");
        } else {
            std::snprintf(line[0], 22, "GPS %s sat%d", g.valid_fix ? "FIX" : "...", g.satellites);
            std::snprintf(line[1], 22, "%s UTC", g.time_utc.empty() ? "--:--:--" : g.time_utc.c_str());
            std::snprintf(line[2], 22, "%s", g.date_utc.empty() ? "----------" : g.date_utc.c_str());
            std::snprintf(line[3], 22, "%.5f", g.latitude);
            std::snprintf(line[4], 22, "%.5f", g.longitude);
            std::snprintf(line[5], 22, "%s  Tab=chat", g.grid_square.empty() ? "----" : g.grid_square.c_str());
        }

        for (int i = 0; i < 6; i++) {
            char padded[22];
            std::snprintf(padded, sizeof padded, "%-20s", line[i]);
            if (redraw_all || std::strcmp(padded, prev[i]) != 0) {
                M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
                M5.Display.setCursor(0, i * 20);
                M5.Display.print(padded);
                std::strcpy(prev[i], padded);
            }
        }
        redraw_all = false;
        vTaskDelay(pdMS_TO_TICKS(30));
    }
}

extern "C" void app_main(void) {
    xTaskCreatePinnedToCore(app_task, "gpschat", 8192, nullptr, 5, nullptr, 0);
}
