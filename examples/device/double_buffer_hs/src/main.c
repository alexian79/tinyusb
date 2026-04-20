/* Double Buffer High-Speed Bulk Transfer Example */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "bsp/board_api.h"
#include "tusb.h"

#ifdef ESP_PLATFORM
  #define USBD_STACK_SIZE     4096
#else
  // Increase stack size when debug log is enabled
  #define USBD_STACK_SIZE    (3*configMINIMAL_STACK_SIZE/2) * (CFG_TUSB_DEBUG ? 2 : 1)
#endif

#include "double_buffer.h"

static uint8_t s_test_data[65536];
static bool s_endpoint_ready = false;

TU_ATTR_WEAK void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts) {
    (void)itf; (void)rts;
    
    if (dtr && !tud_mounted()) {
        db_set_cdc_endpoint();
        s_endpoint_ready = true;
        board_led_write(true);
    } else if (!dtr) {
        s_endpoint_ready = false;
        board_led_write(false);
    }
}

TU_ATTR_WEAK void tud_cdc_line_coding_cb(uint8_t itf, cdc_line_coding_t const* p_line_coding) {
    (void)itf; (void)p_line_coding;
}

TU_ATTR_WEAK void tud_cdc_rx_wanted_cb(uint8_t itf, char wanted_char) {
    (void)itf; (void)wanted_char;
}

static void usb_device_task(void *param);
static void led_blinking_task(void *param);
static void bulk_transfer_task(void *params);

int main(void) {
  board_init();
  
#if CFG_TUSB_OS == OPT_OS_NONE && CFG_TUD_ENABLED
  // init device stack on configured roport
  tusb_init(BOARD_TUD_RHPORT);
#else
  // init device stack on configured roport
  tusb_init();
#endif

  db_init();
  
#if configSUPPORT_STATIC_ALLOCATION
  StackType_t blinky_stack[configMINIMAL_STACK_SIZE * 2];
  StaticTask_t blinky_taskdef;
  
  StackType_t usbd_stack[USBD_STACK_SIZE];
  StaticTask_t usb_device_taskdef;
  
  StackType_t bulk_tx_stack[configMINIMAL_STACK_SIZE * 4];
  StaticTask_t bulk_tx_taskdef;
  
  xTaskCreateStatic(usb_device_task, "usbd", USBD_STACK_SIZE, NULL, 
                    configMAX_PRIORITIES-1, usbd_stack, &usb_device_taskdef);
  xTaskCreateStatic(led_blinking_task, "blinky", configMINIMAL_STACK_SIZE * 2, NULL, 1, blinky_stack, &blinky_taskdef);
  xTaskCreateStatic(bulk_transfer_task, "bulk_tx", configMINIMAL_STACK_SIZE * 4, NULL, 
                    tskIDLE_PRIORITY + 3, bulk_tx_stack, &bulk_tx_taskdef);
#else
  xTaskCreate(usb_device_task, "usbd", USBD_STACK_SIZE, NULL, configMAX_PRIORITIES-1, NULL);
  xTaskCreate(led_blinking_task, "blinky", configMINIMAL_STACK_SIZE * 2, NULL, 1, NULL);
  xTaskCreate(bulk_transfer_task, "bulk_tx", configMINIMAL_STACK_SIZE * 4, NULL, tskIDLE_PRIORITY + 3, NULL);
#endif
  
#ifndef ESP_PLATFORM
  // only start scheduler for non-espressif mcu
  vTaskStartScheduler();
#endif
  
  return 0;
}

//--------------------------------------------------------------------+
// Tasks
//--------------------------------------------------------------------+

static void usb_device_task(void *param) {
    (void)param;
    
    uint32_t const ms_delay = CFG_TUSB_OS == OPT_OS_NONE ? 1 : 5;
    
    while (1) {
        tud_task(); // tinyusb device task
        
#if CFG_TUSB_OS == OPT_OS_NONE
        board_msleep(ms_delay);
#else
        vTaskDelay(pdMS_TO_TICKS(ms_delay));
#endif
    }
}

