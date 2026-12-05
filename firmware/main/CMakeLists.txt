idf_component_register(SRCS "main.c" "board.c" "display.c" "inputs.c" "net.c" "web.c" "ble_media.c" "ha.c" "ha_model.c" "ha_menu.c" "widgets.c" "leds.c" "pc.c" "ui.c" "fonts.c"
                       INCLUDE_DIRS "."
                       # Schrift (SIL OFL) liegt der LVGL-Komponente bei
                       EMBED_FILES "../managed_components/lvgl__lvgl/tests/src/test_files/fonts/Montserrat-Bold.ttf"
                       REQUIRES esp_driver_gpio esp_driver_spi esp_driver_ledc esp_driver_pcnt esp_lcd app_update esp_psram esp_system
                                esp_wifi esp_netif esp_event esp_http_server nvs_flash esp_timer esp_hw_support
                                bootloader_support esp_app_format bt esp_hid nvs_flash mbedtls
                                espressif__cjson espressif__esp_websocket_client)
