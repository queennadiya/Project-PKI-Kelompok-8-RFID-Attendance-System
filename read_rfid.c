/*
 * Student RFID reader - ESP-IDF version (ESP32)
 * MFRC522 (SPI, VSPI/SPI3) + LCD 16x2 with PCF8574 backpack (I2C) + passive buzzer (LEDC)
 * No external libraries needed: minimal MFRC522 and LCD drivers are included below.
 *
 * Card format (same as the Arduino version): "Name|...." starting at block 4,
 * skipping sector trailer blocks.
 */

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "driver/i2c.h"
#include "driver/ledc.h"
#include "esp_rom_sys.h"
#include "esp_log.h"

static const char *TAG = "RFID";

/* ---------------- Pins ---------------- */
#define PIN_SCK     18
#define PIN_MISO    19
#define PIN_MOSI    23
#define PIN_SS      5
#define PIN_RST     27      /* moved from 22: GPIO22 is the I2C SCL pin */
#define PIN_BUZZER  4
#define PIN_SDA     21
#define PIN_SCL     22

#define LCD_ADDR    0x27
#define I2C_PORT    I2C_NUM_0
#define RC_SPI_HOST SPI3_HOST   /* VSPI */

#define FIRST_BLOCK 4
#define MAX_BLOCKS  45

/* ---------------- MFRC522 registers / commands ---------------- */
#define REG_COMMAND     0x01
#define REG_COM_IRQ     0x04
#define REG_DIV_IRQ     0x05
#define REG_ERROR       0x06
#define REG_STATUS2     0x08
#define REG_FIFO_DATA   0x09
#define REG_FIFO_LEVEL  0x0A
#define REG_BIT_FRAMING 0x0D
#define REG_COLL        0x0E
#define REG_MODE        0x11
#define REG_TX_CONTROL  0x14
#define REG_TX_ASK      0x15
#define REG_CRC_H       0x21
#define REG_CRC_L       0x22
#define REG_T_MODE      0x2A
#define REG_T_PRESCALER 0x2B
#define REG_T_RELOAD_H  0x2C
#define REG_T_RELOAD_L  0x2D

#define CMD_IDLE        0x00
#define CMD_CALC_CRC    0x03
#define CMD_TRANSCEIVE  0x0C
#define CMD_MFAUTHENT   0x0E
#define CMD_SOFT_RESET  0x0F

/* ======================================================================
 *  Buzzer (passive) - LEDC
 * ====================================================================== */
static void buzzer_init(void)
{
    ledc_timer_config_t timer = {
        .speed_mode      = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num       = LEDC_TIMER_0,
        .freq_hz         = 2000,
        .clk_cfg         = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer));

    ledc_channel_config_t ch = {
        .gpio_num   = PIN_BUZZER,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel    = LEDC_CHANNEL_0,
        .timer_sel  = LEDC_TIMER_0,
        .duty       = 0,
        .hpoint     = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&ch));
}

static void tone_ms(uint32_t freq, uint32_t ms)
{
    ledc_set_freq(LEDC_LOW_SPEED_MODE, LEDC_TIMER_0, freq);
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 512);   /* 50% */
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    vTaskDelay(pdMS_TO_TICKS(ms));
    ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
}

static void beep_welcome(void)
{
    tone_ms(2000, 150);
    vTaskDelay(pdMS_TO_TICKS(50));
}

