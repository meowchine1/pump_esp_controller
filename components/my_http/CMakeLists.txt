idf_component_register(
		SRCS "my_http.c" "my_ota.c"
		INCLUDE_DIRS "."
		REQUIRES 
			esp_http_client 
			mbedtls 
			esp_wifi 
			esp_timer
			json 
			common_types 
			json 
			spiffs 
			esp_https_ota 
			logger
			app_update
	        esp_app_format
    	    nvs_flash
    	    lvgl__lvgl
		 EMBED_TXTFILES "ca.pem"
	)
