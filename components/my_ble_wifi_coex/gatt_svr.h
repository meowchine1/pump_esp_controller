// Copyright 2015-2020 The Apache Software Foundation
// Modifications Copyright 2017-2020 Espressif Systems (Shanghai) CO., LTD.
//
// Portions of this software were developed at Runtime Inc, copyright 2015.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#ifndef H_BLEPRPH_
#define H_BLEPRPH_

 
 
#ifdef __cplusplus
extern "C" {
#endif
//#pragma once
/*#include "esp_nimble_hci.h"
#include "nimble/nimble_npl.h"
#include "modlog/modlog.h"*/
#include "host/ble_uuid.h"
#include "pump_data.h"
#include <stdbool.h>
struct ble_hs_cfg;
struct ble_gatt_register_ctxt;

extern const ble_uuid128_t uuid_pump_data_svc;/* =
	BLE_UUID128_INIT(0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
					 0x00, 0x00, 0x00, 0x00, 0x00, 0x01);*/

extern const ble_uuid128_t uuid_pump_data_ch; /*=
	BLE_UUID128_INIT(0x02, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
					 0x00, 0x00, 0x00, 0x00, 0x00, 0x01);*/

extern const ble_uuid128_t uuid_button_state_ch; /*=
	BLE_UUID128_INIT(0x04, 0x04, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
					 0x00, 0x00, 0x00, 0x00, 0x00, 0x01);*/
extern uint16_t pump_data_conn_handle;
/** GATT server. */
#define GATT_SVR_SVC_ALERT_UUID 0x1811
void send_pumpData_bleNotify(volatile UiData_t *uidata);
void send_pumpData_bleRead(volatile UiData_t *uidata);
void gatt_svr_register_cb(struct ble_gatt_register_ctxt *ctxt, void *arg);
int gatt_svr_init(void);
void ble_button_callback(uint16_t  button_state);
#ifdef __cplusplus
}
#endif

#endif
