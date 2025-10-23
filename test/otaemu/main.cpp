#include <iostream>
#include <fstream>
#include <iomanip>
#include <cstdio>   // for std::remove

bool fileExists(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return f.good();
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: app_reader <file_path>" << std::endl;
        return 1;
    }

    std::string filePath = argv[1];

    // Check if file exists
    if (!fileExists(filePath)) {
        std::cerr << "File not found: " << filePath << std::endl;
        return 1;
    }

    // Open file in binary mode
    std::ifstream file(filePath, std::ios::binary);
    if (!file) {
        std::cerr << "Failed to open file." << std::endl;
        return 1;
    }

    // Read first 32 bytes
    char buffer[32] = {0};
    file.read(buffer, sizeof(buffer));
    std::streamsize bytesRead = file.gcount();
    file.close();

    // Print bytes in hexadecimal
    std::cout << "First " << bytesRead << " bytes of " << filePath << ":\n";
    for (int i = 0; i < bytesRead; ++i) {
        std::cout << std::hex << std::setw(2) << std::setfill('0')
                  << static_cast<int>(static_cast<unsigned char>(buffer[i])) << " ";
    }
    std::cout << std::dec << std::endl;

    // Delete file
    if (std::remove(filePath.c_str()) == 0) {
        std::cout << "File deleted successfully." << std::endl;
        return 0;
    } else {
        std::cerr << "Failed to delete file." << std::endl;
        return 1;
    }
}
