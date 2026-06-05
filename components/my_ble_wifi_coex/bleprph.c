/*
 * bleprph.c
 *
 *  Created on: 23 июн. 2025 г.
 *      Author: katev
 */

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "esp_heap_caps.h"

#include "esp_attr.h"
#include "esp_log.h"
#include "esp_log_timestamp.h"
#include "freertos/idf_additions.h"
#include "lwip/netif.h"
#include "nvs_flash.h"
/* BLE */
#include "bleprph.h"
#include "console/console.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"

/* WIFI */
#include "esp_event.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "gatt_svr.h"
#include "lwip/err.h"
#include "lwip/inet.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "lwip/sys.h"
#include "networkInterface.h"

#include "logger.h"
#include "ping/ping_sock.h"
#include "pump_data.h"
#include <stdbool.h>
#include <string.h>

#include "gatt_svr.h"
#include "my_http.h"
#include "my_lte.h"
#include "my_nvs_rename.h"

#include "..\..\main\disp_proc.h"
#include "..\..\main\ui\ui.h"
#include "lvgl.h"
// #include "ui_events.h"

#include "freertos/queue.h"
QueueHandle_t internet_event_queue;
// #include "wifi_types.h"
/*
You should define in sdkconfig this parameters:
 CONFIG_ESP_WIFI_SSID
 CONFIG_ESP_WIFI_PASSWORD
 CONFIG_ESP_MAXIMUM_RETRY
 CONFIG_ESP_PING_IP
 CONFIG_ESP_PING_COUNT

 */
// #define CONFIG_ESP_WIFI_SSID_ "GTI - Guest"
//  #define CONFIG_ESP_WIFI_PASSWORD_  "Staffordguest"

//  #define CONFIG_ESP_WIFI_SSID 		"Verizon-RC400L-EA",
//  #define CONFIG_ESP_WIFI_PASSWORD   "44424f4f",

// #define CONFIG_ESP_WIFI_SSID		"WiFi-DOM.ru-8698"
// #define CONFIG_ESP_WIFI_PASSWORD   "cjbavXX72K"

#define EXAMPLE_PING_INTERVAL 1
#define MAX_CLIENTS 3
#define MAX_WIFI_APs 20
bool got_server_data = false;
//char actual_ssid[32] = "GTI - Guest";
//char actual_pswd[64] = "Staffordguest";
char actual_ssid[32] = "Verizon-RC400L-EA";
char actual_pswd[64] = "44424f4f";
extern TaskHandle_t internet_task_handle;
extern uint8_t stm_fw_update(stm32_target_module_t target);

extern bool walter_mode;

extern bool pumpData_bleNotify_enabled[MAX_CLIENTS];
extern uint16_t conn_handles[MAX_CLIENTS];

static int bleprph_gap_event(struct ble_gap_event *event, void *arg);
static uint8_t own_addr_type;

wifi_cred_t *find_matching_wifi(wifi_ap_record_t *wifi_list, uint16_t ap_count);
// esp_err_t connect_to_wifi(const char *ssid, const char *password);
void wifi_scan(wifi_ap_record_t *wifi_list, uint16_t *ap_count);
void wifi_connect(void);
void show_server_info(void);
// esp_err_t get_password_by_ssid(const char *ssid, char *password_out);
// void tets_nvs(void);
void wifi_init_sta(void);
void run_ble_task(UiData_t *ui_data);
EventGroupHandle_t s_wifi_event_group;
static const char *TAG = "wifi_prph_coex";
static int s_retry_num = 0;

// bool wifi_connected = false;
// bool telemetry_waiting = false;
// bool ota_waiting = false;
EXT_RAM_BSS_ATTR static server_data_t server_data;
volatile bool wifi_connected_flag = false;
volatile bool lte_connected_flag = false;

#include "esp_heap_caps.h"//------------- Для JSON и PSRAM -----------------
#include "cJSON.h"

