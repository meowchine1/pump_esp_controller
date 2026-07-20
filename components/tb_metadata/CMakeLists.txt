idf_component_register(
		SRCS "tb_metadata_screen.c"  "tb_metadata.c"  "tb_metadata_glue.c" "tb_limits_screen.c"
		INCLUDE_DIRS "."
		REQUIRES   bt my_http common_types my_lte my_nvs_rename  lvgl__lvgl net_http
	)
