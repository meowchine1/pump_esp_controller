# See the build system documentation in IDF programming guide
# for more information about component CMakeLists.txt files.

#file(GLOB_RECURSE SRC_UI ${CMAKE_SOURCE_DIR} "ui/*.c")
file(GLOB_RECURSE SRC_UI "ui/*.c")

set(requires
	my_ble_wifi_coex
	my_http
	#esp_stubs 
    esp_event 
    esp-tls
    esp_system
    my_lte
    logger
    #esp_http_client 
    #protocol_examples_common 
    #nvs_flash 
    #esp_ping 
    #esp_netif 
    #lwip
    esp_psram
    spiffs
    lvgl__lvgl
    #espressif__esp_lvgl_port 
    #vitoralho__lvgl_esp32_drivers
    Adafruit_DAP
    tb_metadata
    net_http
)

idf_build_get_property(target IDF_TARGET)

#if(${target} STREQUAL "linux")
#    list(APPEND requires esp_stubs esp_event esp-tls esp_http_client protocol_examples_common nvs_flash esp_ping esp_netif lwip)
#endif()

idf_component_register(
    SRCS   "main.cpp" "aspep.c" "my_gpio.c" "disp_proc.c" "data_proc.c" "charts.c" "LGFX.cpp" ${SRC_UI}   # 
    #	       list the source files of this component      
    INCLUDE_DIRS   "."   "ui"   # optional, add here public include directories    
    PRIV_INCLUDE_DIRS   # optional, add here private include directories
    REQUIRES   ${requires}         # optional, list the public requirements (component names)
    PRIV_REQUIRES    "esp_wifi" "bt" "lovyan03__lovyangfx" # optional, list the private requirements
)