// Обертки для cJSON, чтобы он использовал внешнюю память
void *cJSON_Internal_malloc(size_t size) {
    return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

void cJSON_Internal_free(void *ptr) {
    heap_caps_free(ptr);
}

void setup_cjson_psram() {
    cJSON_Hooks hooks;
    hooks.malloc_fn = cJSON_Internal_malloc;
    hooks.free_fn = cJSON_Internal_free;
    cJSON_InitHooks(&hooks);
}                     // END ------------- Для JSON и PSRAM -----------------

// постоянная проверка подключения к wifi why does it need
void wifi_init_task(void *pvParameters) {

	while (1) {
		/*if (!wifi_connection()) {
			esp_wifi_connect();
		}*/

		 EventBits_t bits =
			xEventGroupWaitBits(s_wifi_event_group, WIFI_CONNECTED_BIT, pdFALSE,
								pdTRUE, pdMS_TO_TICKS(10000));
		if (!(bits & WIFI_CONNECTED_BIT)) {
			esp_wifi_connect();
		} 
		vTaskDelay(5000);
	}
}

bool reconnect_esp_wifi(void) {

	EventBits_t bits =
		xEventGroupWaitBits(s_wifi_event_group, WIFI_CONNECTED_BIT, pdFALSE,
							pdTRUE, pdMS_TO_TICKS(10000));
	if (!(bits & WIFI_CONNECTED_BIT)) {
		return esp_wifi_connect() == ESP_OK;
	} else {
		return true;
	}
}

bool reconnect_lte(void) {
	// dont know how, maybe it happens periodically inner a driver
	return true;
}

void switch_to_availiable_wifi(void *args) {
	int retries = 10;
	bool ret = false;

	while (!ret && retries > 0) {
		ret = http_get_all_server_data(&server_data);

		if (!ret) {
			retries--;
			ESP_LOGE(TAG, "Failed get server data, %d attempts left", retries);
		}
	}

	if (ret) {
		got_server_data = true;
		ESP_LOGI(TAG, "Successfully got server data");
		// write_server_data_to_nvc(&server_data);
	} else {
		ESP_LOGE(TAG, "Failed get server data after retries");
	}

	vTaskDelete(NULL);
}

static void event_handler(void *arg, esp_event_base_t event_base,
						  int32_t event_id, void *event_data) {
	ESP_LOGW(TAG, "event_handler called");
	ESP_LOGD(TAG, "event_base: %s, event_id: %ld", event_base, event_id);

	if (event_base == WIFI_EVENT) {
		switch (event_id) {
		case WIFI_EVENT_STA_START:
			ESP_LOGI(TAG, "Wi-Fi started, connecting to AP...");
			esp_wifi_connect();
			break;
		case WIFI_EVENT_STA_CONNECTED:

			ESP_LOGI(TAG, "Wi-Fi connected to AP");

			s_retry_num = 0;
			break;
		case WIFI_EVENT_STA_DISCONNECTED:

			ESP_LOGW(TAG, "Wi-Fi disconnected");
			xEventGroupClearBits(s_wifi_event_group, WIFI_CONNECTED_BIT);

			if (s_retry_num < CONFIG_ESP_MAXIMUM_RETRY) {
				esp_wifi_connect();
				s_retry_num++;
				ESP_LOGI(TAG, "Retrying to connect to the AP (attempt %d)",
						 s_retry_num);
			} else {
				ESP_LOGE(TAG, "Max retries reached. Setting FAIL bit.");
				xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
				wifi_connected_flag = false;
			}
			break;
		case WIFI_EVENT_HOME_CHANNEL_CHANGE:
			ESP_LOGW(TAG, "Wi-Fi home channel changed");

			// Здесь можно добавить логику для обработки перехода на другой
			// канал. Например, переподключение или обновление состояний, если
			// это необходимо: esp_wifi_disconnect(); esp_wifi_connect();

			break;
		default:
			ESP_LOGW(TAG, "Unhandled WIFI_EVENT id: %ld", event_id);
			break;
		}
	} else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
		wifi_connected_flag = true;
		ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
		ESP_LOGI(TAG, "Got IP Address: " IPSTR, IP2STR(&event->ip_info.ip));
		s_retry_num = 0;
		xEventGroupClearBits(s_wifi_event_group, WIFI_FAIL_BIT);
		xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
		if (!got_server_data) {
			BaseType_t xReturned = xTaskCreate(switch_to_availiable_wifi,
											   "switch_to_availiable_wifi_task",
											   8192, NULL, 5, NULL);
			if (xReturned != pdPASS) {
				ESP_LOGE(TAG, "Failed to create switch_to_availiable_wifi");
			}
		}
	}
}

