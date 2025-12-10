/*
 * bleprph.c
 *
 *  Created on: 23 июн. 2025 г.
 *      Author: katev
 */

#include "../my_ble/bleprph.h"

#include <stdbool.h>

#include "esp_log.h"
#include "esp_log_timestamp.h"
#include "nvs_flash.h"
/* BLE */
#include "console/console.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"

/* WIFI */
#include "esp_event.h"
#include "esp_system.h"

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "lwip/err.h"
#include "lwip/inet.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "lwip/sys.h"
#include "ping/ping_sock.h"
#include <stdbool.h>
#include <string.h>

#include "../my_ble/gatt_svr.h"
// #include "../my_ble/networkInterface.h"
// #include "../my_ble/pump_type_removeIt.h"
#include "freertos/FreeRTOS.h"

#define EXAMPLE_PING_INTERVAL 1
#define MAX_CLIENTS 3

extern bool pumpData_bleNotify_enabled[MAX_CLIENTS];
extern uint16_t conn_handles[MAX_CLIENTS];
static uint8_t own_addr_type;
extern bool send_ble_package;
static const char *TAG = "BLE";

TaskHandle_t ble_TaskHandle = NULL;

// extern void wifi_disp(bool sign);
static int bleprph_gap_event(struct ble_gap_event *event, void *arg);
void set_stop_ble_flag(void);
void ble_store_config_init(void);

 

/**
 * Logs information about a connection to the console.
 */
static void bleprph_print_conn_desc(struct ble_gap_conn_desc *desc) {
	ESP_LOGI(TAG,
			 "handle=%d our_ota_addr_type=%d "
			 "our_ota_addr=%02x:%02x:%02x:%02x:%02x:%02x",
			 desc->conn_handle, desc->our_ota_addr.type,
			 desc->our_ota_addr.val[5], desc->our_ota_addr.val[4],
			 desc->our_ota_addr.val[3], desc->our_ota_addr.val[2],
			 desc->our_ota_addr.val[1], desc->our_ota_addr.val[0]);

	ESP_LOGI(TAG,
			 "our_id_addr_type=%d our_id_addr=%02x:%02x:%02x:%02x:%02x:%02x",
			 desc->our_id_addr.type, desc->our_id_addr.val[5],
			 desc->our_id_addr.val[4], desc->our_id_addr.val[3],
			 desc->our_id_addr.val[2], desc->our_id_addr.val[1],
			 desc->our_id_addr.val[0]);

	ESP_LOGI(
		TAG,
		"peer_ota_addr_type=%d peer_ota_addr=%02x:%02x:%02x:%02x:%02x:%02x",
		desc->peer_ota_addr.type, desc->peer_ota_addr.val[5],
		desc->peer_ota_addr.val[4], desc->peer_ota_addr.val[3],
		desc->peer_ota_addr.val[2], desc->peer_ota_addr.val[1],
		desc->peer_ota_addr.val[0]);

	ESP_LOGI(TAG,
			 "peer_id_addr_type=%d peer_id_addr=%02x:%02x:%02x:%02x:%02x:%02x",
			 desc->peer_id_addr.type, desc->peer_id_addr.val[5],
			 desc->peer_id_addr.val[4], desc->peer_id_addr.val[3],
			 desc->peer_id_addr.val[2], desc->peer_id_addr.val[1],
			 desc->peer_id_addr.val[0]);

	ESP_LOGI(TAG,
			 "conn_itvl=%d conn_latency=%d supervision_timeout=%d "
			 "encrypted=%d authenticated=%d bonded=%d",
			 desc->conn_itvl, desc->conn_latency, desc->supervision_timeout,
			 desc->sec_state.encrypted, desc->sec_state.authenticated,
			 desc->sec_state.bonded);
}

/**
 * Enables advertising with the following parameters:
 *     o General discoverable mode.
 *     o Undirected connectable mode.
 */
