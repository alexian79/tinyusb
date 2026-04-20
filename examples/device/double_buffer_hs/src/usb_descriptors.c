/* USB Descriptors for Double Buffer HS Example */

#include "bsp/board_api.h"
#include "tusb.h"

//--------------------------------------------------------------------+
// Device Descriptors
//--------------------------------------------------------------------+
static tusb_desc_device_t const desc_device =
{
  .bLength            = sizeof(tusb_desc_device_t),
  .bDescriptorType    = TUSB_DESC_DEVICE,
  .bcdUSB             = 0x0210,

  // Use Interface Association Descriptor (IAD) for CDC
  .bDeviceClass       = TUSB_CLASS_MISC,
  .bDeviceSubClass    = MISC_SUBCLASS_COMMON,
  .bDeviceProtocol    = MISC_PROTOCOL_IAD,
  
  .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,

  .idVendor           = 0xCafe,
  .idProduct          = 0x5678, // Double Buffer HS Example
  .bcdDevice          = 0x0100,

  .iManufacturer      = 0x01,
  .iProduct           = 0x02,
  .iSerialNumber      = 0x03,

  .bNumConfigurations = 0x01
};

uint8_t const * tud_descriptor_device_cb(void) {
    return (uint8_t const *) &desc_device;
}

//--------------------------------------------------------------------+
// Configuration Descriptor - CDC with bulk endpoints
//--------------------------------------------------------------------+
enum {
  ITF_NUM_CDC_COMM   = 0,
  ITF_NUM_CDC_DATA   = 1,
  ITF_NUM_TOTAL      = 2
};

#if defined(TUD_ENDPOINT_ONE_DIRECTION_ONLY)
  #define EPNUM_NOTIFICATION 0x81
  #define EPNUM_DATA_OUT     0x02
  #define EPNUM_DATA_IN      0x83
#else
  #define EPNUM_NOTIFICATION 0x81
  #define EPNUM_DATA_OUT     0x02  
  #define EPNUM_DATA_IN      0x82
#endif

uint8_t const desc_configuration[] =
{
    // Config number, interface count, string index, total length, attribute, power in mA
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, 
                          (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN), 
                          0x00, 50),
    
    // CDC Descriptor - combines communication and data interfaces
    TUD_CDC_DESCRIPTOR(ITF_NUM_CDC_COMM, 0, 
                       EPNUM_NOTIFICATION, TUD_OPT_HIGH_SPEED ? 64 : 16,
                       EPNUM_DATA_OUT, EPNUM_DATA_IN,
                       TUD_OPT_HIGH_SPEED ? 512 : 64)
};

uint8_t const * tud_descriptor_configuration_cb(uint8_t index) {
    (void) index;
    return desc_configuration;
}

//--------------------------------------------------------------------+
// String Descriptors
//--------------------------------------------------------------------+
enum {
    STRID_LANGID = 0,
    STRID_MANUFACTURER,
    STRID_PRODUCT,
    STRID_SERIAL,
};

static char const *string_desc_arr[] =
{
    (const char[]) { 0x09, 0x04 }, // English
    "TinyUSB",                     
    "Double Buffer HS Bulk Example",  
    NULL,                          
};

static uint16_t _desc_str[32 + 1];

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    (void) langid;
    size_t chr_count;

    switch (index) {
        case STRID_LANGID:
            memcpy(&_desc_str[1], string_desc_arr[0], 2);
            chr_count = 1;
            break;

        case STRID_SERIAL:
            chr_count = board_usb_get_serial(_desc_str + 1, 32);
            break;

        default:
            if (!(index < sizeof(string_desc_arr) / sizeof(string_desc_arr[0]))) 
                return NULL;

            const char *str = string_desc_arr[index];
            chr_count = strlen(str);
            size_t const max_count = sizeof(_desc_str) / sizeof(_desc_str[0]) - 1;
            if (chr_count > max_count) 
                chr_count = max_count;

            for (size_t i = 0; i < chr_count; i++) {
                _desc_str[1 + i] = str[i];
            }
            break;
    }

    _desc_str[0] = (uint16_t) ((TUSB_DESC_STRING << 8) | (2 * chr_count + 2));
    return _desc_str;
}