void wifi_init_sta(void) {
	s_wifi_event_group = xEventGroupCreate();

	ESP_ERROR_CHECK(esp_netif_init());
	ESP_ERROR_CHECK(esp_event_loop_create_default());
	esp_netif_create_default_wifi_sta();

	wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
	ESP_ERROR_CHECK(esp_wifi_init(&cfg));

	esp_event_handler_instance_t instance_any_id;
	esp_event_handler_instance_t instance_got_ip;
	ESP_ERROR_CHECK(esp_event_handler_instance_register(
		WIFI_EVENT, ESP_EVENT_ANY_ID, &event_handler, NULL, &instance_any_id));
	ESP_ERROR_CHECK(esp_event_handler_instance_register(
		IP_EVENT, IP_EVENT_STA_GOT_IP, &event_handler, NULL, &instance_got_ip));

	wifi_config_t wifi_config = {0};
	memcpy(wifi_config.sta.ssid, actual_ssid, strlen(actual_ssid) + 1);
	memcpy(wifi_config.sta.password, actual_pswd, strlen(actual_pswd) + 1);
	wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

	ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
	ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
	ESP_ERROR_CHECK(esp_wifi_start());
	// Оптимизация параметров радио для устойчивой работы с BLE
	esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
	esp_wifi_set_max_tx_power(60);
	esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20);

	ESP_LOGI(TAG, "wifi_init_sta finished.");

	// Запускаем Wi-Fi инициализацию в отдельной задаче, чтобы не блокировать
	xTaskCreate(wifi_init_task, "wifi_init_task", 4096, NULL, 5, NULL);
}

// отдельная функция для повторного подключения
void wifi_connect(void) {
	wifi_config_t wifi_config = {0};

	// безопасное копирование строк в фиксированные массивы
	strncpy((char *)wifi_config.sta.ssid, actual_ssid,
			sizeof(wifi_config.sta.ssid) - 1);
	wifi_config.sta.ssid[sizeof(wifi_config.sta.ssid) - 1] = '\0';

	strncpy((char *)wifi_config.sta.password, actual_pswd,
			sizeof(wifi_config.sta.password) - 1);
	wifi_config.sta.password[sizeof(wifi_config.sta.password) - 1] = '\0';

	wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

	// не пересоздаём event_group и обработчики
	ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
	ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));

	// подключаемся без полной остановки Wi-Fi
	ESP_ERROR_CHECK(esp_wifi_connect());

	ESP_LOGI(TAG, "wifi_connect finished. SSID: %s", actual_ssid);
}

#ifdef ping_test
static void cmd_ping_on_ping_success(esp_ping_handle_t hdl, void *args) {
	uint8_t ttl;
	uint16_t seqno;
	uint32_t elapsed_time, recv_len;
	ip_addr_t target_addr;
	esp_ping_get_profile(hdl, ESP_PING_PROF_SEQNO, &seqno, sizeof(seqno));
	esp_ping_get_profile(hdl, ESP_PING_PROF_TTL, &ttl, sizeof(ttl));
	esp_ping_get_profile(hdl, ESP_PING_PROF_IPADDR, &target_addr,
						 sizeof(target_addr));
	esp_ping_get_profile(hdl, ESP_PING_PROF_SIZE, &recv_len, sizeof(recv_len));
	esp_ping_get_profile(hdl, ESP_PING_PROF_TIMEGAP, &elapsed_time,
						 sizeof(elapsed_time));
	printf("%" PRIu32 "bytes from %s icmp_seq=%d ttl=%d time=%" PRIu32 "ms\n",
		   recv_len, inet_ntoa(target_addr.u_addr.ip4), seqno, ttl,
		   elapsed_time);
}

static void cmd_ping_on_ping_timeout(esp_ping_handle_t hdl, void *args) {
	uint16_t seqno;
	ip_addr_t target_addr;
	esp_ping_get_profile(hdl, ESP_PING_PROF_SEQNO, &seqno, sizeof(seqno));
	esp_ping_get_profile(hdl, ESP_PING_PROF_IPADDR, &target_addr,
						 sizeof(target_addr));
	printf("From %s icmp_seq=%d timeout\n", inet_ntoa(target_addr.u_addr.ip4),
		   seqno);
}

