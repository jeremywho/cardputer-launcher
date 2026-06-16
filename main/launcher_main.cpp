// Cardputer Launcher — a tiny factory app that picks which app partition to boot.
//
// On boot it shows a menu of the installed apps (ota_0 = FT8, ota_1 = WSPR) and
// highlights whichever slot is currently active. Enter sets that slot as the boot
// partition and reboots into it. Getting back here is the job of a per-app
// "hold a key at boot" hook (added separately) — this app only does the selection.
#include <cstdio>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "M5Cardputer.h"

struct AppSlot {
    const char*             name;
    esp_partition_subtype_t subtype;
};

// Menu order = display order. Keep in sync with the shared partition table.
static const AppSlot SLOTS[] = {
    {"FT8",  ESP_PARTITION_SUBTYPE_APP_OTA_0},
    {"WSPR", ESP_PARTITION_SUBTYPE_APP_OTA_1},
    {"GPS",  ESP_PARTITION_SUBTYPE_APP_OTA_2},
};
static const int NUM_SLOTS = sizeof(SLOTS) / sizeof(SLOTS[0]);

static bool slot_installed(int i) {
    return esp_partition_find_first(ESP_PARTITION_TYPE_APP, SLOTS[i].subtype, nullptr) != nullptr;
}

static void draw_menu(int sel) {
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setTextSize(2);
    M5.Display.setTextColor(TFT_CYAN, TFT_BLACK);
    M5.Display.setCursor(0, 0);
    M5.Display.println("Cardputer");
    M5.Display.println("Launcher");
    M5.Display.println();
    for (int i = 0; i < NUM_SLOTS; i++) {
        bool on = (i == sel);
        bool ok = slot_installed(i);
        M5.Display.setTextColor(on ? TFT_BLACK : (ok ? TFT_WHITE : TFT_DARKGREY),
                                on ? TFT_GREEN : TFT_BLACK);
        M5.Display.printf(" %s %-5s%s\n", on ? ">" : " ", SLOTS[i].name, ok ? "" : " (none)");
    }
    M5.Display.setTextColor(TFT_DARKGREY, TFT_BLACK);
    M5.Display.println();
    int hy = M5.Display.getCursorY();
    M5.Display.fillTriangle(7, hy + 3, 1, hy + 13, 13, hy + 13, TFT_DARKGREY);    // up arrow
    M5.Display.fillTriangle(25, hy + 13, 19, hy + 3, 31, hy + 3, TFT_DARKGREY);   // down arrow
    M5.Display.setCursor(38, hy);
    M5.Display.print("move  ENT=go");
}

static void boot_slot(int i) {
    const esp_partition_t* p =
        esp_partition_find_first(ESP_PARTITION_TYPE_APP, SLOTS[i].subtype, nullptr);
    M5.Display.fillScreen(TFT_BLACK);
    M5.Display.setCursor(0, 0);
    M5.Display.setTextSize(2);
    if (p && esp_ota_set_boot_partition(p) == ESP_OK) {
        M5.Display.setTextColor(TFT_GREEN, TFT_BLACK);
        M5.Display.printf("Booting\n%s ...", SLOTS[i].name);
        vTaskDelay(pdMS_TO_TICKS(500));
        esp_restart();
    }
    M5.Display.setTextColor(TFT_RED, TFT_BLACK);
    M5.Display.printf("%s\nnot installed", SLOTS[i].name);
    vTaskDelay(pdMS_TO_TICKS(1500));
}

extern "C" void app_main(void) {
    auto cfg = M5.config();
    M5Cardputer.begin(cfg);
    M5.Display.setRotation(1);

    // Default the highlight to the currently-active boot slot.
    int sel = 0;
    const esp_partition_t* boot = esp_ota_get_boot_partition();
    if (boot)
        for (int i = 0; i < NUM_SLOTS; i++)
            if (boot->subtype == SLOTS[i].subtype) sel = i;

    char last = 0;
    draw_menu(sel);
    while (true) {
        M5Cardputer.update();
        M5Cardputer.Keyboard.updateKeysState();
        auto& kb = M5Cardputer.Keyboard.keysState();
        char key = kb.enter ? '\n' : (!kb.word.empty() ? kb.word.back() : 0);
        if (key && key != last) {
            if (key == '\n') {
                boot_slot(sel);
                draw_menu(sel);             // returned here => slot empty; redraw menu
            } else if (key == ';') {        // Cardputer up-arrow key
                sel = (sel - 1 + NUM_SLOTS) % NUM_SLOTS;
                draw_menu(sel);
            } else if (key == '.') {        // Cardputer down-arrow key
                sel = (sel + 1) % NUM_SLOTS;
                draw_menu(sel);
            }
        }
        last = key;
        vTaskDelay(pdMS_TO_TICKS(30));
    }
}
