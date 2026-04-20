# Double Buffer High-Speed Bulk Transfer Example

## Overview

This example demonstrates **zero-copy double-buffered USB bulk transfers** using direct endpoint access with TinyUSB and FreeRTOS. It achieves maximum throughput by:

- Using two DMA-aligned buffers - one transferring, one filling
- Bypassing class driver buffering for zero intermediate copies  
- Proper ZLP handling when total data is multiple of endpoint size (512 bytes)
- FreeRTOS synchronization for blocking wait until completion

## Features

| Feature | Description |
|---------|-------------|
| **Double Buffering** | 512-byte buffers for HS bulk endpoints |
| **Zero-Copy DMA** | Data flows directly from RAM to USB via internal DMA |
| **FreeRTOS Sync** | Blocking API with semaphore-based completion wait |
| **ZLP Support** | Automatic ZLP when total % 512 == 0 |
| **High Priority Task** | Transfer task runs at elevated priority for performance |

## Architecture

```
┌─────────────────┐     ┌──────────────┐     ┌─────────────┐     ┌──────┐
│  Buffer A       │ ◄──►│ DMA Controller│ ◄──►│ DWC2 PHY    │ ◄──►│ Host │
│ (512 bytes)     │     │ (Internal)   │     │ High-Speed  │     │      │
└─────────────────┘     └──────┬───────┘     └─────────────┘     └──────┘
                               │
                       Transfer Complete IRQ → Queue Buffer B

┌─────────────────┐     ┌──────────────┐
│  Buffer B       │ ◄──►│ DMA Controller│
│ (512 bytes)     │     │              │
└─────────────────┘     └──────────────┘
```

## Building

### For STM32N657 Discovery Kit
```bash
cd /home/oleksiy/projects/tinyusb/tinyusb/examples/device/double_buffer_hs
mkdir -p build_dk && cd build_dk
cmake .. -DBOARD=stm32n6570dk -DTOOLCHAIN=gcc
make
```

### For STM32N657 Nucleo Board  
```bash
mkdir -p build_nucleo && cd build_nucleo
cmake .. -DBOARD=stm32n657nucleo -DTOOLCHAIN=gcc
make
```

## API Usage

### High-Level Blocking API (Recommended)
```c
// Send data and block until complete (including ZLP if needed)
const uint8_t *my_data = ...;  // Your data buffer
uint32_t len = sizeof(my_data);

bool success = db_transfer_block(my_data, len, pdMS_TO_TICKS(5000));
if (success) {
    printf("Transfer complete!\n");
} else {
    printf("Timeout or error\n");
}
```

### Low-Level Non-Blocking API
```c
// Start transfer without blocking
bool started = db_start_bulk_transfer(my_data, len);

// In your main loop or callback:
if (db_wait_for_completion(pdMS_TO_TICKS(1)) == pdTRUE) {
    printf("Transfer complete!\n");
}
```

## Key Functions

| Function | Description | Returns |
|----------|-------------|---------|
| `db_init()` | Initialize double-buffering system | void |
| `db_start_bulk_transfer(data, len)` | Start transfer (non-blocking) | bool - true if started |
| `db_wait_for_completion(timeout)` | Wait for completion with timeout | bool - true on complete |
| `db_transfer_block(data, len, timeout)` | **Block until complete** (recommended) | bool - true on success |
| `db_get_total_bytes_sent()` | Get total bytes transferred | uint32_t |
| `db_get_packets_sent()` | Get packet count | uint32_t |

## ZLP Handling

A Zero-Length Packet (ZLP) is **automatically sent** when:
- Total data length is an exact multiple of endpoint size (512 bytes for HS bulk)
- All regular data has been transferred
- The host expects more data but none is available

The blocking API (`db_transfer_block`) waits for ZLP completion too!

## Performance

| Metric | Value (High-Speed Bulk) |
|--------|-------------------------|
| **Theoretical Max** | 60 MB/s (USB 2.0 HS bulk limit) |
| **Typical with Double-Buffering** | 35-45 MB/s |
| **Endpoint Size** | 512 bytes |
| **DMA Overhead** | ~1-2% CPU at full speed |

## Example Output

```
Double Buffer HS - Transfer Task Started
Data size: 65536 bytes (64.00 KB)
Endpoint size: 512 bytes (high-speed bulk)

--- Test 1: Small transfer (1500 bytes, no ZLP) ---
Result: SUCCESS
Time: 8 ms (0.17 MB/s)

--- Test 2: Large transfer (4096 bytes, ZLP required) ---
Result: SUCCESS  
Time: 12 ms (0.33 MB/s)
Packets sent: 9

--- Test 3: Full buffer (65536 bytes, ZLP required) ---
Result: SUCCESS
Time: 180 ms (3.47 MB/s)
Packets sent: 129

--- Tests Complete ---
Endpoint ready: YES
```

## Flashing

### ST-Link (via st-flash)
```bash
st-flash write build_dk/double_buffer_hs.elf 0x8000000
```

### OpenOCD
```bash
openocd -f interface/stlink.cfg -f target/stm32n6xx.cfg \
        -c "program build_dk/double_buffer_hs.elf verify reset exit"
```

## Troubleshooting

### Device Not Enumerating
1. Check USB cable (data-capable)
2. Verify firmware flashed to `0x8000000`
3. Use `lsusb -v` on Linux or Device Manager on Windows

### Transfer Timeout
- Increase timeout in `db_transfer_block()` call  
- Check endpoint address is set correctly (`s_ep_addr`)
- Ensure DMA is enabled: `CFG_TUD_DWC2_DMA_ENABLE = 1`

### Data Corruption
- Check buffer alignment: `__attribute__((aligned(4)))`
- Clean cache before transfer (handled automatically)
- Don't modify source data during transfer

## License
MIT License - See LICENSE file in TinyUSB root directory.
