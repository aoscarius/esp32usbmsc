// main.cpp
// @author Oscar Castello (aoscarius+git@gmail.com)
#include "FAT12.h"
#include "FATUtils.h"

#include "USB.h"
#include "USBMSC.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <vector>

#define CREATE_DEMO_FILES  // Comment this out to skip creating demo files on startup

// --- Configurations ---
#define DISK_SIZE_BYTES   (1 * 1024 * 1024) // 1MB disk size
#define DISK_SECTOR_SIZE  512               // FAT works with 512 byte blocks
#define DISK_NUM_SECTORS  (DISK_SIZE_BYTES / DISK_SECTOR_SIZE)

// USB MSC disk buffer
uint8_t *msc_disk = nullptr;
// MSC library instance
USBMSC MSC;
// FATFS library instance
FAT12 FAT;

// Used for write protection from MCU when connected to USB host
static bool write_protect = false;

void copyLittleFSToFat();
void copyFatToLittleFS();

// MSC Callbacks
static int32_t onWrite(uint32_t lba, uint32_t offset, uint8_t *buffer, uint32_t bufsize) {
  // Serial.printf("MSC WRITE: lba: %lu, offset: %lu, bufsize: %lu, 0x%02X\r\n", lba, offset, bufsize);
  FAT.checkFileOps(lba, offset, buffer, msc_disk + (lba * DISK_SECTOR_SIZE), bufsize, 
    [](FileOpType op, const char* pname, uint32_t psize, const char* nname, uint32_t nsize) {
        if (op == FileOpType::FILE_CREATE)
            Serial.printf("Created file: %s (%lu bytes)\r\n", nname, nsize);
        else if (op == FileOpType::FILE_DELETE) {
            Serial.printf("Deleted file: %s (%lu bytes)\r\n", pname, psize);
            String path = "/" + String(pname);
            if (LittleFS.exists(path)) {
                if (!LittleFS.remove(path)) {
                    Serial.printf("Error to remove %s from LittleFS\n", path.c_str());
                }
            }
        }
        else if (op == FileOpType::FILE_RENAMED)
            Serial.printf("Renamed file: %s -> %s (%lu -> %lu bytes)\r\n", pname, nname, psize, nsize);
        else if (op == FileOpType::FILE_UPDATE)
            Serial.printf("Updated file: %s (%lu -> %lu bytes)\r\n", nname, psize, nsize);
    });
  memcpy(msc_disk + (lba * DISK_SECTOR_SIZE) + offset, buffer, bufsize);
  return bufsize;
}

static int32_t onRead(uint32_t lba, uint32_t offset, void *buffer, uint32_t bufsize) {
  // Serial.printf("MSC READ: lba: %lu, offset: %lu, bufsize: %lu\r\n", lba, offset, bufsize);
  memcpy(buffer, msc_disk + (lba * DISK_SECTOR_SIZE) + offset, bufsize);
  return bufsize;
}

static bool onStartStop(uint8_t power_condition, bool start, bool load_eject) {
  Serial.printf("MSC START/STOP: power: %u, start: %u, eject: %u\r\n", power_condition, start, load_eject);
  return true;
}

static void usbEventCallback(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data) {
  if (event_base == ARDUINO_USB_EVENTS) {
    arduino_usb_event_data_t *data = (arduino_usb_event_data_t *)event_data;
    switch (event_id) {
      case ARDUINO_USB_STARTED_EVENT: write_protect = true;  Serial.println("USB PLUGGED"); break;
      case ARDUINO_USB_STOPPED_EVENT: write_protect = false; Serial.println("USB UNPLUGGED"); break;
      case ARDUINO_USB_SUSPEND_EVENT: copyFatToLittleFS(); Serial.printf("USB SUSPENDED: remote_wakeup_en: %u\r\n", data->suspend.remote_wakeup_en); break;
      case ARDUINO_USB_RESUME_EVENT:  copyLittleFSToFat(); Serial.println("USB RESUMED"); break;
      default: break;
    }
  }
}

#pragma pack(push,1)
struct BMPHeader {
    uint16_t bfType = 0x4D42; // "BM"
    uint32_t bfSize;
    uint16_t bfReserved1 = 0;
    uint16_t bfReserved2 = 0;
    uint32_t bfOffBits = 54;
};

struct DIBHeader {
    uint32_t biSize = 40;
    int32_t  biWidth = 256;
    int32_t  biHeight = 256; // positive → bottom-up
    uint16_t biPlanes = 1;
    uint16_t biBitCount = 24;
    uint32_t biCompression = 0;
    uint32_t biSizeImage;
    int32_t  biXPelsPerMeter = 2835;
    int32_t  biYPelsPerMeter = 2835;
    uint32_t biClrUsed = 0;
    uint32_t biClrImportant = 0;
};
#pragma pack(pop)

