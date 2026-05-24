#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "pico/stdlib.h"
#include "hardware/adc.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "tusb.h"

#include "usb_descriptors.h"
#include "lcd_i2c.h"

#ifndef PLAYER_ID
#define PLAYER_ID 1
#endif

#define LCD_SDA_PIN 0
#define LCD_SCL_PIN 1

#define PIN_MENU_UP       2
#define PIN_MENU_DOWN     3
#define PIN_MENU_LEFT     4
#define PIN_MENU_RIGHT    5
#define PIN_MENU_SELECT   6

#define PIN_KEY_6         7
#define PIN_KEY_7         8

#define PIN_KEY_A         9
#define PIN_KEY_B         10
#define PIN_KEY_C         11
#define PIN_KEY_D         12
#define PIN_KEY_E         13
#define PIN_KEY_F         14
#define PIN_KEY_G         15
#define PIN_KEY_H         16

#define PIN_KEY_8         17
#define PIN_KEY_9         18
#define PIN_KEY_0         19

#define PIN_ACTIVE        20

#define PIN_KEY_I         21
#define PIN_KEY_J         22
#define PIN_KEY_K         28

#define ADC_X_GPIO        26
#define ADC_Y_GPIO        27
#define ADC_X_CH          0
#define ADC_Y_CH          1

#define CONFIG_MAGIC      0x47544142u
#define FLASH_TARGET_OFFSET (PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE)

#define LONG_PRESS_MS     3000
#define MENU_TIMEOUT_MS   10000

#define HID_KEY_A         0x04
#define HID_KEY_B         0x05
#define HID_KEY_C         0x06
#define HID_KEY_D         0x07
#define HID_KEY_E         0x08
#define HID_KEY_F         0x09
#define HID_KEY_G         0x0A
#define HID_KEY_H         0x0B
#define HID_KEY_I         0x0C
#define HID_KEY_J         0x0D
#define HID_KEY_K         0x0E
#define HID_KEY_1         0x1E
#define HID_KEY_2         0x1F
#define HID_KEY_3         0x20
#define HID_KEY_4         0x21
#define HID_KEY_5         0x22
#define HID_KEY_6         0x23
#define HID_KEY_7         0x24
#define HID_KEY_8         0x25
#define HID_KEY_9         0x26
#define HID_KEY_0         0x27

typedef struct
{
    uint32_t magic;
    uint16_t x_left;
    uint16_t x_right;
    uint16_t y_top;
    uint16_t y_bottom;
    uint8_t filter_level; // 0=AZ, 1=ORTA, 2=YUKSEK
    uint8_t reserved[3];
} config_t;

typedef enum
{
    UI_HOME = 0,
    UI_MENU,
    UI_CALIB,
    UI_BUTTON_TEST,
    UI_AIM_TEST,
    UI_FILTER
} ui_state_t;

typedef struct
{
    uint8_t pin;
    uint8_t key;
    const char *label;
} key_map_t;

static const key_map_t key_map[] =
{
    {PIN_MENU_UP,     HID_KEY_1, "GP2=1"},
    {PIN_MENU_DOWN,   HID_KEY_2, "GP3=2"},
    {PIN_MENU_LEFT,   HID_KEY_3, "GP4=3"},
    {PIN_MENU_RIGHT,  HID_KEY_4, "GP5=4"},
    {PIN_MENU_SELECT, HID_KEY_5, "GP6=5"},
    {PIN_KEY_6,       HID_KEY_6, "GP7=6"},
    {PIN_KEY_7,       HID_KEY_7, "GP8=7"},
    {PIN_KEY_8,       HID_KEY_8, "GP17=8"},
    {PIN_KEY_9,       HID_KEY_9, "GP18=9"},
    {PIN_KEY_0,       HID_KEY_0, "GP19=0"},
    {PIN_KEY_A,       HID_KEY_A, "GP9=A"},
    {PIN_KEY_B,       HID_KEY_B, "GP10=B"},
    {PIN_KEY_C,       HID_KEY_C, "GP11=C"},
    {PIN_KEY_D,       HID_KEY_D, "GP12=D"},
    {PIN_KEY_E,       HID_KEY_E, "GP13=E"},
    {PIN_KEY_F,       HID_KEY_F, "GP14=F"},
    {PIN_KEY_G,       HID_KEY_G, "GP15=G"},
    {PIN_KEY_H,       HID_KEY_H, "GP16=H"},
    {PIN_KEY_I,       HID_KEY_I, "GP21=I"},
    {PIN_KEY_J,       HID_KEY_J, "GP22=J"},
    {PIN_KEY_K,       HID_KEY_K, "GP28=K"},
};