static void beep_error(void)
{
    for (int i = 0; i < 3; i++) {
        tone_ms(500, 150);
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

/* ======================================================================
 *  LCD 16x2 via PCF8574 (4-bit mode)
 *  PCF8574 bits: P0=RS P1=RW P2=EN P3=Backlight P4..P7=D4..D7
 * ====================================================================== */
#define LCD_BL 0x08
#define LCD_EN 0x04
#define LCD_RS 0x01

static void lcd_i2c_write(uint8_t v)
{
    i2c_master_write_to_device(I2C_PORT, LCD_ADDR, &v, 1, pdMS_TO_TICKS(100));
}

static void lcd_write4(uint8_t nibble, uint8_t rs)
{
    uint8_t v = (uint8_t)((nibble << 4) | LCD_BL | rs);
    lcd_i2c_write(v | LCD_EN);
    esp_rom_delay_us(2);
    lcd_i2c_write(v & ~LCD_EN);
    esp_rom_delay_us(60);
}

static void lcd_send(uint8_t val, uint8_t rs)
{
    lcd_write4(val >> 4, rs);
    lcd_write4(val & 0x0F, rs);
}

static void lcd_clear(void)
{
    lcd_send(0x01, 0);
    vTaskDelay(pdMS_TO_TICKS(3));
}

static void lcd_set_cursor(uint8_t col, uint8_t row)
{
    lcd_send(0x80 | (col + (row ? 0x40 : 0x00)), 0);
}

static void lcd_print(const char *s)
{
    for (int i = 0; s[i] && i < 16; i++) {
        lcd_send((uint8_t)s[i], LCD_RS);
    }
}

static void lcd_init(void)
{
    i2c_config_t cfg = {
        .mode             = I2C_MODE_MASTER,
        .sda_io_num       = PIN_SDA,
        .scl_io_num       = PIN_SCL,
        .sda_pullup_en    = GPIO_PULLUP_ENABLE,
        .scl_pullup_en    = GPIO_PULLUP_ENABLE,
        .master.clk_speed = 100000,
    };
    ESP_ERROR_CHECK(i2c_param_config(I2C_PORT, &cfg));
    ESP_ERROR_CHECK(i2c_driver_install(I2C_PORT, I2C_MODE_MASTER, 0, 0, 0));

    vTaskDelay(pdMS_TO_TICKS(50));
    lcd_write4(0x03, 0); vTaskDelay(pdMS_TO_TICKS(5));
    lcd_write4(0x03, 0); vTaskDelay(pdMS_TO_TICKS(5));
    lcd_write4(0x03, 0); vTaskDelay(pdMS_TO_TICKS(1));
    lcd_write4(0x02, 0);            /* switch to 4-bit */
    lcd_send(0x28, 0);              /* 4-bit, 2 lines, 5x8 font */
    lcd_send(0x0C, 0);              /* display on, cursor off */
    lcd_send(0x06, 0);              /* entry mode: increment */
    lcd_clear();
}

static void show_lcd(const char *line1, const char *line2)
{
    lcd_clear();
    lcd_set_cursor(0, 0);
    lcd_print(line1);
    lcd_set_cursor(0, 1);
    lcd_print(line2);
}

/* ======================================================================
 *  MFRC522 minimal driver
 * ====================================================================== */
static spi_device_handle_t rc;

static uint8_t rc_read(uint8_t reg)
{
    uint8_t tx[2] = { (uint8_t)(((reg << 1) & 0x7E) | 0x80), 0 };
    uint8_t rx[2] = { 0 };
    spi_transaction_t t = { .length = 16, .tx_buffer = tx, .rx_buffer = rx };
    spi_device_polling_transmit(rc, &t);
    return rx[1];
}

static void rc_write(uint8_t reg, uint8_t val)
{
    uint8_t tx[2] = { (uint8_t)((reg << 1) & 0x7E), val };
    spi_transaction_t t = { .length = 16, .tx_buffer = tx };
    spi_device_polling_transmit(rc, &t);
}

static void rc_set_bits(uint8_t reg, uint8_t mask) { rc_write(reg, rc_read(reg) | mask); }
static void rc_clr_bits(uint8_t reg, uint8_t mask) { rc_write(reg, rc_read(reg) & ~mask); }

static void rc_init(void)
{
    spi_bus_config_t bus = {
        .mosi_io_num     = PIN_MOSI,
        .miso_io_num     = PIN_MISO,
        .sclk_io_num     = PIN_SCK,
        .quadwp_io_num   = -1,
        .quadhd_io_num   = -1,
        .max_transfer_sz = 32,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(RC_SPI_HOST, &bus, SPI_DMA_DISABLED));

    spi_device_interface_config_t dev = {
        .clock_speed_hz = 4000000,
        .mode           = 0,
        .spics_io_num   = PIN_SS,
        .queue_size     = 1,
    };
    ESP_ERROR_CHECK(spi_bus_add_device(RC_SPI_HOST, &dev, &rc));

    /* hardware reset */
    gpio_set_direction(PIN_RST, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(PIN_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(50));

    /* soft reset + config */
    rc_write(REG_COMMAND, CMD_SOFT_RESET);
    vTaskDelay(pdMS_TO_TICKS(50));

    rc_write(REG_T_MODE, 0x80);        /* timer auto-start */
    rc_write(REG_T_PRESCALER, 0xA9);
    rc_write(REG_T_RELOAD_H, 0x03);
    rc_write(REG_T_RELOAD_L, 0xE8);    /* ~25 ms timeout */
    rc_write(REG_TX_ASK, 0x40);        /* 100% ASK */
    rc_write(REG_MODE, 0x3D);          /* CRC preset 0x6363 */
    rc_set_bits(REG_TX_CONTROL, 0x03); /* antenna on */

    ESP_LOGI(TAG, "MFRC522 version: 0x%02X", rc_read(0x37));
}

/* Send data to the card (or run a command) and collect the answer */
static bool rc_comm(uint8_t cmd, uint8_t wait_irq,
                    const uint8_t *tx, uint8_t tx_len,
                    uint8_t *rx, uint8_t *rx_len, uint8_t tx_last_bits)
{
    rc_write(REG_COMMAND, CMD_IDLE);
    rc_write(REG_COM_IRQ, 0x7F);        /* clear all IRQ flags */
    rc_write(REG_FIFO_LEVEL, 0x80);     /* flush FIFO */
    for (uint8_t i = 0; i < tx_len; i++) rc_write(REG_FIFO_DATA, tx[i]);
    rc_write(REG_BIT_FRAMING, tx_last_bits);
    rc_write(REG_COMMAND, cmd);
    if (cmd == CMD_TRANSCEIVE) rc_set_bits(REG_BIT_FRAMING, 0x80); /* StartSend */

    bool done = false;
    for (int i = 0; i < 40; i++) {
        uint8_t irq = rc_read(REG_COM_IRQ);
        if (irq & wait_irq) { done = true; break; }
        if (irq & 0x01) return false;   /* timer timeout */
        esp_rom_delay_us(1000);
    }
    if (!done) return false;

    if (rc_read(REG_ERROR) & 0x13) return false;   /* buffer ovfl / parity / protocol */

    if (rx && rx_len) {
        uint8_t n = rc_read(REG_FIFO_LEVEL);
        if (n > *rx_len) return false;
        for (uint8_t i = 0; i < n; i++) rx[i] = rc_read(REG_FIFO_DATA);
        *rx_len = n;
    }
    return true;
}

static bool rc_crc(const uint8_t *data, uint8_t len, uint8_t out[2])
{
    rc_write(REG_COMMAND, CMD_IDLE);
    rc_write(REG_DIV_IRQ, 0x04);
    rc_write(REG_FIFO_LEVEL, 0x80);
    for (uint8_t i = 0; i < len; i++) rc_write(REG_FIFO_DATA, data[i]);
    rc_write(REG_COMMAND, CMD_CALC_CRC);

    for (int i = 0; i < 90; i++) {
        if (rc_read(REG_DIV_IRQ) & 0x04) {
            rc_write(REG_COMMAND, CMD_IDLE);
            out[0] = rc_read(REG_CRC_L);
            out[1] = rc_read(REG_CRC_H);
            return true;
        }
        esp_rom_delay_us(1000);
    }
    return false;
}

/* ---------------- PICC (card) operations ---------------- */

/* Equivalent of PICC_IsNewCardPresent() */
static bool picc_request(void)
{
    rc_clr_bits(REG_COLL, 0x80);
    uint8_t cmd = 0x26;                 /* REQA */
    uint8_t atqa[2];
    uint8_t n = sizeof(atqa);
    return rc_comm(CMD_TRANSCEIVE, 0x30, &cmd, 1, atqa, &n, 7) && n == 2;
}

/* Equivalent of PICC_ReadCardSerial() (4-byte UID cards, e.g. MIFARE Classic 1K) */
static bool picc_select(uint8_t uid[4])
{
    uint8_t ac[2] = { 0x93, 0x20 };
    uint8_t resp[5];
    uint8_t n = sizeof(resp);
    if (!rc_comm(CMD_TRANSCEIVE, 0x30, ac, 2, resp, &n, 0) || n != 5) return false;
    if ((resp[0] ^ resp[1] ^ resp[2] ^ resp[3]) != resp[4]) return false;
    if (resp[0] == 0x88) return false;  /* 7/10-byte UID not supported */

    uint8_t sel[9] = { 0x93, 0x70, resp[0], resp[1], resp[2], resp[3], resp[4] };
    if (!rc_crc(sel, 7, &sel[7])) return false;

    uint8_t sak[3];
    n = sizeof(sak);
    if (!rc_comm(CMD_TRANSCEIVE, 0x30, sel, 9, sak, &n, 0) || n != 3) return false;

    memcpy(uid, resp, 4);
    return true;
}

static bool picc_auth(uint8_t block, const uint8_t key[6], const uint8_t uid[4])
{
    uint8_t buf[12] = { 0x60, block };  /* 0x60 = Key A */
    memcpy(&buf[2], key, 6);
    memcpy(&buf[8], uid, 4);
    if (!rc_comm(CMD_MFAUTHENT, 0x10, buf, sizeof(buf), NULL, NULL, 0)) {
        ESP_LOGW(TAG, "Authentication failed (block %d)", block);
        return false;
    }
    return (rc_read(REG_STATUS2) & 0x08) != 0;   /* MFCrypto1On */
}

static bool picc_read(uint8_t block, uint8_t out[16])
{
    uint8_t buf[4] = { 0x30, block };
    if (!rc_crc(buf, 2, &buf[2])) return false;

    uint8_t rx[18];
    uint8_t n = sizeof(rx);
    if (!rc_comm(CMD_TRANSCEIVE, 0x30, buf, 4, rx, &n, 0) || n != 18) {
        ESP_LOGW(TAG, "Read failed (block %d)", block);
        return false;
    }
    memcpy(out, rx, 16);
    return true;
}

/* Equivalent of PICC_HaltA() + PCD_StopCrypto1() */
static void finish_card(void)
{
    uint8_t buf[4] = { 0x50, 0x00 };
    if (rc_crc(buf, 2, &buf[2])) {
        rc_comm(CMD_TRANSCEIVE, 0x30, buf, 4, NULL, NULL, 0); /* timeout is expected */
    }
    rc_clr_bits(REG_STATUS2, 0x08);
}

/* ======================================================================
 *  Application
 * ====================================================================== */
static uint8_t get_data_block(uint8_t index)
{
    uint8_t block = FIRST_BLOCK;
    while (index > 0) {
        block++;
        if (block % 4 != 3) index--;    /* skip sector trailers */
    }
    return block;
}

void app_main(void)
{
    buzzer_init();
    lcd_init();
    rc_init();

    uint8_t key[6];
    memset(key, 0xFF, sizeof(key));

    show_lcd("STUDENT ID", "Scan your card");
    ESP_LOGI(TAG, "Student RFID reader ready.");

    while (1) {
        uint8_t uid[4];

        if (!picc_request() || !picc_select(uid)) {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        char    student_name[17] = { 0 };
        uint8_t name_len = 0;
        bool    found_separator = false;
        bool    read_error = false;
        bool    end_of_text = false;
        int     current_sector = -1;

        for (uint8_t b = 0; b < MAX_BLOCKS; b++) {
            uint8_t block = get_data_block(b);

            if (block / 4 != current_sector) {          /* authenticate once per sector */
                if (!picc_auth(block, key, uid)) { read_error = true; break; }
                current_sector = block / 4;
            }

            uint8_t data[16];
            if (!picc_read(block, data)) { read_error = true; break; }

            for (uint8_t i = 0; i < 16; i++) {
                char c = (char)data[i];
                if (c == '|')  { found_separator = true; break; }
                if (c == '\0') { end_of_text = true;     break; }
                if (name_len < 16) student_name[name_len++] = c;
            }
            if (found_separator || end_of_text) break;
        }
        student_name[name_len] = '\0';

        if (read_error) {
            show_lcd("Read error", "Check card/key");
            beep_error();
        } else if (found_separator && name_len > 0) {
            show_lcd(student_name, "Welcome!");
            beep_welcome();
            ESP_LOGI(TAG, "Welcome, %s", student_name);
        } else {
            show_lcd("Invalid student", "Check card data");
            beep_error();
            ESP_LOGW(TAG, "Invalid biography format.");
        }

        finish_card();

        vTaskDelay(pdMS_TO_TICKS(2500));
        show_lcd("STUDENT ID", "Scan your card");
    }
}
