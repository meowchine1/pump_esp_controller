idf_component_register(
					SRCS
						"STM32_flash.c"
						"dap.c" 
						"Adafruit_DAP.c"
						"Adafruit_DAP_STM32.c"
#					SRC_DIRS "."
                    INCLUDE_DIRS 
                    	"include"
                    REQUIRES  
                    	"driver"
#                    	"esp-timer"
                    
                    )

