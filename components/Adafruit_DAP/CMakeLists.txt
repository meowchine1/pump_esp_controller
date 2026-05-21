idf_component_register(
					SRCS
						"dual_stm32_flash.c"
						"stm_fw_update.c"
						"dap.c" 
						"Ada_DAP.c"
						"dap_config.c"
						"DAP_STM32.c"
						"DAP_STM32G4_flash.c"
						"dap_dump_option_bytes.c"
						"stm_connect_under_reset.c"
#					SRC_DIRS "."
                    INCLUDE_DIRS 
                    	"include"
                    REQUIRES  
                    	"driver"
                    	"esp_timer"
                    	"common_types"
                    	"fatfs"
                    )

