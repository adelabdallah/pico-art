#include "nrf24.hpp"

#include "link.hpp"

#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "pico/stdlib.h"
#include "pico/time.h"

#include <cstdio>

namespace {

#if defined(REMOTE_MATRIX)
constexpr int PIN_MISO = 20;
constexpr int PIN_CSN = 21;
#else
constexpr int PIN_MISO = 16;
constexpr int PIN_CSN = 17;
#endif
constexpr int PIN_SCK = 18;
constexpr int PIN_MOSI = 19;
constexpr int PIN_CE = 22;

constexpr uint8_t R_REGISTER = 0x00;
constexpr uint8_t W_REGISTER = 0x20;
constexpr uint8_t R_RX_PAYLOAD = 0x61;
constexpr uint8_t W_TX_PAYLOAD = 0xA0;
constexpr uint8_t FLUSH_TX = 0xE1;
constexpr uint8_t FLUSH_RX = 0xE2;
constexpr uint8_t W_ACK_PAYLOAD = 0xA8;
constexpr uint8_t ACTIVATE = 0x50;

constexpr uint8_t REG_CONFIG = 0x00;
constexpr uint8_t REG_EN_AA = 0x01;
constexpr uint8_t REG_EN_RXADDR = 0x02;
constexpr uint8_t REG_SETUP_AW = 0x03;
constexpr uint8_t REG_SETUP_RETR = 0x04;
constexpr uint8_t REG_RF_CH = 0x05;
constexpr uint8_t REG_RF_SETUP = 0x06;
constexpr uint8_t REG_STATUS = 0x07;
constexpr uint8_t REG_RX_ADDR_P0 = 0x0A;
constexpr uint8_t REG_TX_ADDR = 0x10;
constexpr uint8_t REG_RX_PW_P0 = 0x11;
constexpr uint8_t REG_FIFO_STATUS = 0x17;
constexpr uint8_t REG_DYNPD = 0x1C;
constexpr uint8_t REG_FEATURE = 0x1D;

constexpr uint8_t STATUS_RX_DR = 0x40;
constexpr uint8_t STATUS_TX_DS = 0x20;
constexpr uint8_t STATUS_MAX_RT = 0x10;
constexpr uint8_t FIFO_RX_EMPTY = 0x01;

constexpr uint8_t CONFIG_EN_CRC = 0x08;
constexpr uint8_t CONFIG_CRCO = 0x04;
constexpr uint8_t CONFIG_PWR_UP = 0x02;
constexpr uint8_t CONFIG_PRIM_RX = 0x01;

bool ready = false;
bool listening = false;

uint8_t xfer(uint8_t byte) {
    uint8_t got = 0;
    spi_write_read_blocking(spi0, &byte, &got, 1);
    return got;
}

void csn_low() {
    gpio_put(PIN_CSN, 0);
}

void csn_high() {
    gpio_put(PIN_CSN, 1);
    // The nRF24 needs CSN high for 50 ns between commands. At 266 MHz that gap was one instruction.
    busy_wait_us(1);
}

uint8_t command(uint8_t cmd, const uint8_t *out, uint8_t *in, int count) {
    csn_low();
    uint8_t status = xfer(cmd);
    for (int i = 0; i < count; ++i) {
        uint8_t sent = out != nullptr ? out[i] : 0xFF;
        uint8_t got = xfer(sent);
        if (in != nullptr) {
            in[i] = got;
        }
    }
    csn_high();
    return status;
}

uint8_t read_reg(uint8_t reg) {
    uint8_t value = 0;
    command(R_REGISTER | reg, nullptr, &value, 1);
    return value;
}

void write_reg(uint8_t reg, uint8_t value) {
    command(W_REGISTER | reg, &value, nullptr, 1);
}

void write_addr(uint8_t reg) {
    command(W_REGISTER | reg, LINK_ADDR, nullptr, 5);
}

void clear_flags() {
    write_reg(REG_STATUS, STATUS_RX_DR | STATUS_TX_DS | STATUS_MAX_RT);
}

}  // namespace