static void bleprph_advertise(void) {
	struct ble_gap_adv_params adv_params;
	struct ble_hs_adv_fields fields;
	const char *name;
	int rc;

	/**
	 *  Set the advertisement data included in our advertisements:
	 *     o Flags (indicates advertisement type and other general info).
	 *     o Advertising tx power.
	 *     o Device name.
	 *     o 16-bit service UUIDs (alert notifications).
	 */

	memset(&fields, 0, sizeof fields);

	/* Advertise two flags:
	 *     o Discoverability in forthcoming advertisement (general)
	 *     o BLE-only (BR/EDR unsupported).
	 */
	fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;

	/* Indicate that the TX power level field should be included; have the
	 * stack fill this value automatically.  This is done by assigning the
	 * special value BLE_HS_ADV_TX_PWR_LVL_AUTO.
	 */
	fields.tx_pwr_lvl_is_present = 1;
	fields.tx_pwr_lvl = BLE_HS_ADV_TX_PWR_LVL_AUTO;

	name = ble_svc_gap_device_name();
	fields.name = (uint8_t *)name;
	fields.name_len = strlen(name);
	fields.name_is_complete = 1;

	/*fields.uuids16 =
	(ble_uuid16_t[]){BLE_UUID16_INIT(GATT_SVR_SVC_ALERT_UUID)};
	fields.num_uuids16 = 1;
	fields.uuids16_is_complete = 1;*/

	/*
	ПРИМЕР, ВОТ ТАКИЕ ДАННЫЕ У МЕНЯ ИНИЦИАЛИЗИРОВАНЫ РАНЕЕ const ble_uuid128_t
	uuid_pump_data_svc = BLE_UUID128_INIT(0x01, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01);
					 */

	fields.uuids128 =
		(ble_uuid128_t[]){uuid_pump_data_svc}; //&uuid_pump_data_svc;
	fields.num_uuids128 = 1;
	fields.uuids128_is_complete = 1;

	rc = ble_gap_adv_set_fields(&fields);
	if (rc != 0) {
		ESP_LOGE(TAG, "error setting advertisement data; rc=%d",
				 rc); // ОШИБКА КОД 4
		return;
	}

	/* Begin advertising. */
	memset(&adv_params, 0, sizeof adv_params);
	adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
	adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;
	rc = ble_gap_adv_start(own_addr_type, NULL, BLE_HS_FOREVER, &adv_params,
						   bleprph_gap_event, NULL);
	if (rc != 0) {
		ESP_LOGE(TAG, "error enabling advertisement; rc=%d", rc);
		return;
	}
}

static void restart_adv() {
	if (ble_gap_adv_active()) {
		ble_gap_adv_stop();
	}

	bleprph_advertise();
}

/**
 * The nimble host executes this callback when a GAP event occurs.  The
 * application associates a GAP event callback with each connection that forms.
 * bleprph uses the same callback for all connections.
 *
 * @param event                 The type of event being signalled.
 * @param ctxt                  Various information pertaining to the event.
 * @param arg                   Application-specified argument; unused by
 *                                  bleprph.
 *
 * @return                      0 if the application successfully handled the
 *                                  event; nonzero on failure.  The semantics
 *                                  of the return code is specific to the
 *                                  particular GAP event being signalled.
 */

static void add_conn_handle(uint16_t conn_handle) {
	for (int i = 0; i < MAX_CLIENTS; i++) {
		if (conn_handles[i] == BLE_HS_CONN_HANDLE_NONE) {
			conn_handles[i] = conn_handle;
			pumpData_bleNotify_enabled[i] =
				false; // Notify выключен по умолчанию
			ESP_LOGI(TAG, "Added conn_handle=%d at index=%d", conn_handle, i);
			return;
		}
	}
	ESP_LOGW(TAG, "No free slot to add conn_handle=%d", conn_handle);
}

static void remove_conn_handle(uint16_t conn_handle) {
	for (int i = 0; i < MAX_CLIENTS; i++) {
		if (conn_handles[i] == conn_handle) {
			conn_handles[i] = BLE_HS_CONN_HANDLE_NONE;
			pumpData_bleNotify_enabled[i] = false;
			ESP_LOGI(TAG, "Removed conn_handle=%d from index=%d", conn_handle,
					 i);
			return;
		}
	}
	ESP_LOGW(TAG, "conn_handle=%d not found", conn_handle);
}

