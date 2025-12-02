/*
 * my_ota.h
 *
 *  Created on: 7 окт. 2025 г.
 *      Author: katev
 */

#ifdef __cplusplus
extern "C" {
#endif

#pragma once

#include <stdbool.h>
#include <stdio.h>

#include "esp_ota_ops.h"
#include "esp_partition.h"

bool download_firmware_to_spiffs();

#ifdef __cplusplus
}
#endif
