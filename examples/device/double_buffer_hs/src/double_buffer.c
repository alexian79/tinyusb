/* Double Buffer High-Speed Bulk Transfer Implementation */

#include "tusb.h"  // Include first to get FreeRTOS headers via osal_freertos.h when CFG_TUSB_OS=OPT_OS_FREERTOS
#include <string.h>

// Now include our header after tusb has set up the OS layer
#include "double_buffer.h"

#if CFG_TUSB_OS == OPT_OS_FREERTOS
// These should now be available via tusb's osal_freertos.h
#include "FreeRTOS.h"
#include "task.h"
#endif

static double_buffer_ctx_t s_db_ctx;
static uint8_t s_buf0[DB_BUFFER_SIZE] CFG_TUSB_MEM_ALIGN;
static uint8_t s_buf1[DB_BUFFER_SIZE] CFG_TUSB_MEM_ALIGN;

// Endpoint addresses - set by db_set_cdc_endpoint() after interface opens
static uint8_t s_ep_in = 0;
static uint8_t s_ep_out = 0;

void db_init(void) {
    memset(&s_db_ctx, 0, sizeof(s_db_ctx));
    
    // Initialize buffers
    s_db_ctx.buffers[0] = s_buf0;
    s_db_ctx.buffers[1] = s_buf1;
    s_db_ctx.ready_for_fill = true;
}

bool db_start_bulk_transfer(const uint8_t *data, uint32_t len) {
    if (s_db_ctx.transfer_active || s_db_ctx.total_length > 0) {
        return false; // Already transferring
    }
    
    s_db_ctx.source_data = data;
    s_db_ctx.total_length = len;
    s_db_ctx.offset = 0;
    s_db_ctx.packets_sent = 0;
    s_db_ctx.total_bytes_sent = 0;
    s_db_ctx.transfer_active = true;
    s_db_ctx.zlp_pending = (len > 0) && ((len % DB_BUFFER_SIZE) == 0);
    
    // Fill first buffer and start transfer using tud_cdc_write() API
    uint32_t bytes_to_copy = TU_MIN(len, DB_BUFFER_SIZE);
    memcpy(s_db_ctx.buffers[0], data, bytes_to_copy);
    s_db_ctx.active_buf = 0;
    s_db_ctx.ready_for_fill = false;
    
    // Start the first transfer using CDC API (non-blocking)
    if (!tud_cdc_write(s_db_ctx.buffers[0], bytes_to_copy)) {
        return false;
    }
    
    return true;
}

#if CFG_TUSB_OS == OPT_OS_FREERTOS
bool db_wait_for_completion(TickType_t timeout_ticks) {
    TickType_t start = xTaskGetTickCount();
    
    while (s_db_ctx.offset < s_db_ctx.total_length || s_db_ctx.zlp_pending) {
        // Check for timeout
        if (xTaskGetTickCount() - start > timeout_ticks) {
            return false;
        }
        
        // Yield to other tasks while waiting
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    
    return true;
}

bool db_transfer_block(const uint8_t *data, uint32_t len, TickType_t timeout) {
    if (!db_start_bulk_transfer(data, len)) {
        return false;
    }
    
    // Block until transfer completes
    bool completed = db_wait_for_completion(timeout);
    
    // Reset context for next transfer
    s_db_ctx.source_data = NULL;
    s_db_ctx.total_length = 0;
    s_db_ctx.offset = 0;
    s_db_ctx.transfer_active = false;
    s_db_ctx.zlp_pending = false;
    
    return completed;
}
#endif

uint32_t db_get_total_bytes_sent(void) {
    return s_db_ctx.total_bytes_sent;
}

uint32_t db_get_packets_sent(void) {
    return (uint32_t)s_db_ctx.packets_sent;
}

uint32_t db_get_remaining_bytes(void) {
    if (!s_db_ctx.transfer_active) return 0;
    return s_db_ctx.total_length - s_db_ctx.offset;
}

// Must be called from tud_cdc_line_state_cb when interface opens
void db_set_cdc_endpoint(void) {
    // Endpoint addresses are fixed in descriptors: EP2 IN/OUT for bulk data transfer
    s_ep_out = 0x02; // EP2 OUT (fixed in descriptors)  
    s_ep_in  = 0x82; // EP2 IN (fixed in descriptors)
}

//--------------------------------------------------------------------+
// Transfer Complete Callback - called by TinyUSB on CDC transfer completion
//--------------------------------------------------------------------+
TU_ATTR_WEAK void tud_cdc_tx_complete_cb(uint8_t itf) {
    (void)itf;
    
    if (!s_db_ctx.transfer_active) return;
    
    // Update statistics  
    s_db_ctx.packets_sent++;
    s_db_ctx.total_bytes_sent += DB_BUFFER_SIZE;
    s_db_ctx.offset += DB_BUFFER_SIZE;
    
    // Check for ZLP condition - need to send when total bytes is multiple of MPS
    if (s_db_ctx.zlp_pending && tud_cdc_write_available()) {
        // Send zero-length packet to signal end of transfer
        uint8_t zlp = 0;
        bool result = tud_cdc_write(&zlp, 0);
        
        if (result) {
            s_db_ctx.zlp_pending = false;
        }
    } else if (s_db_ctx.offset >= s_db_ctx.total_length && !s_db_ctx.zlp_pending) {
        // Transfer complete without ZLP needed
        s_db_ctx.transfer_active = false;
    } else if (s_db_ctx.offset < s_db_ctx.total_length && tud_cdc_write_available()) {
        // More data to send - queue next buffer using CDC API
        uint32_t remaining = s_db_ctx.total_length - s_db_ctx.offset;
        uint32_t bytes_to_copy = TU_MIN(remaining, DB_BUFFER_SIZE);
        
        int next_buf = (s_db_ctx.active_buf + 1) & 0x1;
        memcpy(s_db_ctx.buffers[next_buf], s_db_ctx.source_data + s_db_ctx.offset, bytes_to_copy);
        
        // Use CDC write API - it handles endpoint claiming internally
        bool result = tud_cdc_write(s_db_ctx.buffers[next_buf], bytes_to_copy);
        
        if (result) {
            s_db_ctx.active_buf = next_buf;
        } else {
            // Endpoint busy, will retry on next callback
        }
    }
}