static void cmd_ping_on_ping_end(esp_ping_handle_t hdl, void *args) {
	ip_addr_t target_addr;
	uint32_t transmitted;
	uint32_t received;
	uint32_t total_time_ms;
	esp_ping_get_profile(hdl, ESP_PING_PROF_REQUEST, &transmitted,
						 sizeof(transmitted));
	esp_ping_get_profile(hdl, ESP_PING_PROF_REPLY, &received, sizeof(received));
	esp_ping_get_profile(hdl, ESP_PING_PROF_IPADDR, &target_addr,
						 sizeof(target_addr));
	esp_ping_get_profile(hdl, ESP_PING_PROF_DURATION, &total_time_ms,
						 sizeof(total_time_ms));
	uint32_t loss = (uint32_t)((1 - ((float)received) / transmitted) * 100);
	if (IP_IS_V4(&target_addr)) {
		printf("\n--- %s ping statistics ---\n",
			   inet_ntoa(*ip_2_ip4(&target_addr)));
	} else {
		printf("\n--- %s ping statistics ---\n",
			   inet6_ntoa(*ip_2_ip6(&target_addr)));
	}
	printf("%" PRIu32 "packets transmitted, %" PRIu32 " received, %" PRIu32
		   "%% packet loss, time %" PRIu32 "ms\n",
		   transmitted, received, loss, total_time_ms);
	// delete the ping sessions, so that we clean up all resources and can
	// create a new ping session we don't have to call delete function in the
	// callback, instead we can call delete function from other tasks
	esp_ping_delete_session(hdl);
}

static int do_ping_cmd(void) {
	esp_ping_config_t config = ESP_PING_DEFAULT_CONFIG();
	static esp_ping_handle_t ping;

	config.interval_ms = (uint32_t)(EXAMPLE_PING_INTERVAL * 1000);
	config.count = (uint32_t)(CONFIG_ESP_PING_COUNT);

	// parse IP address
	ip_addr_t target_addr;
	struct addrinfo hint;
	struct addrinfo *res = NULL;
	memset(&hint, 0, sizeof(hint));
	memset(&target_addr, 0, sizeof(target_addr));

	/* convert domain name to IP address */
	if (getaddrinfo(CONFIG_ESP_PING_IP, NULL, &hint, &res) != 0) {
		printf("ping: unknown host %s\n", CONFIG_ESP_PING_IP);
		return 1;
	}
	if (res->ai_family == AF_INET) {
		struct in_addr addr4 = ((struct sockaddr_in *)(res->ai_addr))->sin_addr;
		inet_addr_to_ip4addr(ip_2_ip4(&target_addr), &addr4);
	} else {
		struct in6_addr addr6 =
			((struct sockaddr_in6 *)(res->ai_addr))->sin6_addr;
		inet6_addr_to_ip6addr(ip_2_ip6(&target_addr), &addr6);
	}
	freeaddrinfo(res);
	config.target_addr = target_addr;

	/* set callback functions */
	esp_ping_callbacks_t cbs = {.on_ping_success = cmd_ping_on_ping_success,
								.on_ping_timeout = cmd_ping_on_ping_timeout,
								.on_ping_end = cmd_ping_on_ping_end,
								.cb_args = NULL};

	esp_ping_new_session(&config, &cbs, &ping);
	esp_ping_start(ping);

	return 0;
}
#endif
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

void wifi_scan(wifi_ap_record_t *wifi_list, uint16_t *ap_count) {
	wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
	ESP_ERROR_CHECK(esp_wifi_init(&cfg));
	ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
	ESP_ERROR_CHECK(esp_wifi_start());

	ESP_LOGI("wifi_scan", "Сканирование Wi-Fi сетей...");
	ESP_ERROR_CHECK(esp_wifi_scan_start(NULL, true));

	uint16_t found = 0;
	ESP_ERROR_CHECK(esp_wifi_scan_get_ap_num(&found));
	if (found > MAX_WIFI_APs)
		found = MAX_WIFI_APs;

	ESP_ERROR_CHECK(esp_wifi_scan_get_ap_records(&found, wifi_list));
	*ap_count = found;

	ESP_ERROR_CHECK(esp_wifi_stop());
}