static void led_blinking_task(void *param) {
    (void)param;
    
    uint32_t interval = 500; // ms
    
    while (1) {
        if (tud_mounted()) {
            board_led_write(true);
#if CFG_TUSB_OS == OPT_OS_NONE
            board_delay(interval / 2);
#else
            vTaskDelay(pdMS_TO_TICKS(interval / 2));
#endif
            
            board_led_write(false);
#if CFG_TUSB_OS == OPT_OS_NONE
            board_delay(interval / 2);
#else
            vTaskDelay(pdMS_TO_TICKS(interval / 2));
#endif
        } else {
            board_led_write(true);
            vTaskDelay(pdMS_TO_TICKS(100));
            board_led_write(false);
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
}

static void bulk_transfer_task(void *params) {
    (void)params;
    
    // Wait for endpoint to be ready (CDC interface opened, DTR asserted)
    while (!s_endpoint_ready && tud_mounted()) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    
    if (!s_endpoint_ready) {
        printf("Endpoint not ready!\n");
        vTaskSuspend(xTaskGetCurrentTaskHandle());
        return;
    }
    
    // Create test data with recognizable pattern
    memset(s_test_data, 0x5A, sizeof(s_test_data));
    for (unsigned i = 0; i < sizeof(s_test_data); i++) {
        s_test_data[i] = (i & 0xFF) ^ 0xAA;
    }
    
    printf("Double Buffer HS - Transfer Task Started\n");
    printf("Data size: %u bytes (%.2f KB)\n", sizeof(s_test_data), sizeof(s_test_data)/1024.0);
    printf("Endpoint size: %d bytes (high-speed bulk)\n", DB_BUFFER_SIZE);
    
    // Test 1: Small transfer (no ZLP)
    unsigned small_size = 1500;
    printf("\n--- Test 1: Small transfer (%u bytes, no ZLP) ---\n", small_size);
    
    TickType_t xStart = xTaskGetTickCount();
    bool success = db_transfer_block(s_test_data, small_size, pdMS_TO_TICKS(5000));
    TickType_t xEnd = xTaskGetTickCount();
    
    printf("Result: %s\n", success ? "SUCCESS" : "FAILED/TIMEOUT");
    printf("Time: %lu ms (%.2f MB/s)\n", 
           pdTICKS_TO_MS(xEnd - xStart),
           (small_size / 1048576.0) / ((xEnd - xStart) / 1000.0));
    
    vTaskDelay(pdMS_TO_TICKS(1000));
    
    // Test 2: Large transfer with ZLP
    unsigned large_size = 4096;
    printf("\n--- Test 2: Large transfer (%u bytes, ZLP required) ---\n", large_size);
    
    xStart = xTaskGetTickCount();
    success = db_transfer_block(s_test_data, large_size, pdMS_TO_TICKS(5000));
    xEnd = xTaskGetTickCount();
    
    printf("Result: %s\n", success ? "SUCCESS" : "FAILED/TIMEOUT");
    printf("Time: %lu ms (%.2f MB/s)\n", 
           pdTICKS_TO_MS(xEnd - xStart),
           (large_size / 1048576.0) / ((xEnd - xStart) / 1000.0));
    printf("Packets sent: %lu\n", db_get_packets_sent());
    
    vTaskDelay(pdMS_TO_TICKS(1000));
    
    // Test 3: Full buffer with ZLP
    unsigned full_size = sizeof(s_test_data);
    printf("\n--- Test 3: Full buffer (%u bytes, ZLP required) ---\n", full_size);
    
    xStart = xTaskGetTickCount();
    success = db_transfer_block(s_test_data, full_size, pdMS_TO_TICKS(10000));
    xEnd = xTaskGetTickCount();
    
    printf("Result: %s\n", success ? "SUCCESS" : "FAILED/TIMEOUT");
    printf("Time: %lu ms (%.2f MB/s)\n", 
           pdTICKS_TO_MS(xEnd - xStart),
           (full_size / 1048576.0) / ((xEnd - xStart) / 1000.0));
    printf("Packets sent: %lu\n", db_get_packets_sent());
    
    printf("\n--- Tests Complete ---\n");
    printf("Endpoint ready: %s\n", s_endpoint_ready ? "YES" : "NO");
    
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
