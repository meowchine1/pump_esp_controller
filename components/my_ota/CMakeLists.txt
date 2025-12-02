idf_component_register(
		SRCS "my_ota.c" 
		INCLUDE_DIRS "."
		REQUIRES app_update wpa_supplicant mbedtls esp_http_client spiffs common_types
	)