static config_t cfg;
static ui_state_t ui_state = UI_HOME;
static uint8_t menu_index = 0;
static uint8_t cal_step = 0;
static uint16_t cal_x[4];
static uint16_t cal_y[4];
static uint8_t button_test_index = 0;
static uint8_t filter_temp = 1;

static uint16_t last_abs_x = 16384;
static uint16_t last_abs_y = 16384;
static uint32_t last_ui_action = 0;
static uint32_t select_press_start = 0;
static bool select_was_down = false;
static bool keyboard_released = true;
static bool send_mouse_next = true;
static bool usb_attached = true;
static bool was_active = false;
static uint32_t usb_change_time = 0;

static bool old_up = false, old_down = false, old_left = false, old_right = false, old_select = false, old_back = false;

static void setup_pin(uint pin)
{
    gpio_init(pin);
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);
}

static bool pressed(uint pin)
{
    return !gpio_get(pin);
}

static bool edge(bool now, bool *old)
{
    bool e = now && !(*old);
    *old = now;
    if (e) last_ui_action = to_ms_since_boot(get_absolute_time());
    return e;
}

static uint16_t adc_avg(uint ch, uint samples)
{
    adc_select_input(ch);
    uint32_t sum = 0;

    for (uint i = 0; i < samples; i++)
    {
        sum += adc_read();
        sleep_us(80);
    }

    return (uint16_t)(sum / samples);
}

static uint16_t map_adc(uint16_t v, uint16_t a, uint16_t b)
{
    if (a == b) return 16384;

    if (a < b)
    {
        if (v < a) v = a;
        if (v > b) v = b;
        return (uint16_t)(((uint32_t)(v - a) * 32767u) / (uint32_t)(b - a));
    }
    else
    {
        if (v > a) v = a;
        if (v < b) v = b;
        return (uint16_t)(((uint32_t)(a - v) * 32767u) / (uint32_t)(a - b));
    }
}

static uint16_t filter_axis(uint16_t oldv, uint16_t newv)
{
    uint16_t dead;
    uint16_t keep;

    if (cfg.filter_level == 0)
    {
        dead = 45;
        keep = 45;
    }
    else if (cfg.filter_level == 1)
    {
        dead = 120;
        keep = 70;
    }
    else
    {
        dead = 240;
        keep = 86;
    }

    int diff = (int)newv - (int)oldv;

    if (diff > -(int)dead && diff < (int)dead)
    {
        return oldv;
    }

    return (uint16_t)(((uint32_t)oldv * keep + (uint32_t)newv * (100u - keep)) / 100u);
}

static void config_defaults(void)
{
    cfg.magic = CONFIG_MAGIC;
    cfg.x_left = 250;
    cfg.x_right = 3850;
    cfg.y_top = 250;
    cfg.y_bottom = 3850;
    cfg.filter_level = 1;
}

static void config_load(void)
{
    const config_t *flash_cfg = (const config_t *)(XIP_BASE + FLASH_TARGET_OFFSET);

    if (flash_cfg->magic == CONFIG_MAGIC)
    {
        cfg = *flash_cfg;
        if (cfg.filter_level > 2) cfg.filter_level = 1;
    }
    else
    {
        config_defaults();
    }
}

