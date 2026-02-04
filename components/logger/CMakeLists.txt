idf_component_register(
		SRCS "logger.c"     
		INCLUDE_DIRS "."
		REQUIRES  nvs_flash common_types  spiffs
		 
	)