void copyLittleFSToFat() {
    File root = LittleFS.open("/");
    // Check if root opened successfully
    if (!root) {
        Serial.println("Failed to open LittleFS root.");
        return;
    }
    // Check if root is a directory
    if (!root.isDirectory()) {
        Serial.println("LittleFS root is not a directory.");
        root.close();
        return;
    }
    // Iterate over all files in LittleFS and copy them to FAT
    File file = root.openNextFile();
    while (file) {
        String fname = String(file.name()); if (fname.startsWith("/")) fname = fname.substring(1);
        size_t fsize = file.size();
        Serial.printf("Found LittleFS file: %s (%u bytes)\r\n", fname.c_str(), (unsigned)fsize);

        // Read entire file into buffer
        std::vector<uint8_t> buf;
        buf.resize(fsize ? fsize : 1);
        if (fsize) {
            size_t read = file.read(buf.data(), fsize);
            if (read != fsize) {
                Serial.printf("Warning: read %u of %u bytes from %s.\r\n", (unsigned)read, (unsigned)fsize, fname.c_str());
            }
        }

        // Close current file
        file.close();

        // Write to FAT filesystem
        if (!FAT.writeFile(fname.c_str(), buf.data(), fsize)) {
            Serial.printf("Error: cannot write %s into FAT.\r\n", fname.c_str());
        } else {
            Serial.printf("Copied %s -> FAT\r\n", fname.c_str());
        }

        // Move to next file
        file = root.openNextFile();
    }

    root.close();
}

void copyFatToLittleFS() {
    auto files = FAT.listFiles();
    if (files.empty()) {
        Serial.println("Empty FAT filesystem.");
        return;
    }

    for (auto &f : files) {
        Serial.printf("Found FAT file: %s (%u bytes)\r\n", f.name.c_str(), (unsigned)f.size);

        // Read entire file into buffer
        std::vector<uint8_t> buf(f.size ? f.size : 1);
        if (f.size > 0) {
            if (!FAT.readFile(f.name.c_str(), buf)) {
                Serial.printf("Error reading FAT file %s\r\n", f.name.c_str());
                continue;
            }
        }

        // Scrivi il contenuto su LittleFS
        File lf = LittleFS.open(("/" + f.name).c_str(), FILE_WRITE);
        if (!lf) {
            Serial.printf("Error: cannot write file %s into LittleFS.\r\n", f.name.c_str());
            continue;
        }
        if (f.size > 0) {
            lf.write(buf.data(), buf.size());
        }
        lf.close();

        Serial.printf("Copied %s -> LittleFS\r\n", f.name.c_str());
    }
}

