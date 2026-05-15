idf_component_register(
    SRCS "my_lte.cpp"
    INCLUDE_DIRS "."
    REQUIRES driver json freertos dptechnics__walter-modem common_types logger net_http
    
    )