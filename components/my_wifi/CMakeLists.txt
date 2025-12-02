idf_component_register(
		SRCS "my_wifi.c" 
		INCLUDE_DIRS "."
		REQUIRES esp_http_client esp_wifi json common_types my_ota
	)
