#include "lcd_i2c.h"
#include "pico/stdlib.h"
#include "hardware/i2c.h"
#include <string.h>

#define LCD_I2C i2c0
#define LCD_SDA 0
#define LCD_SCL 1

static uint8_t lcd_addr = 0x27;
static bool lcd_ok = false;
static uint8_t backlight = 0x08;

static bool lcd_write_byte(uint8_t data)
{
    int r = i2c_write_blocking(LCD_I2C, lcd_addr, &data, 1, false);
    return r == 1;
}

static void lcd_pulse(uint8_t data)
{
    lcd_write_byte(data | 0x04 | backlight);
    sleep_us(1);
    lcd_write_byte((data & ~0x04) | backlight);
    sleep_us(50);
}

static void lcd_write4(uint8_t nibble, uint8_t rs)
{
    uint8_t data = (nibble & 0xF0) | backlight | (rs ? 0x01 : 0x00);
    lcd_write_byte(data);
    lcd_pulse(data);
}

static void lcd_send(uint8_t value, uint8_t rs)
{
    lcd_write4(value & 0xF0, rs);
    lcd_write4((value << 4) & 0xF0, rs);
}

static void lcd_cmd(uint8_t cmd)
{
    if (!lcd_ok) return;
    lcd_send(cmd, 0);
    if (cmd == 0x01 || cmd == 0x02) sleep_ms(2);
}

static void lcd_data(uint8_t data)
{
    if (!lcd_ok) return;
    lcd_send(data, 1);
}

bool lcd_is_present(void)
{
    return lcd_ok;
}

void lcd_init_board(void)
{
    i2c_init(LCD_I2C, 100 * 1000);
    gpio_set_function(LCD_SDA, GPIO_FUNC_I2C);
    gpio_set_function(LCD_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(LCD_SDA);
    gpio_pull_up(LCD_SCL);

    sleep_ms(50);

    uint8_t test = 0;
    if (i2c_write_blocking(LCD_I2C, 0x27, &test, 1, false) == 1)
    {
        lcd_addr = 0x27;
        lcd_ok = true;
    }
    else if (i2c_write_blocking(LCD_I2C, 0x3F, &test, 1, false) == 1)
    {
        lcd_addr = 0x3F;
        lcd_ok = true;
    }
    else
    {
        lcd_ok = false;
        return;
    }

    sleep_ms(50);
    lcd_write4(0x30, 0);
    sleep_ms(5);
    lcd_write4(0x30, 0);
    sleep_us(150);
    lcd_write4(0x30, 0);
    sleep_us(150);
    lcd_write4(0x20, 0);

    lcd_cmd(0x28);
    lcd_cmd(0x0C);
    lcd_cmd(0x06);
    lcd_clear();
}

void lcd_clear(void)
{
    lcd_cmd(0x01);
}

void lcd_set_cursor(uint8_t col, uint8_t row)
{
    uint8_t offsets[] = {0x00, 0x40};
    lcd_cmd(0x80 | (col + offsets[row ? 1 : 0]));
}

void lcd_print(const char *s)
{
    if (!lcd_ok) return;
    while (*s)
    {
        lcd_data((uint8_t)*s++);
    }
}

static void lcd_print_fixed(const char *s)
{
    uint8_t i = 0;
    while (*s && i < 16)
    {
        lcd_data((uint8_t)*s++);
        i++;
    }
    while (i < 16)
    {
        lcd_data(' ');
        i++;
    }
}

void lcd_print_2(const char *line1, const char *line2)
{
    if (!lcd_ok) return;
    lcd_set_cursor(0, 0);
    lcd_print_fixed(line1);
    lcd_set_cursor(0, 1);
    lcd_print_fixed(line2);
}