/*esp_err_t connect_to_wifi(const char *ssid, const char *password) {
	wifi_config_t wifi_config = {0};

	strncpy((char *)wifi_config.sta.ssid, ssid,
			sizeof(wifi_config.sta.ssid) - 1);
	strncpy((char *)wifi_config.sta.password, password,
			sizeof(wifi_config.sta.password) - 1);
	wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

	ESP_LOGI(TAG, "Установка конфигурации Wi-Fi: SSID='%s'", ssid);
	esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "esp_wifi_set_config failed: %s", esp_err_to_name(err));
		return err;
	}

	ESP_LOGI(TAG, "Запуск подключения к Wi-Fi...");
	err = esp_wifi_connect();
	if (err != ESP_OK) {
		ESP_LOGE(TAG, "esp_wifi_connect failed: %s", esp_err_to_name(err));
		return err;
	}

	// Ждём подключения (максимум 10 сек)
	EventBits_t bits =
		xEventGroupWaitBits(s_wifi_event_group, WIFI_CONNECTED_BIT, pdFALSE,
							pdTRUE, pdMS_TO_TICKS(10000));
	if (!(bits & WIFI_CONNECTED_BIT)) {
		ESP_LOGE(TAG, "Таймаут подключения к Wi-Fi %s", ssid);
		return ESP_FAIL;
	}

	ESP_LOGI(TAG, "Успешно подключено к Wi-Fi %s", ssid);

	// Проверяем, сохранены ли данные
	char saved_ssid[32] = {0};
	char saved_pass[64] = {0};
	bool already_saved = false;
	if (load_wifi_credentials(saved_ssid, sizeof(saved_ssid), saved_pass,
							  sizeof(saved_pass)) == ESP_OK) {
		if (strcmp(saved_ssid, ssid) == 0 &&
			strcmp(saved_pass, password) == 0) {
			already_saved = true;
		}
	}

	if (!already_saved) {
		ESP_LOGI(TAG, "Сохраняем Wi-Fi данные в NVS");
		save_wifi_credentials(ssid, password);
	} else {
		ESP_LOGI(TAG, "Wi-Fi данные уже сохранены");
	}

	return ESP_OK;
}*/

/*wifi_cred_t *find_matching_wifi(wifi_ap_record_t *wifi_list,
								uint16_t ap_count) {
	for (int i = 0; i < ap_count; i++) {
		for (int j = 0; j < cred_count; j++) {
			if (strcmp((char *)wifi_list[i].ssid, wifi_credentials[j].ssid) ==
				0) {
				ESP_LOGI("wifi_match", "Найдена совпадающая сеть: %s",
						 wifi_credentials[j].ssid);
				return &wifi_credentials[j]; // возвращаем первую подходящую
			}
		}
	}
	return NULL; // совпадений нет
}*/
extern volatile UiData_t ui_data;
void send_ble_UIdata() { // Многоклиентский Notify
	send_pumpData_bleNotify(&ui_data);

	// Отправка на чтение (если есть такая функция)
	send_pumpData_bleRead(&ui_data);
}

// Инициализация очереди (вызывать один раз до запуска задачи)
void internet_event_queue_init(size_t queue_length) {
	if (internet_event_queue == NULL) {
		internet_event_queue =
			xQueueCreate(queue_length, sizeof(Internet_state_t));
		if (internet_event_queue == NULL) {
			ESP_LOGE(TAG, "Failed to create internet_event_queue");
		}
	}
}
// bool is_lte_connected = false;
extern uint8_t lte_state;

