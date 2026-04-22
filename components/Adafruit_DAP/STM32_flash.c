#include "Adafruit_DAP.h"
#include "Adafruit_DAP_STM32.h"

#include "dap.h"
#include "dap_config.h"

#include <stdio.h>
#include <string.h>
//#include "include/esp_timer.h"

#define SWDIO 4
#define SWCLK 5
#define SWRST 0

// the more the better
#define BUFSIZE   (16*1024)

// buffer should be word algined for STM32
uint8_t buf[BUFSIZE]  __attribute__ ((aligned(4)));
extern device_t target_device;

//TaskHandle_t STM_SWD_Task_Handle = NULL;

//create a programming DAP
//struct Adafruit_DAP dap;
//struct Adafruit_DAP_STM32 dap_STM32;

// STM32 auto map 0x00 to 0x08000000, use 0 for simplicity
#define FLASH_START_ADDR    0

// Function called when there's an SWD error
void error(const char *text) {
  printf(text);
  printf("\r\n");
  while (1);
}


// dumping stm32 memory for verification
void print_memory(uint32_t addr, uint8_t* buffer, uint32_t bufsize)
{
  memset(buffer, 0xff, bufsize);
  dap_read_block(addr, buffer, bufsize);

  for(uint32_t i=0; i < bufsize; i++)
  {
    if (i % 16 == 0)
    {
      if ( i != 0 ) printf(" ");
      // print offset
      if ( i < 0x100 ) printf("0");
      if ( i < 0x10  ) printf("0");
      printf("%d", (int) i);
      printf(": ");
    }

    if ( buffer[i] < 0x10 ) printf("0");
    printf("%x", buffer[i]); //, HEX);
    printf(" ");
  }
  printf("\r\n");
}

//void setup() {
//  pinMode(13, OUTPUT);
//  Serial.begin(115200);
//  while(!Serial) {
//    delay(1);         // will pause the chip until it opens serial console
//  }


//void STM_SWD_Task(void *arg) {
void STM_SWD_Task() {

		ada_begin(SWCLK, SWDIO, SWRST); //, &error);

		printf("Connecting...\r\n");

		if (!ada_targetConnect(DAP_CONFIG_DEFAULT_CLOCK))
			printf("Connecting error");
//		error(error_message);
		char debuggername[100];
		dap_get_debugger_info(debuggername);
		printf(debuggername);
		printf("\n\r");

		uint32_t dsu_did;
		if (!stm_select(&dsu_did)) {
			printf("No STM32 device found!");
		}

		printf("Found Target\t");
		printf("%s", target_device.name);
		printf("\n\r");

		printf("Flash size\t");
		printf("%d", (int) (target_device.flash_size / 1024));
		printf(" KBs");
		printf("\n\r");

		uint32_t start_ms, duaration;

		//------------- Preparing sectors -------------//
		printf("Preparing ... ");

		start_ms = millis();

		// preparing flash sector with address = 0, size = Binary size
		stm_programPrepare(FLASH_START_ADDR, sizeof(buf));
		duaration = millis() - start_ms;

		printf(" done in ");
		printf("%d", (int) duaration);
		printf(" ms\r\n");

		//------------- Programming -------------//
		printf("Programming & Verifying ");
		printf("%d", (int) (sizeof(buf) / 1024));
		printf(" KBs ...");

		// prepare data
		for (uint32_t i = 0; i < sizeof(buf); i++)
			buf[i] = i;

		start_ms = millis();
		bool verified = stm_programFlash(FLASH_START_ADDR, buf, sizeof(buf),
				true);

		duaration = millis() - start_ms;
		printf(" done in ");
		printf("%d", (int) duaration);
		printf(" ms, ");

		printf("Speed ");
		printf("%d", (int) ((double) sizeof(buf) / (duaration * 1.024)));
		printf(" KBs/s\r\n");

		printf("Verified: ");
		if (verified) {
			printf("matched\r\n");
		} else {
			printf("mis-matched");
		}

		stm_deselect();
		dap_disconnect();
	while (1) {
		printf("Demo_Task printing..\n");
		vTaskDelay(1000);
	}
}


void stm_swd(void){
//	xTaskCreate(STM_SWD_Task, "STM_SWD_Task", 4096, NULL, 10, &STM_SWD_Task_Handle);
	STM_SWD_Task();
}
