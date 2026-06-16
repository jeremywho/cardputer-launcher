#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

// Minimal bit-banged SX1262 LoRa driver for the M5 Cap LoRa-1262 on the Cardputer ADV.
// Board pins are fixed: sck=40 mosi=14 miso=39 cs=5 reset=3 busy=6 dio1=4, TCXO on DIO3.
//
// IMPORTANT: the Cap gates antenna/PA power through a PI4IOE5V6408 expander (I2C 0x43,
// pin P0). That MUST be driven high before TX/RX or the radio is deaf/mute. The caller
// does that over M5's shared I2C bus before calling sx1262_init() (see gpschat_main.cpp).

#ifdef __cplusplus
extern "C" {
#endif

// Config the radio for LoRa at freq_hz (e.g. 915000000), SF7/BW125/CR4-5/+17 dBm,
// private sync word. Returns false if the chip doesn't respond.
bool sx1262_init(uint32_t freq_hz);

// Transmit a payload (blocking until TxDone, max ~4 s). Returns false on timeout.
bool sx1262_send(const uint8_t* data, uint8_t len);

// Put the radio into continuous receive.
void sx1262_start_rx(void);

// Diagnostic: the raw byte read back from register 0x0740 during init
// (0x14 = chip alive, 0x00/0xFF = no response / no Cap).
uint8_t sx1262_probe_value(void);

// Non-blocking RX poll. If a packet arrived, copies up to maxlen bytes into buf,
// sets *rssi/*snr (dBm / dB*4-ish, may be NULL), re-arms RX, and returns the length.
// Returns 0 if nothing pending, -1 on CRC error.
int sx1262_poll(uint8_t* buf, uint8_t maxlen, int* rssi, int* snr);

#ifdef __cplusplus
}
#endif
