#ifndef DOUBLE_BUFFER_H_
#define DOUBLE_BUFFER_H_

// Include tusb first to get OS layer setup (including FreeRTOS headers when CFG_TUSB_OS=OPT_OS_FREERTOS)
#include "tusb.h"

// Configuration - 512 bytes for high-speed bulk endpoints  
#define DB_BUFFER_SIZE        (TUD_OPT_HIGH_SPEED ? 512 : 64)

typedef struct {
    uint8_t *buffers[2];           // Two DMA-safe buffers
    volatile int active_buf;       // Currently transferring buffer (0 or 1)  
    volatile bool ready_for_fill;  // Buffer is free to be filled
    
    const uint8_t *source_data;    // Source data pointer
    uint32_t total_length;         // Total bytes to send
    uint32_t offset;               // Current offset in source data
    volatile int packets_sent;     // Total packets sent
    volatile uint32_t total_bytes_sent;
    
    volatile bool transfer_active;       // Transfer is ongoing
    volatile bool zlp_pending;           // ZLP needs to be sent
} double_buffer_ctx_t;

// Initialize double-buffering context  
void db_init(void);

// Start bulk transfer - returns false if busy or error
bool db_start_bulk_transfer(const uint8_t *data, uint32_t len);

#if CFG_TUSB_OS == OPT_OS_FREERTOS
// Block until all transfers complete (including ZLP)
// Returns true on completion, false on timeout
bool db_wait_for_completion(TickType_t timeout_ticks);

// High-performance bulk transfer API - blocks until complete
bool db_transfer_block(const uint8_t *data, uint32_t len, TickType_t timeout);
#endif

// Get endpoint address from CDC class after interface opens
void db_set_cdc_endpoint(void);

// Get statistics
uint32_t db_get_total_bytes_sent(void);
uint32_t db_get_packets_sent(void);
uint32_t db_get_remaining_bytes(void);

#endif // DOUBLE_BUFFER_H_
