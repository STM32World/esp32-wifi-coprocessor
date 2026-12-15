# esplib.cmake - the Wi-Fi host library for Pico SDK projects.
#
# include() this after pico_sdk_init(), then link one of:
#   esplib_esp_hosted   ESP-Hosted (needs lwIP and the application's lwipopts.h)
#   esplib_esp_at       ESP-AT
# Both bring the common bench code and this port. They are INTERFACE
# libraries (the Pico SDK way), so the sources build with the application's
# own flags and include paths.

set(ESPLIB_DIR ${CMAKE_CURRENT_LIST_DIR}/../..)

add_library(esplib_rp2350 INTERFACE)
target_sources(esplib_rp2350 INTERFACE
    ${ESPLIB_DIR}/port/rp2350/wifi_port_rp2350.c
    ${ESPLIB_DIR}/common/bench.c
)
target_include_directories(esplib_rp2350 INTERFACE
    ${ESPLIB_DIR}/port
    ${ESPLIB_DIR}/port/rp2350
    ${ESPLIB_DIR}/common
)
target_link_libraries(esplib_rp2350 INTERFACE
    pico_stdlib
    pico_unique_id
    hardware_spi
    hardware_dma
)

add_library(esplib_esp_hosted INTERFACE)
target_sources(esplib_esp_hosted INTERFACE
    ${ESPLIB_DIR}/esp_hosted/esp_spi.c
    ${ESPLIB_DIR}/esp_hosted/esp_host.c
    ${ESPLIB_DIR}/esp_hosted/esp_rpc.c
    ${ESPLIB_DIR}/esp_hosted/pb.c
    ${ESPLIB_DIR}/esp_hosted/wifi_sta.c
    ${ESPLIB_DIR}/esp_hosted/wifi_netif.c
)
target_include_directories(esplib_esp_hosted INTERFACE ${ESPLIB_DIR}/esp_hosted)
target_link_libraries(esplib_esp_hosted INTERFACE esplib_rp2350)

add_library(esplib_esp_at INTERFACE)
target_sources(esplib_esp_at INTERFACE
    ${ESPLIB_DIR}/esp_at/at_spi.c
    ${ESPLIB_DIR}/esp_at/at_client.c
    ${ESPLIB_DIR}/esp_at/wifi_at.c
)
target_include_directories(esplib_esp_at INTERFACE ${ESPLIB_DIR}/esp_at)
target_link_libraries(esplib_esp_at INTERFACE esplib_rp2350)