// --- Arduino setup() function ---
void setup() {
    Serial.begin(115200);
    Serial.setDebugOutput(true);

    // Wait a bit time NTP sync
    configTime(3600, 0, "pool.ntp.org"); // GMT+1 without DST

    // Mount LittleFS (for future use, not used in this example)
    if (!LittleFS.begin(true)) {
        Serial.println("Error: LittleFS mount failed!");
    } else {
        Serial.println("LittleFS mounted successfully.");
    }

#ifdef CREATE_DEMO_FILES
    // Format LittleFS to ensure a clean state
    LittleFS.format();

    const char *msg = "Hello from LittleFS partition on ESP32!\r\nThis is a test file storaged.\r\n";
    File lf = LittleFS.open("/" + String(to83Filename("lreadme.txt")), FILE_WRITE);
    if (lf) {
        lf.write((const uint8_t*)msg, strlen(msg));
        lf.close();
        Serial.printf("Saved %s -> LittleFS (%u bytes)\r\n", "/littlereadme.txt", (unsigned)strlen(msg));
    } else {
        Serial.printf("Error: cannot open %s for writing in LittleFS.\r\n", "/littlereadme.txt");
    }
#endif

    // Allocate memory for the MSC disk
    msc_disk = (uint8_t *)heap_caps_malloc(DISK_SIZE_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (msc_disk == nullptr) {
      Serial.println("Error in memory allocation for MSC disk!");
      while (1);
    }
    // Zero entire disk buffer
    memset(msc_disk, 0, DISK_SIZE_BYTES);

    // Initialize FAT12 filesystem on the disk buffer
    // use a reasonable number of root entries (e.g. 64 or 128)
    if (!FAT.begin(msc_disk, DISK_NUM_SECTORS, DISK_SECTOR_SIZE, "ESP32MSC", 64))
    {
        Serial.println("FAT12 initialization failed!");
        while (1);
    } else {
        Serial.println("FAT12 initialized successfully.");
    }

    if (!write_protect) {
      // Synchronize files from LittleFS to FAT16
      copyLittleFSToFat();

#ifdef CREATE_DEMO_FILES
      // Create a sample text file
      const char *msg = "Hello from FAT16 on ESP32!\r\nThis is a test file.\r\n";
      if (!FAT.writeFile("README.TXT", (const uint8_t*)msg, strlen(msg))) {
          Serial.println("Error writing README.TXT");
      } else {
          Serial.println("File README.TXT created successfully.");
      }

      // Create a binary file with a repeating pattern
      const uint32_t file_size = 256 * 1024; // 256 KB
      std::vector<uint8_t> buffer(file_size);

      // Fill with repeating pattern 0xBEEF (little endian: 0xEF, 0xBE)
      for (size_t i = 0; i < buffer.size(); i += 2) {
          buffer[i] = 0xEF;     // low byte
          if (i + 1 < buffer.size()) buffer[i + 1] = 0xBE; // high byte
      }

      // Write to FAT16 filesystem
      if (!FAT.writeFile("APP.BIN", buffer.data(), buffer.size())) {
          Serial.println("Error writing APP.BIN");
      } else {
          Serial.println("File APP.BIN (256 KB) created successfully.");
      }

      // Create a simple BMP image file with color bars
      const int width = 256;
      const int height = 256;
      const int rowSize = ((width * 3 + 3) / 4) * 4; // 4-byte aligned
      const int imageSize = rowSize * height;
      const int fileSize = sizeof(BMPHeader) + sizeof(DIBHeader) + imageSize;

      BMPHeader bmp;
      DIBHeader dib;
      bmp.bfSize = fileSize;
      dib.biSizeImage = imageSize;

      uint8_t *msc_bmp = (uint8_t *)heap_caps_malloc(fileSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
      if (msc_bmp == nullptr) {
        Serial.println("Error in memory allocation for BMP buffer!");
      } else {
        // Zero only the BMP buffer (correct size)
        memset(msc_bmp, 0, fileSize);
      }
      
      // Copy headers
      buffer.resize(fileSize); // resize buffer to hold entire BMP file
      memcpy(buffer.data(), &bmp, sizeof(bmp));
      memcpy(buffer.data() + sizeof(bmp), &dib, sizeof(dib));

      // Colors in BGR order
      uint8_t colors[8][3] = {
          {0, 0, 255},     // Red
          {0, 255, 0},     // Green
          {255, 0, 0},     // Blue
          {0, 255, 255},   // Yellow
          {255, 255, 0},   // Cyan
          {255, 0, 255},   // Magenta
          {255, 255, 255}, // White
          {0, 0, 0}        // Black
      };

      // Fill pixel data (bottom-up)
      uint8_t *pixelBase = buffer.data() + sizeof(bmp) + sizeof(dib);
      for (int y = 0; y < height; ++y) {
          uint8_t *rowPtr = pixelBase + (y * rowSize);
          for (int x = 0; x < width; ++x) {
              int bar = x / 32; // 8 bars
              rowPtr[x * 3 + 0] = colors[bar][0]; // B
              rowPtr[x * 3 + 1] = colors[bar][1]; // G
              rowPtr[x * 3 + 2] = colors[bar][2]; // R
          }
      }

      if (!FAT.writeFile("IMAGE.BMP", buffer.data(), buffer.size())) {
          Serial.println("Error writing IMAGE.BMP");
      } else {
          Serial.println("File IMAGE.BMP created successfully.");
      }

      // free temporary BMP buffer
      heap_caps_free(msc_bmp);

      copyFatToLittleFS();
#endif

      // List files in root directory
      auto files = FAT.listFiles();
      Serial.println("ROOT DIRECTORY:");
      for (auto &f : files) {
      Serial.printf("+-- Name: %-12s | Size: %u bytes | Attr: 0x%02X | FirstCluster: %u\r\n",
                    f.name.c_str(),
                    (unsigned)f.size,
                    f.attributes,
                    f.firstCluster);
      }
    }

    // Initialize USB MSC
    USB.onEvent(usbEventCallback);
    MSC.vendorID("ESP32");       //max 8 chars
    MSC.productID("USB_MSC");    //max 16 chars
    MSC.productRevision("1.0");  //max 4 chars
    MSC.onStartStop(onStartStop);
    MSC.onRead(onRead);
    MSC.onWrite(onWrite);
    // Set media present to true to avoid SCSI sense errors
    MSC.mediaPresent(true);
    // Start MSC with the disk buffer
    MSC.begin(DISK_SIZE_BYTES / DISK_SECTOR_SIZE, DISK_SECTOR_SIZE);
    USB.begin();
}

// --- Arduino loop() function ---
void loop() {
    // Keep the sketch running
    delay(1000);
}
