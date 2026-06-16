#include "sx1262.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_rom_sys.h"

// --- Cap LoRa-1262 pins (board.py: single source of truth) ---
#define PIN_SCK  GPIO_NUM_40
#define PIN_MOSI GPIO_NUM_14
#define PIN_MISO GPIO_NUM_39
#define PIN_CS   GPIO_NUM_5
#define PIN_RST  GPIO_NUM_3
#define PIN_BUSY GPIO_NUM_6
#define PIN_DIO1 GPIO_NUM_4

// IRQ bits
#define IRQ_TX_DONE 0x0001
#define IRQ_RX_DONE 0x0002
#define IRQ_CRC_ERR 0x0040
#define IRQ_TIMEOUT 0x0200

static uint8_t s_probe = 0;   // last register-probe value (diagnostic)

static inline void lvl(gpio_num_t p, int v) { gpio_set_level(p, v); }

static uint8_t xfer(uint8_t out) {
    uint8_t in = 0;
    for (int i = 7; i >= 0; i--) {
        lvl(PIN_MOSI, (out >> i) & 1);
        lvl(PIN_SCK, 1);
        in = (uint8_t)((in << 1) | (gpio_get_level(PIN_MISO) & 1));
        lvl(PIN_SCK, 0);
    }
    return in;
}

static void wait_busy(void) {
    for (int g = 0; g < 100000 && gpio_get_level(PIN_BUSY); g++) esp_rom_delay_us(10);
}

// Send ntx bytes, then clock out nrx more (sending 0x00) reading them into rx.
static void spi_cmd(const uint8_t* tx, size_t ntx, uint8_t* rx, size_t nrx) {
    wait_busy();
    lvl(PIN_CS, 0);
    for (size_t i = 0; i < ntx; i++) xfer(tx[i]);
    for (size_t i = 0; i < nrx; i++) rx[i] = xfer(0x00);
    lvl(PIN_CS, 1);
}

static void wr(const uint8_t* tx, size_t n) { spi_cmd(tx, n, NULL, 0); }

static uint16_t get_irq(void) {
    uint8_t tx = 0x12, rx[3] = {0};
    spi_cmd(&tx, 1, rx, 3);          // rx[0]=status, rx[1]=irq hi, rx[2]=irq lo
    return (uint16_t)((rx[1] << 8) | rx[2]);
}

static void clear_irq(void) {
    const uint8_t t[] = {0x02, 0xFF, 0xFF};
    wr(t, sizeof t);
}

static void set_dio_irq(uint16_t mask) {
    const uint8_t t[] = {0x08, (uint8_t)(mask >> 8), (uint8_t)mask,
                         (uint8_t)(mask >> 8), (uint8_t)mask, 0, 0, 0, 0};
    wr(t, sizeof t);
}

static void set_packet_params(uint8_t len) {
    const uint8_t t[] = {0x8C, 0x00, 0x08, 0x00, len, 0x01, 0x00};  // pre=8, explicit hdr, CRC on
    wr(t, sizeof t);
}

