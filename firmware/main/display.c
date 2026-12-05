#include "display.h"
#include "board_pins.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_lcd_gc9a01.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lvgl_port.h"

#define LCD_HOST   SPI2_HOST
#define LCD_SIZE   240
#define LCD_LINES  24                 // Zeichenpuffer: ein Zehntel des Bildes
#define LCD_HZ     (20 * 1000 * 1000) // wie die Originalfirmware
#define BL_MAX     ((1 << 13) - 1)    // 13 Bit, 5 kHz wie das Original

static const char *TAG = "display";
static bool backlight_ready;

void backlight_set(uint8_t percent)
{
    if (!backlight_ready) {
        return;
    }
    if (percent > 100) {
        percent = 100;
    }
    ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, BL_MAX * percent / 100));
    ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0));
}

static esp_err_t backlight_init(void)
{
    if (PIN_LCD_BL == GPIO_NUM_NC) {
        return ESP_OK;
    }
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_num = LEDC_TIMER_1,
        .duty_resolution = LEDC_TIMER_13_BIT,
        .freq_hz = 5000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "Timer");
    const ledc_channel_config_t channel = {
        .gpio_num = PIN_LCD_BL,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_1,
        .duty = 0,
    };
    ESP_RETURN_ON_ERROR(ledc_channel_config(&channel), TAG, "Kanal");
    backlight_ready = true;
    return ESP_OK;
}

esp_err_t display_init(lv_display_t **out)
{
    ESP_RETURN_ON_ERROR(backlight_init(), TAG, "Beleuchtung");

    const spi_bus_config_t bus = {
        .sclk_io_num = PIN_LCD_SCLK,
        .mosi_io_num = PIN_LCD_MOSI,
        .miso_io_num = -1,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = LCD_SIZE * LCD_LINES * 2,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(LCD_HOST, &bus, SPI_DMA_CH_AUTO), TAG, "SPI");

    esp_lcd_panel_io_handle_t io;
    const esp_lcd_panel_io_spi_config_t io_cfg = GC9A01_PANEL_IO_SPI_CONFIG(PIN_LCD_CS, PIN_LCD_DC, NULL, NULL);
    esp_lcd_panel_io_spi_config_t io_slow = io_cfg;
    io_slow.pclk_hz = LCD_HZ;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi(LCD_HOST, &io_slow, &io), TAG, "Panel-IO");

    esp_lcd_panel_handle_t panel;
    const esp_lcd_panel_dev_config_t dev = {
        .reset_gpio_num = PIN_LCD_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR,
        .bits_per_pixel = 16,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_gc9a01(io, &dev, &panel), TAG, "GC9A01");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(panel), TAG, "Reset");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(panel), TAG, "Init");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_invert_color(panel, true), TAG, "Invertierung");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(panel, true), TAG, "Einschalten");

    lvgl_port_cfg_t port = ESP_LVGL_PORT_INIT_CONFIG();
    port.task_stack = 16384; // Schrift-Rasterung braucht mehr Stapel
    ESP_RETURN_ON_ERROR(lvgl_port_init(&port), TAG, "LVGL");
    const lvgl_port_display_cfg_t disp = {
        .io_handle = io,
        .panel_handle = panel,
        .buffer_size = LCD_SIZE * LCD_LINES,
        .double_buffer = false,
        .hres = LCD_SIZE,
        .vres = LCD_SIZE,
        .color_format = LV_COLOR_FORMAT_RGB565,
        .rotation = { .mirror_x = true },
        .flags = { .buff_dma = true, .swap_bytes = true },
    };
    *out = lvgl_port_add_disp(&disp);
    return *out ? ESP_OK : ESP_FAIL;
}
