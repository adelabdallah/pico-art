#pragma once

#include <cstdint>

// Both picos use hardware SPI0. SCK is GP18, MOSI is GP19, CE is GP22. IRQ stays open. VCC is 3.3 V.
// The IO pico uses GP16 MISO and GP17 CSN. The display pico uses GP20 MISO and GP21 CSN.

// receiver true is the display pico. The IO pico passes false and sends.
bool nrf_begin(bool receiver);
// Sends 32 bytes. On success with an acknowledgement payload, copies it to ack.
bool nrf_send(const uint8_t packet[32], uint8_t *ack, bool *got_ack);
// Copies one received payload. Returns false when the RX fifo is empty.
bool nrf_poll(uint8_t packet[32]);
// Drops whatever is still in the RX fifo.
void nrf_flush_rx();
// Queues the 32 byte acknowledgement the next sender will receive.
void nrf_ack(const uint8_t packet[32]);