static int bleprph_gap_event(struct ble_gap_event *event, void *arg) {
	struct ble_gap_conn_desc desc;
	int rc;

	switch (event->type) {
	case BLE_GAP_EVENT_LINK_ESTAB:

		ESP_LOGI(TAG, "connection %s; status=%d",
				 event->connect.status == 0 ? "established" : "failed",
				 event->connect.status);

		if (event->connect.status == 0) {
			rc = ble_gap_conn_find(event->connect.conn_handle, &desc);
			assert(rc == 0);
			bleprph_print_conn_desc(&desc);

			add_conn_handle(event->connect.conn_handle);

			// ★★★ ВАЖНО: обновляем параметры соединения ★★★
			struct ble_gap_upd_params params = {
				.itvl_min = 24, // 30 ms
				.itvl_max = 40, // 50 ms
				.latency = 0,
				.supervision_timeout = 600, // 6 sec (увеличиваем надёжность)
			};

			rc = ble_gap_update_params(event->connect.conn_handle, &params);
			if (rc != 0) {
				ESP_LOGW(TAG, "ble_gap_update_params failed; rc=%d", rc);
			}
		}

		// ★★★ ВАЖНО: рекламу продолжать ТОЛЬКО если хотим многоподключения ★★★
		restart_adv();

		return 0;

	case BLE_GAP_EVENT_DISCONNECT:
		ESP_LOGI(TAG, "disconnect; reason=%d", event->disconnect.reason);
		bleprph_print_conn_desc(&event->disconnect.conn);

		remove_conn_handle(event->disconnect.conn.conn_handle);

		// Возобновляем рекламу после разрыва соединения
		restart_adv();
		return 0;

	case BLE_GAP_EVENT_CONN_UPDATE:
		/* The central has updated the connection parameters. */
		ESP_LOGI(TAG, "connection updated; status=%d ",
				 event->conn_update.status);
		rc = ble_gap_conn_find(event->conn_update.conn_handle, &desc);
		assert(rc == 0);
		bleprph_print_conn_desc(&desc);
		return 0;

	case BLE_GAP_EVENT_ADV_COMPLETE:
		ESP_LOGI(TAG, "advertise complete; reason=%d",
				 event->adv_complete.reason);
		if (event->adv_complete.reason != BLE_HS_EALREADY) {
			restart_adv();
		}

		return 0;

	case BLE_GAP_EVENT_ENC_CHANGE:
		/* Encryption has been enabled or disabled for this connection. */
		ESP_LOGI(TAG, "encryption change event; status=%d ",
				 event->enc_change.status);
		rc = ble_gap_conn_find(event->enc_change.conn_handle, &desc);
		assert(rc == 0);
		bleprph_print_conn_desc(&desc);
		return 0;

	case BLE_GAP_EVENT_SUBSCRIBE:
		ESP_LOGI(TAG,
				 "subscribe event; conn_handle=%d attr_handle=%d "
				 "reason=%d prevn=%d curn=%d previ=%d curi=%d",
				 event->subscribe.conn_handle, event->subscribe.attr_handle,
				 event->subscribe.reason, event->subscribe.prev_notify,
				 event->subscribe.cur_notify, event->subscribe.prev_indicate,
				 event->subscribe.cur_indicate);

		// ищем индекс клиента в массиве conn_handles
		for (int i = 0; i < MAX_CLIENTS; i++) {
			if (conn_handles[i] == event->subscribe.conn_handle) {
				pumpData_bleNotify_enabled[i] =
					event->subscribe.cur_notify ? true : false;
				ESP_LOGI(TAG, "Notify %s for conn_handle=%d",
						 pumpData_bleNotify_enabled[i] ? "enabled" : "disabled",
						 event->subscribe.conn_handle);
				break;
			}
		}

		return 0;

	case BLE_GAP_EVENT_MTU:
		ESP_LOGI(TAG, "mtu update event; conn_handle=%d cid=%d mtu=%d",
				 event->mtu.conn_handle, event->mtu.channel_id,
				 event->mtu.value);
		return 0;

	case BLE_GAP_EVENT_REPEAT_PAIRING:
		/* We already have a bond with the peer, but it is attempting to
		 * establish a new secure link.  This app sacrifices security for
		 * convenience: just throw away the old bond and accept the new link.
		 */

		/* Delete the old bond. */
		rc = ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc);
		assert(rc == 0);
		ble_store_util_delete_peer(&desc.peer_id_addr);

		/* Return BLE_GAP_REPEAT_PAIRING_RETRY to indicate that the host should
		 * continue with the pairing operation.
		 */
		return BLE_GAP_REPEAT_PAIRING_RETRY;
	}

	return 0;
}

