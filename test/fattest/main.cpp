#include <iostream>
#include <fstream>
#include <vector>
#include <cstring>

#define TEST_FAT12
// #define TEST_FAT16

#ifdef TEST_FAT12
#include "FAT12.h"
#endif

#ifdef TEST_FAT16
#include "FAT16.h"
#endif

int main() {
    // Test parameters
    const uint32_t SECTOR_SIZE = 512;
#ifdef TEST_FAT12
    // --- TEST FAT12 (1.44MB floppy) ---
    {
        const uint32_t SECTORS = 2880; // 1.44 MB floppy
        std::vector<uint8_t> disk(SECTORS * SECTOR_SIZE);

        FAT12 fs12;
        if (!fs12.begin(disk.data(), SECTORS, SECTOR_SIZE, "FAT12TEST", 224)) {
            std::cerr << "FAT12 init error\n";
            return 1;
        }

        const char* msg = "Hello from FAT12!";
        if (!fs12.writeFile("HELLO.TXT", reinterpret_cast<const uint8_t*>(msg), strlen(msg))) {
            std::cerr << "FAT12 write error\n";
            return 1;
        }

        std::vector<uint8_t> out;
        if (fs12.readFile("HELLO.TXT", out)) {
            std::cout << "[FAT12] File read: " << std::string(out.begin(), out.end()) << "\n";
        }

        std::ofstream f("fat12.img", std::ios::binary);
        f.write(reinterpret_cast<char*>(disk.data()), disk.size());
        f.close();
        std::cout << "[FAT12] Image saved: fat12.img\n";
    }
#endif
#ifdef TEST_FAT16
    // --- TEST FAT16 (small 16MB disk) ---
    {
        const uint32_t SECTORS = 32768; // 16MB (32768 * 512)
        std::vector<uint8_t> disk(SECTORS * SECTOR_SIZE);

        FAT16 fs16;
        if (!fs16.begin(disk.data(), SECTORS, SECTOR_SIZE, "FAT16TEST", 512)) {
            std::cerr << "FAT16 init error\n";
            return 1;
        }

        const char* msg = "Hello from FAT16!";
        if (!fs16.writeFile("HELLO.TXT", reinterpret_cast<const uint8_t*>(msg), strlen(msg))) {
            std::cerr << "FAT16 write error\n";
            return 1;
        }

        std::vector<uint8_t> out;
        if (fs16.readFile("HELLO.TXT", out)) {
            std::cout << "[FAT16] File read: " << std::string(out.begin(), out.end()) << "\n";
        }

        std::ofstream f("fat16.img", std::ios::binary);
        f.write(reinterpret_cast<char*>(disk.data()), disk.size());
        f.close();
        std::cout << "[FAT16] Image saved: fat16.img\n";
    }
#endif

    std::cout << "Test completed.\n";
    return 0;
}
