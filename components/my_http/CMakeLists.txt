idf_component_register(
		SRCS "my_http.c" 
		INCLUDE_DIRS "."
		REQUIRES esp_http_client mbedtls esp_wifi json common_types json spiffs esp_https_ota logger
		 EMBED_TXTFILES "ca.pem"
	)
