idf_component_register(
    SRCS "lte_http.cpp"
    INCLUDE_DIRS "."
    REQUIRES driver json spiffs freertos dptechnics__walter-modem common_types my_nvs miniz heap)