bool nrf_begin(bool receiver) {
    spi_init(spi0, 8000000);
    spi_set_format(spi0, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
    gpio_set_function(PIN_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_MOSI, GPIO_FUNC_SPI);
    gpio_set_function(PIN_MISO, GPIO_FUNC_SPI);

    gpio_init(PIN_CSN);
    gpio_set_dir(PIN_CSN, GPIO_OUT);
    gpio_put(PIN_CSN, 1);
    gpio_init(PIN_CE);
    gpio_set_dir(PIN_CE, GPIO_OUT);
    gpio_put(PIN_CE, 0);
    sleep_ms(5);

    // Some modules hide FEATURE until this activate byte.
    uint8_t activate = 0x73;
    command(ACTIVATE, &activate, nullptr, 1);

    write_reg(REG_CONFIG, CONFIG_EN_CRC | CONFIG_CRCO);
    write_reg(REG_EN_AA, 0x01);
    write_reg(REG_EN_RXADDR, 0x01);
    write_reg(REG_SETUP_AW, 0x03);
    write_reg(REG_SETUP_RETR, 0x3F);
    write_reg(REG_RF_CH, LINK_CHANNEL);
    write_reg(REG_RF_SETUP, 0x06);
    write_addr(REG_RX_ADDR_P0);
    write_addr(REG_TX_ADDR);
    write_reg(REG_RX_PW_P0, LINK_BYTES);
    write_reg(REG_DYNPD, 0x01);
    write_reg(REG_FEATURE, 0x06);
    command(FLUSH_RX, nullptr, nullptr, 0);
    command(FLUSH_TX, nullptr, nullptr, 0);
    clear_flags();

    uint8_t config = CONFIG_EN_CRC | CONFIG_CRCO | CONFIG_PWR_UP;
    if (receiver) {
        config |= CONFIG_PRIM_RX;
    }
    write_reg(REG_CONFIG, config);
    sleep_ms(2);
    listening = receiver;
    if (receiver) {
        gpio_put(PIN_CE, 1);
    }
    uint8_t channel = read_reg(REG_RF_CH);
    ready = channel == LINK_CHANNEL;
    printf("nrf channel %u\n", channel);
    return ready;
}

bool nrf_send(const uint8_t packet[32], uint8_t *ack, bool *got_ack) {
    if (got_ack != nullptr) {
        *got_ack = false;
    }
    if (!ready || listening || packet == nullptr) {
        return false;
    }
    gpio_put(PIN_CE, 0);
    command(FLUSH_TX, nullptr, nullptr, 0);
    clear_flags();
    command(W_TX_PAYLOAD, packet, nullptr, LINK_BYTES);
    gpio_put(PIN_CE, 1);
    absolute_time_t deadline = make_timeout_time_ms(8);
    bool sent = false;
    bool failed = false;
    uint8_t status = 0;
    while (absolute_time_diff_us(get_absolute_time(), deadline) > 0) {
        status = read_reg(REG_STATUS);
        if ((status & STATUS_TX_DS) != 0) {
            sent = true;
            break;
        }
        if ((status & STATUS_MAX_RT) != 0) {
            failed = true;
            break;
        }
        sleep_us(50);
    }
    gpio_put(PIN_CE, 0);
    if (sent && ack != nullptr && (status & STATUS_RX_DR) != 0) {
        command(R_RX_PAYLOAD, nullptr, ack, LINK_BYTES);
        if (got_ack != nullptr) {
            *got_ack = true;
        }
    }
    if (failed) {
        command(FLUSH_TX, nullptr, nullptr, 0);
    }
    clear_flags();
    return sent;
}

void nrf_flush_rx() {
    if (!ready || !listening) {
        return;
    }
    command(FLUSH_RX, nullptr, nullptr, 0);
    clear_flags();
}

bool nrf_poll(uint8_t packet[32]) {
    if (!ready || !listening || packet == nullptr) {
        return false;
    }
    if ((read_reg(REG_FIFO_STATUS) & FIFO_RX_EMPTY) != 0) {
        return false;
    }
    command(R_RX_PAYLOAD, nullptr, packet, LINK_BYTES);
    if ((read_reg(REG_FIFO_STATUS) & FIFO_RX_EMPTY) != 0) {
        clear_flags();
    }
    return true;
}

void nrf_ack(const uint8_t packet[32]) {
    if (!ready || !listening || packet == nullptr) {
        return;
    }
    // A full queue keeps the oldest acknowledgement and drops the new one. Empty it and send the picture held now.
    constexpr uint8_t FIFO_TX_FULL = 0x20;
    if ((read_reg(REG_FIFO_STATUS) & FIFO_TX_FULL) != 0) {
        command(FLUSH_TX, nullptr, nullptr, 0);
    }
    command(W_ACK_PAYLOAD, packet, nullptr, LINK_BYTES);
}
