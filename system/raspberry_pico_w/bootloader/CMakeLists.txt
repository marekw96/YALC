add_executable(RpiPicoW_Bootloader
    ${CMAKE_CURRENT_LIST_DIR}/main.cpp
    ${CMAKE_CURRENT_LIST_DIR}/inflate.c
    ${CMAKE_CURRENT_LIST_DIR}/../ota/OtaState.cpp
)

target_include_directories(RpiPicoW_Bootloader PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/../ota
)

target_link_libraries(RpiPicoW_Bootloader
    pico_stdlib
    hardware_flash
    hardware_watchdog
)

pico_add_linker_script_override_path(RpiPicoW_Bootloader
    ${CMAKE_CURRENT_LIST_DIR}/ld
    FILES pico_flash_region.ld
)

pico_enable_stdio_usb(RpiPicoW_Bootloader 0)
pico_enable_stdio_uart(RpiPicoW_Bootloader 0)
pico_add_extra_outputs(RpiPicoW_Bootloader)