void init_internet() {
	bool ret = false;
	int8_t timeout;
	if (walter_mode) {
		if (!lte_init()) {
			walter_mode = false;
			ESP_LOGE(TAG, "lte_init failed, switch to wifi sta");
		} else {
			ESP_LOGI(TAG, "lte_init successed");
			lte_connected_flag = true;
			ret = false;
			timeout = 10;
			while (!ret && timeout-- > 0) {
				ret = lte_get_all_server_data(&server_data);
				ESP_LOGI(TAG, "get server data failed, %d attempts left",
						 timeout);
				vTaskDelay(pdMS_TO_TICKS(100));
			}
			if (!ret) {
				ESP_LOGE(TAG, "unable to get server data after retries");
			}
		}
	}

	if (!walter_mode) {
		ESP_LOGI(TAG, "ESP_WIFI_MODE_STA");

		size_t free_total = heap_caps_get_free_size(MALLOC_CAP_DEFAULT);
		size_t free_internal = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
		size_t free_external = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
		size_t largest_internal =
			heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);

		ESP_LOGI(TAG, "Free total: %zu bytes", free_total);
		ESP_LOGI(TAG, "Free INTERNAL: %zu bytes", free_internal);
		ESP_LOGI(TAG, "Largest INTERNAL block: %zu bytes", largest_internal);
		ESP_LOGI(TAG, "Free PSRAM: %zu bytes", free_external);
		wifi_init_sta();
	}
}

// extern uint8_t new_state;
void read_server_data_task(void *args) {

	if (walter_mode) {
		vTaskDelay(pdMS_TO_TICKS(5000));
	}
	while (1) {
		ESP_LOGI(TAG, "internet state Wifi %d LTE %d", wifi_connected_flag,
				 lte_connected_flag);
		/*if (!ota_waiting && !telemetry_waiting) {
			send_event_to_queue(INTERNET_STATE_CHECK_SERVER_UPDATES);
		}*/
		vTaskDelay(pdMS_TO_TICKS(5000));

		// Принимает значение от lteConnected() в бите lte_connected
		if (walter_mode && lteConnected()) {
			lte_connected_flag = true;
		} else {
			lte_connected_flag = false;
		}
	}

	vTaskDelete(NULL);
}

void btnUpdFWesp_pressed(lv_event_t *e) {
	send_event_to_queue(INTERNET_STATE_CHECK_SERVER_UPDATES);
}
void btnUpdFWcross_pressed(lv_event_t *e) {
	send_event_to_queue(INTERNET_STATE_CHECK_CROSS_UPDATES);
}
void btnUpdFWmotor_pressed(lv_event_t *e) {
	send_event_to_queue(INTERNET_STATE_CHECK_MOTOR_UPDATES);
}
void btnUpdInfo_pressed(lv_event_t *e) {
	send_event_to_queue(INTERNET_STATE_PRINT_ALL_FILES);
}
 
EXT_RAM_BSS_ATTR char pump_data[PUMP_DATA_LEN];
extern esp_err_t logger_increase_send_record_index();
extern bool exist_unsended_records(void);
bool block_telemetry = false;

 
bool do_ota(const char* type){
	bool ota_state = false;
	int8_t timeout; 
	
	if (walter_mode && lteConnected()) {
		lte_check_server_updates(&ota_state, type);
	} else if (wifi_connection()) {
			esp_wifi_check_server_updates(&ota_state, type);
	}

	if (ota_state) {
		// ota_waiting = true;
		ESP_LOGI(TAG, "Start %s OTA", type);

		if (walter_mode && !wifi_connected_flag) {
			wifi_init_sta();
			timeout = 100;
			while (!wifi_connected_flag && timeout-- > 0) {
				vTaskDelay(pdMS_TO_TICKS(500));
			}
		}

		if (!wifi_connected_flag) {
			ESP_LOGE(TAG, "Wifi init failed");
			// ota_state = false;
		} else {
			if (!download_firmware(type)) {
				ESP_LOGE(TAG, "%s firmware downloading failed",  type);
				return false;
			} else {
				ESP_LOGI(TAG, "Finish OTA");
				return true;
			}
		}
	}

	ota_state = false;
	// ota_waiting = false; 
  	return false;
}

