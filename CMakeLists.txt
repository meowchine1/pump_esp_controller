# The following lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.5)
 #set($ENV{ESP_ROM_ELF_DIR} "C:\Espressif\tools\esp-rom-elfs\20241011\")
include($ENV{IDF_PATH}/tools/cmake/project.cmake
	#	$ENV{ESP_ROM_ELF_DIR}C:/Espressif/tools/esp-rom-elfs/20241011/
)
#set(EXTRA_COMPONENT_DIRS $ENV{IDF_PATH}/components/esp_ping)

project(pump)
