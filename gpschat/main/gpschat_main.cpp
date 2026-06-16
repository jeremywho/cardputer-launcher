// gpschat — GPS info + a simple LoRa chat over the SX1262 Cap. Third app in the suite.
// Tab swaps GPS view / chat. In chat: type+Enter sends (your lines are green, received
// white, pongs yellow); Enter on an EMPTY line sends a ping and any device that hears it
// auto-replies a pong stamped with signal strength (for range testing). A small date/time
// strip sits along the top. G0/BOOT returns to the launcher.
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

#define MSG_PING 0x01
#define MSG_PONG 0x02

static void return_to_launcher() {
    // Only meaningful inside the launcher suite: we're in an OTA slot and the launcher is
    // the factory app. Flashed standalone we ARE the factory app, so this is a no-op.
    const esp_partition_t* run = esp_ota_get_running_partition();
    const esp_partition_t* fac = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    if (fac && run != fac && esp_ota_set_boot_partition(fac) == ESP_OK) esp_restart();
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

// Chat history with a per-line kind for colouring: 0=recv 1=mine 2=pong 3=info.
static char    s_hist[4][22];
static uint8_t s_kind[4];
static void hist_add(const char* s, uint8_t kind) {
    for (int i = 0; i < 3; i++) { std::memmove(s_hist[i], s_hist[i + 1], 22); s_kind[i] = s_kind[i + 1]; }
    std::snprintf(s_hist[3], 22, "%s", s);
    s_kind[3] = kind;
}

static void app_task(void*) {
    lora_antenna_power_raw();   // before M5 begin: keep the PI4IO off M5's keyboard I2C
    auto cfg = M5.config();
    M5Cardputer.begin(cfg);
    M5.Display.setRotation(1);
    M5.Display.fillScreen(TFT_BLACK);
    gpio_set_direction(GPIO_NUM_0, GPIO_MODE_INPUT);   // G0/BOOT = launcher-return
    gpio_set_pull_mode(GPIO_NUM_0, GPIO_PULLUP_ONLY);

    nvs_flash_init();
    gps_start(115200);

    bool lora_ok = sx1262_init(915000000);             // US 915 MHz ISM
    if (lora_ok) sx1262_start_rx();

    for (int i = 0; i < 4; i++) { s_hist[i][0] = 0; s_kind[i] = 3; }
    int  view = 0;                                     // 0 = chat, 1 = gps
    char input[40] = {0};
    int  inlen = 0;
    char last_key = 0;
    char prev[6][22] = {{0}};
    uint16_t prevc[6] = {0};
    char prev_top[26] = {0};
    bool redraw_all = true;
    static const uint16_t KC[] = {TFT_WHITE, TFT_GREEN, TFT_YELLOW, TFT_CYAN};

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
        const char* grid = g.grid_square.empty() ? "----" : g.grid_square.c_str();

        if (key && key != last_key) {
            if (key == '\t') { view ^= 1; redraw_all = true; }
            else if (view == 0) {
                if (key == '\n') {
                    if (lora_ok && inlen == 0) {                // Enter on empty line = ping
                        uint8_t p = MSG_PING;
                        sx1262_send(&p, 1); sx1262_start_rx();
                        hist_add("* ping sent", 3);
                    } else if (lora_ok && inlen > 0) {          // Enter with text = send message
                        sx1262_send((const uint8_t*)input, (uint8_t)inlen); sx1262_start_rx();
                        hist_add(input, 1);
                        inlen = 0; input[0] = 0;
                    }
                } else if (key == 0x08) {
                    if (inlen > 0) input[--inlen] = 0;
                } else if ((unsigned char)key >= 0x20 && (unsigned char)key < 0x7F && inlen < 38) {
                    input[inlen++] = key; input[inlen] = 0;
                }
            }
        }
        last_key = key;

        if (lora_ok) {                                  // poll for a received packet
            uint8_t buf[48]; int rssi = 0, snr = 0;
            int n = sx1262_poll(buf, sizeof(buf) - 1, &rssi, &snr);
            if (n > 0) {
                buf[n] = 0;
                if (buf[0] == MSG_PING) {               // heard a ping -> auto-reply pong w/ signal
                    char pong[24];
                    int pn = std::snprintf(pong, sizeof pong, "%c%s %d", MSG_PONG, grid, rssi);
                    sx1262_send((const uint8_t*)pong, (uint8_t)pn); sx1262_start_rx();
                    char info[22]; std::snprintf(info, 22, "* pinged r%d", rssi);
                    hist_add(info, 3);
                } else if (buf[0] == MSG_PONG) {        // got a reply: <grid> <they-heard> + my rssi
                    char pg[22]; std::snprintf(pg, 22, "PONG %s R%d", (char*)buf + 1, rssi);
                    hist_add(pg, 2);
                } else {
                    hist_add((char*)buf, 0);            // normal received message
                }
            }
        }

        if (redraw_all) M5.Display.fillScreen(TFT_BLACK);

        if (view == 0) {                                // ---- CHAT ----
            char top[26];
            std::snprintf(top, sizeof top, "%s %s",
                          g.date_utc.size() >= 10 ? g.date_utc.c_str() + 5 : "--",
                          g.time_utc.empty() ? "--:--:--" : g.time_utc.c_str());
            if (redraw_all || std::strcmp(top, prev_top) != 0) {
                M5.Display.fillRect(0, 0, 240, 11, TFT_BLACK);
                M5.Display.setTextSize(1);
                M5.Display.setTextColor(lora_ok ? TFT_GREEN : TFT_RED, TFT_BLACK);
                M5.Display.setCursor(0, 2); M5.Display.print(lora_ok ? "LoRa" : "LoRa!");
                int tw = M5.Display.textWidth(top);
                M5.Display.setTextColor(TFT_DARKGREY, TFT_BLACK);
                M5.Display.setCursor(240 - tw, 2); M5.Display.print(top);
                std::strcpy(prev_top, top);
            }
            M5.Display.setTextSize(2);
            for (int i = 0; i < 4; i++) {
                char padded[22]; std::snprintf(padded, sizeof padded, "%-20s", s_hist[i]);
                uint16_t c = KC[s_kind[i] & 3];
                if (redraw_all || std::strcmp(padded, prev[i]) != 0 || c != prevc[i]) {
                    M5.Display.setTextColor(c, TFT_BLACK);
                    M5.Display.setCursor(0, 14 + i * 20); M5.Display.print(padded);
                    std::strcpy(prev[i], padded); prevc[i] = c;
                }
            }
            char inp[22]; std::snprintf(inp, sizeof inp, ">%-19s", input);
            if (redraw_all || std::strcmp(inp, prev[4]) != 0) {
                M5.Display.setTextSize(2);
                M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
                M5.Display.setCursor(0, 94); M5.Display.print(inp);
                std::strcpy(prev[4], inp); prevc[4] = TFT_WHITE;
            }
        } else {                                        // ---- GPS ----
            M5.Display.setTextSize(2);
            char line[6][22];
            std::snprintf(line[0], 22, "GPS %s sat%d", g.valid_fix ? "FIX" : "...", g.satellites);
            std::snprintf(line[1], 22, "%s UTC", g.time_utc.empty() ? "--:--:--" : g.time_utc.c_str());
            std::snprintf(line[2], 22, "%s", g.date_utc.empty() ? "----------" : g.date_utc.c_str());
            std::snprintf(line[3], 22, "%.5f", g.latitude);
            std::snprintf(line[4], 22, "%.5f", g.longitude);
            std::snprintf(line[5], 22, "%s  Tab=chat", grid);
            for (int i = 0; i < 6; i++) {
                char padded[22]; std::snprintf(padded, sizeof padded, "%-20s", line[i]);
                if (redraw_all || std::strcmp(padded, prev[i]) != 0 || prevc[i] != TFT_WHITE) {
                    M5.Display.setTextColor(TFT_WHITE, TFT_BLACK);
                    M5.Display.setCursor(0, i * 20); M5.Display.print(padded);
                    std::strcpy(prev[i], padded); prevc[i] = TFT_WHITE;
                }
            }
        }
        redraw_all = false;
        vTaskDelay(pdMS_TO_TICKS(30));
    }
}

extern "C" void app_main(void) {
    xTaskCreatePinnedToCore(app_task, "gpschat", 8192, nullptr, 5, nullptr, 0);
}
