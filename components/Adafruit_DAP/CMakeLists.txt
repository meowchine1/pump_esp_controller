idf_component_register(
					SRCS
						"dual_stm32_flash.c"
						"dap.c" 
						"Ada_DAP.c"
						"DAP_STM32.c"
#					SRC_DIRS "."
                    INCLUDE_DIRS 
                    	"include"
                    REQUIRES  
                    	"driver"
                    	"esp_timer"
                    	"common_types"
                    )

