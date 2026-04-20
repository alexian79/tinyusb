/*
 * The MIT License (MIT)
 *
 * Copyright (c) 2019 Ha Thach (tinyusb.org)
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

/**
 * @file winusb_freertos example for TinyUSB
 *
 * This example demonstrates a simple bulk device with FreeRTOS:
 * - 1 Vendor interface using WinUSB driver on Windows (auto-installs via MS OS 2.0 descriptors)
 * - 1 Bulk IN endpoint + 1 Bulk OUT endpoint
 * - Echo back any data received from host to the host
 *
 * On Windows, this device will automatically install with WinUSB driver due to:
 * - BOS descriptor with WebUSB platform capability (required for modern Windows)
 * - Microsoft OS 2.0 descriptors with WINUSB compatible ID and DeviceInterfaceGUID
 */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "bsp/board_api.h"
#include "tusb.h"
#include "usb_descriptors.h"

#ifdef ESP_PLATFORM
  #define USBD_STACK_SIZE 4096
#else
  // Increase stack size when debug log is enabled
  #define USBD_STACK_SIZE (3 * configMINIMAL_STACK_SIZE / 2) * (CFG_TUSB_DEBUG ? 2 : 1)
#endif

#define BULK_STACK_SIZE   (configMINIMAL_STACK_SIZE * (CFG_TUSB_DEBUG ? 2 : 1))
#define BLINKY_STACK_SIZE configMINIMAL_STACK_SIZE

//--------------------------------------------------------------------+
// MACRO CONSTANT TYPEDEF PROTOTYPES
//--------------------------------------------------------------------+

/* Blink pattern
 * - 250 ms  : device not mounted
 * - 1000 ms : device mounted
 * - 2500 ms : device is suspended
 */
enum {
  BLINK_NOT_MOUNTED = 250,
  BLINK_MOUNTED     = 1000,
  BLINK_SUSPENDED   = 2500,

  BLINK_ALWAYS_ON  = UINT32_MAX,
  BLINK_ALWAYS_OFF = 0
};

// static task stack storage
#if configSUPPORT_STATIC_ALLOCATION
StackType_t  blinky_stack[BLINKY_STACK_SIZE];
StaticTask_t blinky_taskdef;

StackType_t  usb_device_stack[USBD_STACK_SIZE];
StaticTask_t usb_device_taskdef;

StackType_t  bulk_stack[BULK_STACK_SIZE];
StaticTask_t bulk_taskdef;
#endif

static uint32_t blink_interval_ms = BLINK_NOT_MOUNTED;

// Task prototypes
static void usb_device_task(void *param);
static void led_blinking_task(void *param);
static void bulk_task(void *params);

//--------------------------------------------------------------------+
// Main
//--------------------------------------------------------------------+

int main(void) {
  board_init();

  // Create tasks: tinyusb, blinky, and bulk transfer handler
#if configSUPPORT_STATIC_ALLOCATION
  xTaskCreateStatic(led_blinking_task, "blinky", BLINKY_STACK_SIZE, NULL, 1, blinky_stack, &blinky_taskdef);
  xTaskCreateStatic(usb_device_task, "usbd", USBD_STACK_SIZE, NULL, configMAX_PRIORITIES - 1, usb_device_stack,
                    &usb_device_taskdef);
  xTaskCreateStatic(bulk_task, "bulk", BULK_STACK_SIZE, NULL, configMAX_PRIORITIES - 2, bulk_stack, &bulk_taskdef);
#else
  xTaskCreate(led_blinking_task, "blinky", BLINKY_STACK_SIZE, NULL, 1, NULL);
  xTaskCreate(usb_device_task, "usbd", USBD_STACK_SIZE, NULL, configMAX_PRIORITIES - 1, NULL);
  xTaskCreate(bulk_task, "bulk", BULK_STACK_SIZE, NULL, configMAX_PRIORITIES - 2, NULL);
#endif

#ifndef ESP_PLATFORM
  // Only start scheduler for non-espressif mcu
  vTaskStartScheduler();
#endif

  return 0;
}

#ifdef ESP_PLATFORM
void app_main(void) {
  main();
}
#endif