bool sx1262_init(uint32_t freq_hz) {
    gpio_config_t out = {.pin_bit_mask = (1ULL << PIN_SCK) | (1ULL << PIN_MOSI) |
                                         (1ULL << PIN_CS) | (1ULL << PIN_RST),
                         .mode = GPIO_MODE_OUTPUT};
    gpio_config(&out);
    gpio_config_t in = {.pin_bit_mask = (1ULL << PIN_MISO) | (1ULL << PIN_BUSY) | (1ULL << PIN_DIO1),
                        .mode = GPIO_MODE_INPUT};
    gpio_config(&in);
    lvl(PIN_CS, 1);
    lvl(PIN_SCK, 0);

    // Hardware reset
    lvl(PIN_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(2));
    lvl(PIN_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(10));
    wait_busy();

    const uint8_t standby[]  = {0x80, 0x00};                       // STDBY_RC
    wr(standby, sizeof standby);
    const uint8_t reg_dcdc[] = {0x96, 0x01};                       // DC-DC + LDO
    wr(reg_dcdc, sizeof reg_dcdc);
    const uint8_t tcxo[]     = {0x97, 0x07, 0x00, 0x01, 0x40};     // DIO3->TCXO 3.3V, 5ms
    wr(tcxo, sizeof tcxo);
    const uint8_t cal[]      = {0x89, 0x7F};                       // calibrate all
    wr(cal, sizeof cal);
    vTaskDelay(pdMS_TO_TICKS(5));
    wait_busy();
    wr(standby, sizeof standby);

    // Sanity check: ReadRegister(0x1D) of 0x0740 (LoRa sync word hi, reset default 0x14).
    // Framing: opcode + 2 addr bytes are sent first; the clocked-out bytes are [status, value].
    uint8_t rdtx[] = {0x1D, 0x07, 0x40};
    uint8_t rdrx[2] = {0};
    spi_cmd(rdtx, 3, rdrx, 2);   // rdrx[0]=status, rdrx[1]=register value
    s_probe = rdrx[1];
    bool alive = (s_probe != 0x00 && s_probe != 0xFF);  // chip answered (MISO not floating)

    const uint8_t lora[] = {0x8A, 0x01};                           // packet type LoRa
    wr(lora, sizeof lora);

    uint32_t frf = (uint32_t)(((uint64_t)freq_hz << 25) / 32000000ULL);
    const uint8_t freq[] = {0x86, (uint8_t)(frf >> 24), (uint8_t)(frf >> 16),
                            (uint8_t)(frf >> 8), (uint8_t)frf};
    wr(freq, sizeof freq);

    const uint8_t pa[] = {0x95, 0x02, 0x03, 0x00, 0x01};           // +17 dBm capable
    wr(pa, sizeof pa);
    const uint8_t txp[] = {0x8E, 0x11, 0x04};                      // 17 dBm, 200us ramp
    wr(txp, sizeof txp);
    const uint8_t mod[] = {0x8B, 0x07, 0x04, 0x01, 0x00};          // SF7, BW125, CR4/5, LDRO off
    wr(mod, sizeof mod);
    set_packet_params(0xFF);
    const uint8_t rfsw[] = {0x9D, 0x01};                           // DIO2 -> RF switch
    wr(rfsw, sizeof rfsw);
    const uint8_t base[] = {0x8F, 0x00, 0x00};                     // tx/rx buffer base 0
    wr(base, sizeof base);
    // Private-network sync word 0x1424
    const uint8_t sw0[] = {0x0D, 0x07, 0x40, 0x14};
    wr(sw0, sizeof sw0);
    const uint8_t sw1[] = {0x0D, 0x07, 0x41, 0x24};
    wr(sw1, sizeof sw1);
    return alive;
}

bool sx1262_send(const uint8_t* data, uint8_t len) {
    const uint8_t standby[] = {0x80, 0x00};
    wr(standby, sizeof standby);

    uint8_t wb[2 + 255];
    wb[0] = 0x0E; wb[1] = 0x00;                                    // WriteBuffer @ offset 0
    for (uint8_t i = 0; i < len; i++) wb[2 + i] = data[i];
    wr(wb, (size_t)(2 + len));

    set_packet_params(len);
    clear_irq();
    set_dio_irq(IRQ_TX_DONE | IRQ_TIMEOUT);
    const uint8_t tx[] = {0x83, 0x00, 0x00, 0x00};                 // SetTx, no timeout
    wr(tx, sizeof tx);

    for (int ms = 0; ms < 1500; ms++) {
        if (gpio_get_level(PIN_DIO1)) {
            uint16_t irq = get_irq();
            clear_irq();
            return (irq & IRQ_TX_DONE) != 0;
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    clear_irq();
    return false;
}

void sx1262_start_rx(void) {
    clear_irq();
    set_dio_irq(IRQ_RX_DONE | IRQ_CRC_ERR);
    set_packet_params(0xFF);
    const uint8_t rx[] = {0x82, 0xFF, 0xFF, 0xFF};                 // SetRx continuous
    wr(rx, sizeof rx);
}

int sx1262_poll(uint8_t* buf, uint8_t maxlen, int* rssi, int* snr) {
    if (!gpio_get_level(PIN_DIO1)) return 0;
    uint16_t irq = get_irq();
    clear_irq();
    if (irq & IRQ_CRC_ERR) { sx1262_start_rx(); return -1; }
    if (!(irq & IRQ_RX_DONE)) return 0;

    uint8_t st_tx = 0x13, st_rx[3] = {0};
    spi_cmd(&st_tx, 1, st_rx, 3);                                  // status, payloadLen, startPtr
    uint8_t len = st_rx[1], ptr = st_rx[2];
    if (len > maxlen) len = maxlen;

    uint8_t rb_tx[] = {0x1E, ptr};                                // opcode + offset only
    uint8_t rb_rx[1 + 255] = {0};
    spi_cmd(rb_tx, 2, rb_rx, (size_t)(1 + len));                  // rb_rx[0]=status, rb_rx[1+]=data
    for (uint8_t i = 0; i < len; i++) buf[i] = rb_rx[1 + i];

    uint8_t ps_tx = 0x14, ps_rx[4] = {0};
    spi_cmd(&ps_tx, 1, ps_rx, 4);                                  // status, rssiPkt, snrPkt, sigRssi
    if (rssi) *rssi = -(int)ps_rx[1] / 2;
    if (snr)  *snr  = (int8_t)ps_rx[2] / 4;

    sx1262_start_rx();
    return len;
}

uint8_t sx1262_probe_value(void) { return s_probe; }
