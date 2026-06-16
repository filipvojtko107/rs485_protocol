set(srcs 
    "globals.c"
    "rs485.c"
    "cobs.c"
    "protocol.c"
    "main.c")

idf_component_register(SRCS "${srcs}"
                    INCLUDE_DIRS "."
                    REQUIRES 
                        esp_driver_gpio
                        esp_timer
                        bootloader_support
                        esp_driver_uart 
)