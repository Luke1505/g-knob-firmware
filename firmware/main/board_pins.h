// G-Knob View V104. Quelle und Sicherheitsgrad: docs/hardware.md
// Display, Beleuchtung, Drehknopf und vier Taster sind getestet, der Rest stammt aus dem Disassemblat.
#pragma once
#include "driver/gpio.h"

#define PIN_LCD_SCLK    GPIO_NUM_21
#define PIN_LCD_MOSI    GPIO_NUM_13
#define PIN_LCD_CS      GPIO_NUM_NC   // GPIO1 ist im Original die rote LED-Leitung (set_r), nicht frei fuer CS
#define PIN_LED_RED     GPIO_NUM_1
#define PIN_LCD_DC      GPIO_NUM_14
#define PIN_LCD_RST     GPIO_NUM_12
#define PIN_LCD_BL      GPIO_NUM_11   // an der Hardware bestaetigt

#define PIN_ENC_A       GPIO_NUM_7
#define PIN_ENC_B       GPIO_NUM_6
#define PIN_ENC_BTN     GPIO_NUM_NC   // Knopf ist nicht drueckbar

#define PIN_KEY1        GPIO_NUM_17   // oben links
#define PIN_KEY2        GPIO_NUM_18   // oben rechts
#define PIN_KEY3        GPIO_NUM_15   // unten links
#define PIN_KEY4        GPIO_NUM_0    // unten rechts; Boot-Pin: beim Einschalten gehalten = Download-Modus

#define PIN_I2C_SDA     GPIO_NUM_NC
#define PIN_I2C_SCL     GPIO_NUM_NC
#define PIN_LUX_ADC     GPIO_NUM_8    // ADC1 Kanal 7; Lichtsensor-Vermutung nicht bestaetigt (liest 0)

#define PIN_BLE_UART_TX GPIO_NUM_41
#define PIN_BLE_UART_RX GPIO_NUM_40

// Funktion nicht belegt: bleiben Eingang ohne Pull, nie als Ausgang treiben.
// 10 und 5 sind die Relais der Originalfirmware (gpio_config 4204d3c5). Die uebrigen sind LEDs und werden
// erst in leds.c eingerichtet.
#define PIN_RELAY_LIST  { 1, 4, 42, 19, 9, 20, 2, 3, 48, 38, 39, 45, 46, 5, 10 }
