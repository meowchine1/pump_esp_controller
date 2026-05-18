idf_component_register(
    SRCS         "net_http.c"
    INCLUDE_DIRS "."
    REQUIRES     esp_http_client esp-tls
                 # bleprph.h lives in main; expose it via the project tree
                 # if not already public. If main is not a component you can
                 # add it here. Most ESP-IDF projects already have main as a
                 # component, in which case PRIV_REQUIRES below is enough.
    PRIV_REQUIRES main my_lte
)
