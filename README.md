# ESP32 USB Mass Storage Class (MSC) with FAT12/FAT16

This project implements a USB Mass Storage Class device on ESP32, creating a virtual USB drive that appears on your computer when connected. The device uses a FAT12 filesystem stored in PSRAM and includes sample files.

## Features

- **USB MSC Device**: ESP32 appears as a removable USB drive
- **FAT12 Filesystem**: Compatible with all operating systems
- **FAT16 Filesystem**: Compatible with all operating systems
- **PSRAM Storage**: Uses external PSRAM for 1MB virtual disk
- **Sample Files**: Automatically creates README.TXT and APP.BIN files
- **Write Protection**: Prevents MCU writes when USB is connected
- **Hot-plug Support**: Handles USB connect/disconnect events

## Hardware Requirements

- ESP32-S2, ESP32-S3, or ESP32-C3 (with native USB support)
- PSRAM module (for 1MB disk storage)
- USB cable for connection to computer

## File Structure

```
src/
├── main.cpp         # Main application code
├── FAT12.cpp        # FAT12 filesystem implementation
└── FAT16.cpp        # FAT16 filesystem implementation
include/
├── FAT12.h          # FAT12 filesystem library header
├── FAT16.h          # FAT16 filesystem library header
└── FATUtils.h       # Simple utils collection for FAT naming convention
tests
├── fattest          # FATxx filesystem test generator
└── otaemu           # Emulator for OTA process on MSC
```

## Configuration

### Disk Settings
```cpp
#define DISK_SIZE_BYTES   (1 * 1024 * 1024) // 1MB disk size
#define DISK_SECTOR_SIZE  512               // Standard sector size
#define DISK_NUM_SECTORS  (DISK_SIZE_BYTES / DISK_SECTOR_SIZE)
```

### Partition Table
Update `partitions.csv`:
```csv
# Name,     Type, SubType, Offset,  Size,      Flags
nvs,        data, nvs,     ,        20K,
otadata,    data, ota,     ,        8K,
app0,       app,  ota_0,   ,        1M,
app1,       app,  ota_1,   ,        1M,
spiffs,     data, spiffs,  ,        1M,
coredump,   data, coredump,,        64K
```

## Usage

1. **Build and Flash**: Upload the code to your ESP32
2. **Connect USB**: Connect ESP32 to computer via USB
3. **Access Drive**: The ESP32 will appear as a removable drive
4. **View Files**: You'll see `README.TXT` and `APP.BIN` files

### Sample Files Created

- **README.TXT**: Text file with welcome message
- **APP.BIN**: 256KB binary file with 0xBEEF pattern

## Code Structure

### Main Components

- **Memory Allocation**: Uses PSRAM for disk buffer storage
- **FAT12 Initialization**: Creates filesystem with volume label "ESP32MSC"
- **USB MSC Callbacks**: Handles read/write operations from host
- **File Creation**: Automatically creates sample files on startup

### USB Events

The code handles these USB events:
- `USB_PLUGGED`: Enables write protection
- `USB_UNPLUGGED`: Disables write protection
- `USB_SUSPENDED`: Logs suspend state
- `USB_RESUMED`: Logs resume event

## API Reference

### MSC Callbacks

```cpp
static int32_t onRead(uint32_t lba, uint32_t offset, void *buffer, uint32_t bufsize)
static int32_t onWrite(uint32_t lba, uint32_t offset, uint8_t *buffer, uint32_t bufsize)
static bool onStartStop(uint8_t power_condition, bool start, bool load_eject)
```

### FAT12 Operations

```cpp
FAT.begin(msc_disk, DISK_NUM_SECTORS, DISK_SECTOR_SIZE, "ESP32MSC", 128);
FAT.writeFile("filename.txt", data, size);
```

## Troubleshooting

### Common Issues

1. **Memory Allocation Failed**
   - Ensure PSRAM is enabled in menuconfig
   - Check available PSRAM size

2. **Drive Not Recognized**
   - Verify USB cable supports data transfer
   - Check ESP32 model supports native USB

3. **Files Not Visible**
   - Ensure FAT12 initialization succeeded
   - Check file creation return values

### Debug Output

Enable serial debug output to monitor:
- Memory allocation status
- FAT12 initialization
- USB events
- Read/write operations

## Performance Notes

- **Read Speed**: ~1-2 MB/s (limited by USB Full Speed)
- **Write Speed**: ~500KB/s - 1MB/s
- **Capacity**: 1MB (configurable up to available PSRAM)

## License

This project is open source. Please check individual library licenses for FAT12 implementation.

## Contributing

1. Fork the repository
2. Create a feature branch
3. Make your changes
4. Submit a pull request

## Changelog

### v1.0
- Initial release with FAT12/16 support
- USB MSC implementation
- Sample file creation
- Write protection during USB connection
