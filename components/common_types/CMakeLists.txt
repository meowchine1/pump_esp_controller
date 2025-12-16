idf_component_register( 
		SRCS "networkInterface.c" "wifi_types.c"
		INCLUDE_DIRS "."
		REQUIRES mbedtls
		 
	)