void internet_task(void *args) {
	//vTaskDelay(pdMS_TO_TICKS(1000));

	//bool ota_state = false;
	int8_t timeout;
	bool ret = false;
	Internet_state_t event;

	init_internet();

	xTaskCreate(read_server_data_task, "read_server_data_task", 4096, NULL, 0,
				NULL);
	
	while(token[0] == '\0'){
		ESP_LOGI(TAG, "Empty token"); 
		
		vTaskDelay(1000);
		
	}
	
	 //send_event_to_queue(INTERNET_STATE_CHECK_SERVER_UPDATES); // test ota
	// vTaskDelay(pdMS_TO_TICKS(2000));

	while (1) {
		if (xQueueReceive(internet_event_queue, &event, pdMS_TO_TICKS(100))) {

			switch (event) {
			case INTERNET_STATE_SEND_TELEMETRY:

				if (exist_unsended_records() & !block_telemetry) {
					// telemetry_waiting = true;
					ESP_LOGI(TAG, "Sending telemetry...");
					ret = false;
					if (walter_mode) {
						ret = lte_send_pump_telemetry();
					} else if (wifi_connected_flag) {
						ret = http_send_pump_telemetry();
					}

					if (!ret) {
						ESP_LOGE(TAG, "Failed send telemetry");

					} else {
						logger_increase_send_record_index();
						ESP_LOGI(TAG, "Successfully sent telemetry");
					}
					// telemetry_waiting = false;
				} else {
					ESP_LOGI(TAG, "No telemetry");
				}
				break;
			case INTERNET_STATE_PRINT_ALL_FILES:
			
				//ESP_LOGI(TAG, "==================== START PRINT PUMP LOG ====================");
				
				//print_all_pump_records();
				
				//ESP_LOGI(TAG, "==================== END PRINT PUMP LOG ====================");
				show_server_info();
					
				break;

			case INTERNET_STATE_CHECK_SERVER_UPDATES:
				// check_server_updates_flag = false;
				ESP_LOGI(TAG, "btnUpdFWesp_pressed");
				
				do_ota("esp");
				
				/*if (walter_mode && lteConnected()) {
					lte_check_server_updates(&ota_state, "esp");
				} else if (wifi_connection()) {
					esp_wifi_check_server_updates(&ota_state, "esp");
				}

				if (ota_state) {
					// ota_waiting = true;
					ESP_LOGI(TAG, "Start esp OTA");

					if (walter_mode && !wifi_connected_flag) {
						wifi_init_sta();
						timeout = 100;
						while (!wifi_connected_flag && timeout-- > 0) {
							vTaskDelay(pdMS_TO_TICKS(500));
						}
					}

					if (!wifi_connected_flag) {
						ESP_LOGE(TAG, "Wifi init failed");
						// ota_state = false;

					} else {
						if (!download_firmware("esp")) {
							ESP_LOGE(TAG,
									 "Esp firmware downloading to spiffs failed");
						} else {
							ESP_LOGI(TAG, "Finish OTA");
						}
					}

					ota_state = false;
					// ota_waiting = false;*/
				//}
				
				break;
				
			case INTERNET_STATE_CHECK_CROSS_UPDATES:
				//Вывод в GetInfo отправки запроса
				if (do_ota("crossboard")){
					
					stm_fw_update(cross);
				}
				
				/*if (walter_mode && lteConnected()) {
					lte_check_server_updates(&ota_state, "crossboard");
				} else if (wifi_connection()) {
					esp_wifi_check_server_updates(&ota_state, "crossboard");
				}

				if (ota_state) {
					// ota_waiting = true;
					ESP_LOGI(TAG, "Start crossboard OTA");

					if (walter_mode && !wifi_connected_flag) {
						wifi_init_sta();
						timeout = 100;
						while (!wifi_connected_flag && timeout-- > 0) {
							vTaskDelay(pdMS_TO_TICKS(500));
						}
					}

					if (!wifi_connected_flag) {
						ESP_LOGE(TAG, "Wifi init failed");
						// ota_state = false;

					} else {
						if (!download_firmware("crossboard")) {
							ESP_LOGE(TAG,
									 "Crossboard firmware downloading failed");
						} else {
							ESP_LOGI(TAG, "Finish OTA");
						}
					}

					ota_state = false;
					// ota_waiting = false;
				}*/
			
				//Закачка файла по WiFi
				
				//Сохранение файла в разделе storage как cross.bin 
				
				//Запуск прошивки
				
				//stm_fw_update(cross);
				
				break;
			case INTERNET_STATE_CHECK_MOTOR_UPDATES:
				//Вывод в GetInfo отправки запроса
				
				if (do_ota("mc")){
					stm_fw_update(motor);
				}
				
				/*if (walter_mode && lteConnected()) {
					lte_check_server_updates(&ota_state, "mc");
				} else if (wifi_connection()) {
					esp_wifi_check_server_updates(&ota_state, "mc");
				}

				if (ota_state) {
					// ota_waiting = true;
					ESP_LOGI(TAG, "Start mc OTA");

					if (walter_mode && !wifi_connected_flag) {
						wifi_init_sta();
						timeout = 100;
						while (!wifi_connected_flag && timeout-- > 0) {
							vTaskDelay(pdMS_TO_TICKS(500));
						}
					}

					if (!wifi_connected_flag) {
						ESP_LOGE(TAG, "Wifi init failed");
						// ota_state = false;

					} else {
						if (!download_firmware("mc")) {
							ESP_LOGE(TAG,
									 "Mc firmware downloading failed");
						} else {
							ESP_LOGI(TAG, "Finish OTA");
						}
					}

					ota_state = false;
					// ota_waiting = false;
				}
			*/
				//Закачка файла по WiFi
				
				//Сохранение файла в разделе storage как motor.bin 
				
				//Запуск прошивки
				//stm_fw_update(motor);
				
				break;
					
			case INTERNET_STATE_FIX_CONNECTION:

				// lteConnect();
				break;
			}
			
		} else {
			
			if (exist_unsended_records()) {
				ret = false;

				if (lte_connection()) {
					ret = lte_send_pump_telemetry();
				} else if (wifi_connection()) {
					ret = http_send_pump_telemetry();
				}

				if (ret) {
					logger_increase_send_record_index();
				} else {
					ESP_LOGE(TAG,
							 "Telemetry send failed  wifi_connection= %d "
							 "lte_connection=%d",
							 wifi_connection(), lte_connection());
				}
			}
		}
		vTaskDelay(
			pdMS_TO_TICKS(100)); // пауза, чтобы очередь успевала обработаться
	}

	vTaskDelete(NULL);
}

