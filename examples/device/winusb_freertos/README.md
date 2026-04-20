# WinUSB FreeRTOS Example

A simple bulk device example using TinyUSB with FreeRTOS, featuring WinUSB driver support on Windows.

## Features

- **FreeRTOS-based**: Uses FreeRTOS for task management (device stack, LED blinker, bulk transfer handler)
- **WinUSB Support**: Automatically installs WinUSB driver on Windows 10/11 via Microsoft OS 2.0 descriptors
- **Simple Bulk Interface**: 
  - 1 Vendor interface with bulk endpoints
  - 1 Bulk OUT endpoint (host → device)
  - 1 Bulk IN endpoint (device → host)
- **Echo Functionality**: Echoes back any data received from the host

## Windows Compatibility

When connected to a Windows PC:
1. Device enumerates as "WinUSB Bulk Device" 
2. WinUSB driver is automatically installed via Microsoft OS 2.0 descriptors
3. The device appears in Device Manager under "Universal Serial Bus devices"

### Supported Windows Versions
- **Windows 10/11**: Automatic WinUSB installation (no manual intervention required)
- **Windows 8.1+**: Full support with automatic driver installation

## USB Descriptors

The example includes:
- **Device Descriptor**: Standard USB device descriptor
- **Configuration Descriptor**: Single configuration with vendor interface + bulk endpoints  
- **BOS Descriptor**: Microsoft OS 2.0 capability for WinUSB identification
- **Microsoft OS 2.0 Descriptors**: 
  - Compatible ID: "WINUSB" (triggers WinUSB driver)
  - DeviceInterfaceGUID: `{975F44D9-0D08-43FD-8B3E-127CA8AFFF9D}` (standard WinUSB GUID)

## Building

### For STM32N657 Discovery Kit
```bash
cd build_dk
cmake .. -DBOARD=stm32n6570dk -DTOOLCHAIN=gcc
make
```

### For STM32N657 Nucleo Board  
```bash
cd build_nucleo
cmake .. -DBOARD=stm32n657nucleo -DTOOLCHAIN=gcc
make
```

## Flashing

Use your preferred flashing tool:
- **ST-Link**: `st-flash write winusb_freertos.elf 0x8000000`
- **OpenOCD**: Configure for STM32N6 and flash
- **J-Link**: Use J-Flash or similar tools

## Usage Example (Python)

```python
import usb.core, usb.util, time

# Find the device by VID/PID
dev = usb.core.find(idVendor=0xCafe, idProduct=0x1234)
assert dev is not None, "Device not found"

# Set default configuration  
dev.set_configuration()

# Get endpoint info
cfg = dev.get_active_configuration()
intf = cfg[(0, 0)]  # Interface 0, Alternate setting 0

ep_out = usb.util.find_descriptor(intf, custom_match=lambda e: usb.util.endpoint_direction(e.bEndpointAddress) == usb.util.ENDPOINT_OUT)
ep_in = usb.util.find_descriptor(intf, custom_match=lambda e: usb.util.endpoint_direction(e.bEndpointAddress) == usb.util.ENDPOINT_IN)

# Write data (echo back)
data = b'Hello WinUSB!'
written = ep_out.write(data)
print(f"Wrote {written} bytes")

# Read echo response
response = ep_in.read(len(data), timeout=1000)
print(f"Received: {response}")
```

## File Structure

```
winusb_freertos/
├── CMakeLists.txt          # CMake build configuration
└── src/
    ├── main.c              # FreeRTOS tasks and vendor control handler
    ├── tusb_config.h       # TinyUSB configuration (vendor class enabled)
    ├── usb_descriptors.c   # USB descriptors including WinUSB support
    └── usb_descriptors.h   # Vendor request codes definition
```

## Technical Details

### Endpoint Configuration
| Endpoint | Direction | Type | Size |
|----------|-----------|------|------|
| EP3 OUT  | Host→Dev  | Bulk | 64B (FS) / 512B (HS) |
| EP3 IN   | Dev→Host  | Bulk | 64B (FS) / 512B (HS) |

### FreeRTOS Tasks
- **usbd** (highest priority): USB device stack processing
- **bulk**: Bulk transfer handler and echo logic  
- **blinky** (lowest priority): LED status indicator

## License

MIT License - See LICENSE file in TinyUSB root directory.