// USB Device Driver task
// This top level thread processes all usb events and invokes callbacks
static void usb_device_task(void *param) {
  (void)param;

  // Init device stack on configured roothub port
  // This should be called after scheduler/kernel is started.
  // Otherwise it could cause kernel issue since USB IRQ handler uses RTOS queue API.
  tusb_rhport_init_t dev_init = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_AUTO};
  tusb_init(BOARD_TUD_RHPORT, &dev_init);

  board_init_after_tusb();

  // RTOS forever loop
  while (1) {
    // Put this thread to waiting state until there is new events
    tud_task();
  }
}

//--------------------------------------------------------------------+
// Device callbacks
//--------------------------------------------------------------------+

// Invoked when device is mounted
void tud_mount_cb(void) {
  blink_interval_ms = BLINK_MOUNTED;
}

// Invoked when device is unmounted
void tud_umount_cb(void) {
  blink_interval_ms = BLINK_NOT_MOUNTED;
}

// Invoked when usb bus is suspended
// remote_wakeup_en : if host allows us to perform remote wakeup
// Within 7ms, device must draw an average current less than 2.5 mA from bus
void tud_suspend_cb(bool remote_wakeup_en) {
  (void)remote_wakeup_en;
  blink_interval_ms = BLINK_SUSPENDED;
}

// Invoked when usb bus is resumed
void tud_resume_cb(void) {
  blink_interval_ms = tud_mounted() ? BLINK_MOUNTED : BLINK_NOT_MOUNTED;
}

//--------------------------------------------------------------------+
// LED Blinking Task
//--------------------------------------------------------------------+
static void led_blinking_task(void *param) {
  (void)param;

  while (1) {
    uint32_t interval = blink_interval_ms;

    if (interval == BLINK_ALWAYS_ON) {
      board_led_write(true);
    } else if (interval == BLINK_ALWAYS_OFF) {
      board_led_write(false);
    } else {
      board_led_write(true);
      board_delay(interval / 2);
      board_led_write(false);
      board_delay(interval / 2);
    }

    // If interval is UINT32_MAX, don't delay (keep LED on)
    if (interval != BLINK_ALWAYS_ON && interval != BLINK_ALWAYS_OFF) {
      vTaskDelay(pdMS_TO_TICKS(10));
    } else {
      vTaskDelay(pdMS_TO_TICKS(interval));
    }
  }
}

//--------------------------------------------------------------------+
// Bulk Transfer Task - Echo data back to host
//--------------------------------------------------------------------+
static void bulk_task(void *params) {
  (void)params;

  // Buffer for bulk transfers
  uint8_t rx_buf[TUD_OPT_HIGH_SPEED ? 512 : 64];

  while (1) {
    if (tud_mounted()) {
      // Check if there is data available from host (bulk out endpoint)
      if (tud_vendor_available()) {
        // Read incoming data
        const uint32_t rx_count = tud_vendor_read(rx_buf, sizeof(rx_buf));

        if (rx_count > 0) {
          // Echo back the same data to host (bulk in endpoint)
          tud_vendor_write(rx_buf, rx_count);

          // Try to send immediately - this is non-blocking
          tud_vendor_write_flush();
        }
      }

    }

    // Small delay to avoid busy-waiting
    vTaskDelay(pdMS_TO_TICKS(1));
  }
}

//--------------------------------------------------------------------+
// Vendor Control Transfer Callback - Required for WinUSB on Windows
//--------------------------------------------------------------------+
bool tud_vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const* request) {
  // Nothing to do with DATA & ACK stage
  if (stage != CONTROL_STAGE_SETUP) {
    return true;
  }

  switch (request->bmRequestType_bit.type) {
    case TUSB_REQ_TYPE_VENDOR:
      switch (request->bRequest) {
        case VENDOR_REQUEST_MICROSOFT:
          if (request->wIndex == 7) {
            // Get Microsoft OS 2.0 compatible descriptor
            uint16_t total_len;
            memcpy(&total_len, desc_ms_os_20 + 8, 2);

            return tud_control_xfer(rhport, request, (void*)(uintptr_t)desc_ms_os_20, total_len);
          } else {
            return false;
          }

        default: break;
      }
      break;

    case TUSB_REQ_TYPE_CLASS:
      // Handle CDC class requests if needed (not used in this example)
      break;
  }

  return true;
}
