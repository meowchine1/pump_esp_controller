idf_component_register(
		SRCS "bleprph.c"  "gatt_svr.c" "tb_metadata.c"  
		INCLUDE_DIRS "."
		REQUIRES   bt my_http common_types my_lte my_nvs_rename  lvgl__lvgl
	)