static void config_save(void)
{
    uint8_t sector[FLASH_SECTOR_SIZE];
    memset(sector, 0xFF, sizeof(sector));
    memcpy(sector, &cfg, sizeof(cfg));

    uint32_t ints = save_and_disable_interrupts();
    flash_range_erase(FLASH_TARGET_OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(FLASH_TARGET_OFFSET, sector, FLASH_PAGE_SIZE);
    restore_interrupts(ints);
}

static void lcd_home(void)
{
#if PLAYER_ID == 1
    lcd_print_2("GT ARCADE", "PLAYER 1");
#else
    lcd_print_2("GT ARCADE", "PLAYER 2");
#endif
}

static void enter_home(void)
{
    ui_state = UI_HOME;
    lcd_home();
}

static void enter_menu(void)
{
    ui_state = UI_MENU;
    menu_index = 0;
    last_ui_action = to_ms_since_boot(get_absolute_time());
    lcd_print_2("MENU", "KALIBRASYON");
}

static void release_keyboard(void)
{
    if (tud_hid_ready())
    {
        uint8_t empty[6] = {0};
        tud_hid_keyboard_report(REPORT_ID_KEYBOARD, 0, empty);
        keyboard_released = true;
    }
}

static void render_menu(void)
{
    static const char *items[] =
    {
        "KALIBRASYON",
        "BUTON TESTI",
        "NISANGAH TEST",
        "TITRESIM AZALT",
        "CIKIS"
    };

    char line1[17];
    snprintf(line1, sizeof(line1), "MENU %u/5", (unsigned)(menu_index + 1));
    lcd_print_2(line1, items[menu_index]);
}

static void render_filter(void)
{
    static const char *lvl[] = {"AZ", "ORTA", "YUKSEK"};
    char line2[17];
    snprintf(line2, sizeof(line2), "SEVIYE:%s", lvl[filter_temp]);
    lcd_print_2("TITRESIM AZALT", line2);
}

static void render_button_test(void)
{
    char line1[17];
    const key_map_t *k = &key_map[button_test_index];
    snprintf(line1, sizeof(line1), "TEST %s", k->label);
    lcd_print_2(line1, pressed(k->pin) ? "BASILDI" : "BASILMADI");
}

static void render_aim_test(void)
{
    uint16_t x = adc_avg(ADC_X_CH, 4);
    uint16_t y = adc_avg(ADC_Y_CH, 4);
    char line1[17];
    char line2[17];
    snprintf(line1, sizeof(line1), "X:%4u Y:%4u", x, y);
    snprintf(line2, sizeof(line2), "SISTEM:%s", pressed(PIN_ACTIVE) ? "AKTIF" : "PASIF");
    lcd_print_2(line1, line2);
}

static void render_calib(void)
{
    static const char *steps[] =
    {
        "SOL USTE CEVIR",
        "SAG USTE CEVIR",
        "SAG ALTA CEVIR",
        "SOL ALTA CEVIR"
    };
    lcd_print_2(steps[cal_step], "GP6 KAYDET");
}

static void ui_select_action(void)
{
    if (ui_state == UI_MENU)
    {
        if (menu_index == 0)
        {
            ui_state = UI_CALIB;
            cal_step = 0;
            render_calib();
        }
        else if (menu_index == 1)
        {
            ui_state = UI_BUTTON_TEST;
            button_test_index = 0;
            render_button_test();
        }
        else if (menu_index == 2)
        {
            ui_state = UI_AIM_TEST;
            render_aim_test();
        }
        else if (menu_index == 3)
        {
            ui_state = UI_FILTER;
            filter_temp = cfg.filter_level;
            render_filter();
        }
        else
        {
            enter_home();
        }
    }
    else if (ui_state == UI_CALIB)
    {
        cal_x[cal_step] = adc_avg(ADC_X_CH, 16);
        cal_y[cal_step] = adc_avg(ADC_Y_CH, 16);

        cal_step++;

        if (cal_step >= 4)
        {
            cfg.x_left = (uint16_t)(((uint32_t)cal_x[0] + cal_x[3]) / 2u);
            cfg.x_right = (uint16_t)(((uint32_t)cal_x[1] + cal_x[2]) / 2u);
            cfg.y_top = (uint16_t)(((uint32_t)cal_y[0] + cal_y[1]) / 2u);
            cfg.y_bottom = (uint16_t)(((uint32_t)cal_y[2] + cal_y[3]) / 2u);
            config_save();
            lcd_print_2("KALIBRASYON", "KAYDEDILDI");
            sleep_ms(700);
            enter_home();
        }
        else
        {
            render_calib();
        }
    }
    else if (ui_state == UI_FILTER)
    {
        cfg.filter_level = filter_temp;
        config_save();
        lcd_print_2("TITRESIM", "KAYDEDILDI");
        sleep_ms(700);
        enter_home();
    }
}

static void ui_task(void)
{
    uint32_t now = to_ms_since_boot(get_absolute_time());

    bool up = pressed(PIN_MENU_UP);
    bool down = pressed(PIN_MENU_DOWN);
    bool left = pressed(PIN_MENU_LEFT);
    bool right = pressed(PIN_MENU_RIGHT);
    bool sel = pressed(PIN_MENU_SELECT);
    bool back = pressed(PIN_KEY_7); // GP8

    if (ui_state == UI_HOME)
    {
        if (!pressed(PIN_ACTIVE))
        {
            if (sel && !select_was_down)
            {
                select_press_start = now;
            }

            if (sel && select_press_start && (now - select_press_start >= LONG_PRESS_MS))
            {
                enter_menu();
                select_press_start = 0;
            }
        }

        select_was_down = sel;
        old_up = up; old_down = down; old_left = left; old_right = right; old_select = sel; old_back = back;
        return;
    }

    if (now - last_ui_action >= MENU_TIMEOUT_MS)
    {
        lcd_print_2("KAYDEDILMEDI", "ANA EKRAN");
        sleep_ms(600);
        enter_home();
        return;
    }

    if (edge(back, &old_back))
    {
        enter_home();
        return;
    }

    bool need_render = false;

    if (ui_state == UI_MENU)
    {
        if (edge(up, &old_up))
        {
            menu_index = (menu_index == 0) ? 4 : menu_index - 1;
            need_render = true;
        }
        if (edge(down, &old_down))
        {
            menu_index = (menu_index + 1) % 5;
            need_render = true;
        }
        if (edge(sel, &old_select))
        {
            ui_select_action();
            return;
        }
        if (need_render) render_menu();
    }
    else if (ui_state == UI_BUTTON_TEST)
    {
        if (edge(up, &old_up))
        {
            button_test_index = (button_test_index == 0) ? (sizeof(key_map)/sizeof(key_map[0]) - 1) : button_test_index - 1;
            need_render = true;
        }
        if (edge(down, &old_down))
        {
            button_test_index = (button_test_index + 1) % (sizeof(key_map)/sizeof(key_map[0]));
            need_render = true;
        }
        static uint32_t last_bt_render = 0;
        if (need_render || now - last_bt_render > 150)
        {
            last_bt_render = now;
            render_button_test();
        }
    }
    else if (ui_state == UI_AIM_TEST)
    {
        static uint32_t last_aim_render = 0;
        if (now - last_aim_render > 150)
        {
            last_aim_render = now;
            render_aim_test();
        }
    }
    else if (ui_state == UI_FILTER)
    {
        if (edge(left, &old_left))
        {
            if (filter_temp > 0) filter_temp--;
            render_filter();
        }
        if (edge(right, &old_right))
        {
            if (filter_temp < 2) filter_temp++;
            render_filter();
        }
        if (edge(sel, &old_select))
        {
            ui_select_action();
            return;
        }
    }
    else if (ui_state == UI_CALIB)
    {
        if (edge(sel, &old_select))
        {
            ui_select_action();
            return;
        }
    }

    old_up = up; old_down = down; old_left = left; old_right = right; old_select = sel; old_back = back;
}

static void send_keyboard_report(void)
{
    if (!tud_hid_ready()) return;

    uint8_t keycode[6] = {0};
    uint8_t n = 0;

    if (ui_state == UI_HOME && pressed(PIN_ACTIVE))
    {
        for (uint8_t i = 0; i < sizeof(key_map) / sizeof(key_map[0]); i++)
        {
            if (pressed(key_map[i].pin) && n < 6)
            {
                keycode[n++] = key_map[i].key;
            }
        }
    }

    tud_hid_keyboard_report(REPORT_ID_KEYBOARD, 0, keycode);
    keyboard_released = (n == 0);
}

static void send_absolute_mouse_report(void)
{
    if (!tud_hid_ready()) return;

    if (!(ui_state == UI_HOME && pressed(PIN_ACTIVE)))
    {
        return;
    }

    uint16_t rawx = adc_avg(ADC_X_CH, 12);
    uint16_t rawy = adc_avg(ADC_Y_CH, 12);

    uint16_t x = map_adc(rawx, cfg.x_left, cfg.x_right);
    uint16_t y = map_adc(rawy, cfg.y_top, cfg.y_bottom);

    x = filter_axis(last_abs_x, x);
    y = filter_axis(last_abs_y, y);

    last_abs_x = x;
    last_abs_y = y;

    uint8_t report[5];
    report[0] = 0x00; // mouse buttons are intentionally disabled; game buttons are keyboard 1-0/A-K
    report[1] = x & 0xFF;
    report[2] = x >> 8;
    report[3] = y & 0xFF;
    report[4] = y >> 8;

    tud_hid_report(REPORT_ID_ABS_MOUSE, report, sizeof(report));
}

static bool system_active(void)
{
    return (ui_state == UI_HOME && pressed(PIN_ACTIVE));
}

static void usb_gate_task(void)
{
    // GP20 sistem aktif/pasif anahtarıdır.
    // Pasifken USB HID tamamen ayrılır; böylece normal PC mouse kesin serbest kalır.
    uint32_t now = to_ms_since_boot(get_absolute_time());
    bool active = system_active();

    if (active != was_active)
    {
        usb_change_time = now;
        was_active = active;
    }

    // Çok hızlı tak-çıkar etkisini önlemek için küçük gecikme.
    if (now - usb_change_time < 80)
    {
        return;
    }

    if (!active && usb_attached)
    {
        if (!keyboard_released)
        {
            release_keyboard();
        }
        tud_disconnect();
        usb_attached = false;
    }
    else if (active && !usb_attached)
    {
        tud_connect();
        usb_attached = true;
        send_mouse_next = true;
    }
}

static void hid_task(void)
{
    static uint32_t last = 0;
    uint32_t now = to_ms_since_boot(get_absolute_time());

    if (now - last < 3) return;
    last = now;

    if (!system_active() || !usb_attached)
    {
        if (!keyboard_released && usb_attached)
        {
            release_keyboard();
        }
        return;
    }

    if (send_mouse_next)
    {
        send_absolute_mouse_report();
    }
    else
    {
        send_keyboard_report();
    }

    send_mouse_next = !send_mouse_next;
}

int main(void)
{
    stdio_init_all();

    config_load();

    adc_init();
    adc_gpio_init(ADC_X_GPIO);
    adc_gpio_init(ADC_Y_GPIO);

    setup_pin(PIN_MENU_UP);
    setup_pin(PIN_MENU_DOWN);
    setup_pin(PIN_MENU_LEFT);
    setup_pin(PIN_MENU_RIGHT);
    setup_pin(PIN_MENU_SELECT);

    setup_pin(PIN_KEY_6);
    setup_pin(PIN_KEY_7);
    setup_pin(PIN_KEY_A);
    setup_pin(PIN_KEY_B);
    setup_pin(PIN_KEY_C);
    setup_pin(PIN_KEY_D);
    setup_pin(PIN_KEY_E);
    setup_pin(PIN_KEY_F);
    setup_pin(PIN_KEY_G);
    setup_pin(PIN_KEY_H);
    setup_pin(PIN_KEY_8);
    setup_pin(PIN_KEY_9);
    setup_pin(PIN_KEY_0);
    setup_pin(PIN_ACTIVE);
    setup_pin(PIN_KEY_I);
    setup_pin(PIN_KEY_J);
    setup_pin(PIN_KEY_K);

    lcd_init_board();
    lcd_home();

    tusb_init();

    was_active = system_active();
    usb_attached = true;
    usb_change_time = to_ms_since_boot(get_absolute_time());

    // Cihaz açılırken GP20 basılı değilse çok kısa sonra USB HID ayrılır.
    // Normal PC mouse bu yüzden kilitlenmez.

    while (true)
    {
        tud_task();
        ui_task();
        usb_gate_task();
        hid_task();
    }

    return 0;
}

void tud_hid_set_report_cb(
    uint8_t instance,
    uint8_t report_id,
    hid_report_type_t report_type,
    uint8_t const *buffer,
    uint16_t bufsize
)
{
    (void)instance;
    (void)report_id;
    (void)report_type;
    (void)buffer;
    (void)bufsize;
}

uint16_t tud_hid_get_report_cb(
    uint8_t instance,
    uint8_t report_id,
    hid_report_type_t report_type,
    uint8_t *buffer,
    uint16_t reqlen
)
{
    (void)instance;
    (void)report_id;
    (void)report_type;
    (void)buffer;
    (void)reqlen;

    return 0;
}
