# The following lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
set(ENV{ESP_ROM_ELF_DIR} "C:/Espressif/frameworks/esp-idf-v5.5.1/components/esp_rom/esp32s3")
#set(ENV{ESP_ROM_ELF_DIR} "C:/Espressif/tools/esp-rom-elfs/20241011/")
set(ESP_ROM_ELF_DIR "C:/Espressif/tools/esp-rom-elfs/20241011/")
cmake_minimum_required(VERSION 3.5)

# Читаем sdkconfig ДО include — это ключевой момент
file(STRINGS "${CMAKE_SOURCE_DIR}/sdkconfig" SDKCONFIG_LINES)

add_compile_options("-DLGFX_ENABLE_EVE=1") # ЖЕСТКО ВКЛЮЧАЕМ ПОДДЕРЖКУ FT813/EVE ВО ВСЕХ КОМПОНЕНТАХ

set(SPIRAM_QUAD FALSE)
foreach(line IN LISTS SDKCONFIG_LINES)
    if(line STREQUAL "CONFIG_SPIRAM_MODE_QUAD=y")
        set(SPIRAM_QUAD TRUE)
    endif()
endforeach()

if(SPIRAM_QUAD)
    set(PROJECT_NAME "pump_quad")
else()
    set(PROJECT_NAME "pump_octal")
endif()
add_compile_options(
    "-Wno-analyzer-null-dereference"
    "-Wno-analyzer-deref-before-check"
    "-Wno-analyzer-null-argument"
    "-Wno-analyzer-use-of-uninitialized-value"
    "-Wanalyzer-malloc-leak"
)

 #set($ENV{ESP_ROM_ELF_DIR} "C:\Espressif\tools\esp-rom-elfs\20241011\")
include($ENV{IDF_PATH}/tools/cmake/project.cmake
	#	$ENV{ESP_ROM_ELF_DIR}C:/Espressif/tools/esp-rom-elfs/20241011/
)
#set(EXTRA_COMPONENT_DIRS $ENV{IDF_PATH}/components/esp_ping)
# Читаем sdkconfig переменную
 

project(${PROJECT_NAME})
 
#