static void bleprph_on_reset(int reason) {
	ESP_LOGE(TAG, "Resetting state; reason=%d", reason);
}

static void bleprph_on_sync(void) {
	int rc;
	rc = ble_hs_util_ensure_addr(0);
	assert(rc == 0);

	/* Figure out address to use while advertising (no privacy for now) */
	rc = ble_hs_id_infer_auto(0, &own_addr_type);
	if (rc != 0) {
		ESP_LOGE(TAG, "error determining address type; rc=%d", rc);
		return;
	}
	/* Printing ADDR */
	uint8_t addr_val[6] = {0};
	rc = ble_hs_id_copy_addr(own_addr_type, addr_val, NULL);

	ESP_LOGI(TAG, "Device Address:%02x:%02x:%02x:%02x:%02x:%02x", addr_val[5],
			 addr_val[4], addr_val[3], addr_val[2], addr_val[1], addr_val[0]);
	/* Begin advertising. */
	restart_adv();
}

void bleprph_host_task(void *param) {
	ESP_LOGI(TAG, "BLE Host Task Started");
	nimble_port_run();
	nimble_port_freertos_deinit();
}

bool send_ble_data_f = false;

void send_ble_task(void *arg) {

	while (1) {
		if (send_ble_data_f) {
			send_pumpData_bleNotify();
			send_pumpData_bleRead();
			send_ble_data_f = false;
		}
		vTaskDelay(pdMS_TO_TICKS(100));
	}

	vTaskDelete(NULL);
}


bool create_ble_task(void) {
	BaseType_t xReturned = xTaskCreate(send_ble_task, "ble_sender_task", 6200,
									   NULL, 5, &ble_TaskHandle);

	if (xReturned != pdPASS) {
		ESP_LOGE(TAG, "Failed to create send_ble_task");
		return false;
	}
	return true;
}



/*void
app_main(void)
{
    int rc;

     Initialize NVS — it is used to store PHY calibration data 
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_LOGI(TAG, "ESP_WIFI_MODE_STA");
    wifi_init_sta();
    do_ping_cmd();

    ret = nimble_port_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to init nimble %d ", ret);
        return;
    }
     Initialize the NimBLE host configuration. 
    ble_hs_cfg.reset_cb = bleprph_on_reset;
    ble_hs_cfg.sync_cb = bleprph_on_sync;
    ble_hs_cfg.gatts_register_cb = gatt_svr_register_cb;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;

    rc = gatt_svr_init();
    assert(rc == 0);

     Set the default device name. 
    rc = ble_svc_gap_device_name_set("nimble-bleprph");
    assert(rc == 0);

     XXX Need to have template for store 
    ble_store_config_init();

    nimble_port_freertos_init(bleprph_host_task);
}
*/
 bool ble_init() {
	int rc;
	esp_err_t ret = nimble_port_init();
	if (ret != ESP_OK) {
		ESP_LOGE(TAG, "Failed to init nimble %d ", ret);
		return false;
	}

	// Устанавливаем предпочитаемое MTU (например 100)
	ble_att_set_preferred_mtu(100);
	// Initialize the NimBLE host configuration. 
	ble_hs_cfg.reset_cb = bleprph_on_reset;
	ble_hs_cfg.sync_cb = bleprph_on_sync;
	ble_hs_cfg.gatts_register_cb = my_gatt_svr_register_cb;
	ble_hs_cfg.store_status_cb = ble_store_util_status_rr;

	rc = my_gatt_svr_init();
	assert(rc == 0);

	 //Set the default device name. 
	rc = ble_svc_gap_device_name_set("pump");
	assert(rc == 0);

	// XXX Need to have template for store 
	ble_store_config_init();
	nimble_port_freertos_init(bleprph_host_task);

	return true;
} 