void ble_wifi_coex_init() {
	int rc;

	/* Initialize NVS — it is used to store PHY calibration data */
	esp_err_t ret = nvs_flash_init();
	if (ret == ESP_ERR_NVS_NO_FREE_PAGES ||
		ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
		ESP_ERROR_CHECK(nvs_flash_erase());
		ret = nvs_flash_init();
	}
	ESP_ERROR_CHECK(ret);

	ret = nimble_port_init();
	if (ret != ESP_OK) {
		ESP_LOGE(TAG, "Failed to init nimble %d ", ret);
		return;
	}

	// Устанавливаем предпочитаемое MTU (например 100)
	ble_att_set_preferred_mtu(100);
	/* Initialize the NimBLE host configuration. */
	ble_hs_cfg.reset_cb = bleprph_on_reset;
	ble_hs_cfg.sync_cb = bleprph_on_sync;
	ble_hs_cfg.gatts_register_cb = gatt_svr_register_cb;
	ble_hs_cfg.store_status_cb = ble_store_util_status_rr;

	rc = gatt_svr_init();
	assert(rc == 0);

	/* Set the default device name. */
	rc = ble_svc_gap_device_name_set("pump");
	assert(rc == 0);

	/* XXX Need to have template for store */
	ble_store_config_init();
	nimble_port_freertos_init(bleprph_host_task);

	internet_event_queue_init(5);

	// 6016 6608 8000
	xTaskCreate(internet_task, "internet_task", 8000, NULL, 0, NULL);

	/*xTaskCreate(read_server_data_task, "read_server_data_task", 4096,
	   NULL, 0, NULL);*/
}

int8_t get_valid_battery_flag(void) { return server_data.valid_battery; }

extern uint32_t DALLASKEY;

// TODO DIMA VALID BATTERY
void show_server_info(void) {
    lv_label_set_text_fmt(ui_GeneralInfo,
        "Name: %s\nSN: %s\nLoc: %s\nMAC: %s\nValid: %s\nBatt: %08X %d",  //make last %d вместо %s
        server_data.pumpname,
        server_data.sernum,
        server_data.location,
        server_data.mac_val,
        server_data.valid ? "OK" : "FAIL",
       (int)DALLASKEY, server_data.valid_battery); // fix: (int)DALLASKEY, server_data.valid_battery ? "OK" : "FAIL");
}
