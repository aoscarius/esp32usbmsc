// FAT12.cpp
// @author Oscar Castello (aoscarius+git@gmail.com)
#include "FAT12.h"

#include <time.h>
#include <cstring>
#include <cctype>
#include <algorithm>
#include <iostream>

// Fixed simple timestamp used for created/modified fields
static const uint16_t FIXED_YEAR = 2025;
static const uint8_t  FIXED_MONTH = 8;
static const uint8_t  FIXED_DAY = 1;
static const uint8_t  FIXED_HOUR = 0;
static const uint8_t  FIXED_MINUTE = 0;
static const uint8_t  FIXED_SECOND = 0;

FAT12::FAT12() = default;
// FAT12::FAT12()
//     : disk_array(nullptr),
//       disk_sectors(0),
//       sector_size(512),
//       max_root_entries(512),
//       boot_sector_start(0),
//       fat_table_start(0),
//       root_dir_start(0),
//       data_region_start(0),
//       root_dir_sectors(0),
//       data_sectors(0),
//       total_clusters(0),
//       sectors_per_cluster(1),
//       fat_tables_num(2),
//       sectors_per_table(0),
//       boot_sector_ptr(nullptr),
//       fat_table(nullptr),
//       root_dir(nullptr)
// {}

bool FAT12::begin(uint8_t* arr, uint32_t total_sectors, uint16_t sec_size,
                  const char* root_label, uint16_t max_entries) {
    if (!arr || total_sectors == 0 || sec_size == 0) return false;

    disk_array = arr;
    disk_sectors = total_sectors;
    sector_size = sec_size;
    max_root_entries = max_entries ? max_entries : 512;

    fat_tables_num = 2;
    sectors_per_cluster = 1;

    calculateOffsetsAndTables();

    boot_sector_ptr = reinterpret_cast<BootSector12*>(disk_array + boot_sector_start * sector_size);
    fat_table = disk_array + fat_table_start * sector_size;
    root_dir = reinterpret_cast<DirEntry*>(disk_array + root_dir_start * sector_size);

    format(root_label ? root_label : "NO NAME");

    return true;
}

void FAT12::calculateOffsetsAndTables() {
    uint32_t reserved = 1; // boot sector
    uint32_t rdir_sectors = (max_root_entries * DIR_ENTRY_SIZE + (sector_size - 1)) / sector_size;
    uint32_t spc = sectors_per_cluster;
    uint32_t fat_sectors = 1;
    uint32_t last_fat_sectors = 0;

    for (int iter = 0; iter < 16 && fat_sectors != last_fat_sectors; ++iter) {
        last_fat_sectors = fat_sectors;

        uint32_t fat_region = fat_tables_num * fat_sectors;
        uint32_t data_start = reserved + fat_region + rdir_sectors;
        uint32_t data_sectors_local = (disk_sectors > data_start) ? (disk_sectors - data_start) : 0;
        uint32_t total_clusters_local = (spc == 0) ? 0 : (data_sectors_local / spc);

        uint32_t required_fat_bytes = ((total_clusters_local + 2) * 3) / 2; // 12-bit entries
        fat_sectors = (required_fat_bytes + sector_size - 1) / sector_size;
    }

    boot_sector_start = 0;
    sectors_per_table = std::max<uint32_t>(1, last_fat_sectors);
    root_dir_sectors = rdir_sectors;
    fat_table_start = boot_sector_start + 1;
    root_dir_start = fat_table_start + (fat_tables_num * sectors_per_table);
    data_region_start = root_dir_start + root_dir_sectors;

    data_sectors = (disk_sectors > data_region_start) ? (disk_sectors - data_region_start) : 0;
    total_clusters = (sectors_per_cluster == 0) ? 0 : (data_sectors / sectors_per_cluster);
}

void FAT12::format(const char* root_label) {
    std::memset(disk_array, 0, (size_t)disk_sectors * sector_size);

    createBootSector(root_label);
    createFatTable();
    createRootDir(root_label);
    writeFatMirror();
}

void FAT12::createBootSector(const char* root_label) {
    BootSector12* bs = boot_sector_ptr;
    std::memset(bs, 0, sizeof(BootSector12));

    bs->jump_instruction[0] = 0xEB;
    bs->jump_instruction[1] = 0x3C;
    bs->jump_instruction[2] = 0x90;
    std::memcpy(bs->oem_name, "MSDOS5.0", 8);

    bs->bytes_per_sector = static_cast<uint16_t>(sector_size);
    bs->sectors_per_cluster = static_cast<uint8_t>(sectors_per_cluster);
    bs->reserved_sectors_count = 1;
    bs->file_alloc_tables_num = fat_tables_num;
    bs->max_root_dir_entries = static_cast<uint16_t>(max_root_entries);
    bs->total_sectors_16 = (disk_sectors < 0x10000) ? static_cast<uint16_t>(disk_sectors) : 0;
    bs->media_descriptor = 0xF8;
    bs->sectors_per_alloc_table = static_cast<uint16_t>(sectors_per_table);
    bs->sectors_per_track = 1;
    bs->num_heads = 1;
    bs->hidden_sectors_count = 0;
    bs->total_sectors_32 = disk_sectors;

    bs->physical_drive_number = 0x80;
    bs->reserved = 0;
    bs->extended_boot_signature = 0x29;
    bs->serial_number = 0x12345678;

    char label_buf[11];
    std::memset(label_buf, ' ', 11);
    if (root_label) {
        size_t inlen = std::min<size_t>(11, std::strlen(root_label));
        for (size_t i = 0; i < inlen; ++i) label_buf[i] = root_label[i];
    }
    std::memcpy(bs->volume_label, label_buf, 11);
    std::memcpy(bs->file_system_type, "FAT12   ", 8);

    bs->boot_signature = 0xAA55;
}

void FAT12::createFatTable() {
    std::memset(fat_table, 0, sectors_per_table * sector_size);

    setFatEntry(0, 0xFF8); // media + reserved
    setFatEntry(1, 0xFFF); // reserved
}

void FAT12::createRootDir(const char* root_label) {
    uint8_t* rptr = reinterpret_cast<uint8_t*>(root_dir);
    std::memset(rptr, 0x00, root_dir_sectors * sector_size);

    DirEntry* vol = &root_dir[0];
    std::memset(vol, 0x00, sizeof(DirEntry));
    char label11[11];
    std::memset(label11, ' ', 11);
    if (root_label) {
        size_t len = std::min<size_t>(11, std::strlen(root_label));
        for (size_t i = 0; i < len; ++i) label11[i] = root_label[i];
    }
    std::memcpy(vol->name, label11, 11);
    vol->attributes = FILE_ATTR_VOLUME_LABEL;
    vol->file_size = 0;
    vol->first_cluster_low = 0;
}

void FAT12::writeFatMirror() {
    size_t fat_bytes = sectors_per_table * sector_size;
    uint8_t* primary_ptr = fat_table;
    for (uint8_t ft = 1; ft < fat_tables_num; ++ft) {
        uint8_t* mirror_ptr = disk_array + (fat_table_start + ft * sectors_per_table) * sector_size;
        std::memcpy(mirror_ptr, primary_ptr, fat_bytes);
    }
}

uint16_t FAT12::getFatEntry(uint16_t cluster) {
    size_t index = (cluster * 3) / 2;
    uint16_t val = fat_table[index] | (fat_table[index + 1] << 8);
    if (cluster & 1) {
        val >>= 4;
    } else {
        val &= 0x0FFF;
    }
    return val;
}

void FAT12::setFatEntry(uint16_t cluster, uint16_t value) {
    size_t index = (cluster * 3) / 2;
    uint16_t cur = fat_table[index] | (fat_table[index + 1] << 8);

    if (cluster & 1) {
        cur &= 0x000F;
        cur |= (value << 4);
    } else {
        cur &= 0xF000;
        cur |= (value & 0x0FFF);
    }

    fat_table[index] = cur & 0xFF;
    fat_table[index + 1] = (cur >> 8) & 0xFF;
}

void FAT12::getShortName(const char* filename, char short_name[11]) {
    std::memset(short_name, ' ', 11);
    if (!filename) return;

    std::string full(filename);
    while (!full.empty() && std::isspace((unsigned char)full.back())) full.pop_back();

    size_t dot = full.find('.');
    std::string base = (dot == std::string::npos) ? full : full.substr(0, dot);
    std::string ext  = (dot == std::string::npos) ? ""  : full.substr(dot + 1);

    auto trim = [](std::string &s) {
        size_t a = 0;
        while (a < s.size() && std::isspace((unsigned char)s[a])) ++a;
        size_t b = s.size();
        while (b > a && std::isspace((unsigned char)s[b-1])) --b;
        s = s.substr(a, b - a);
    };
    trim(base);
    trim(ext);

    for (size_t i = 0; i < base.size() && i < 8; ++i) {
        short_name[i] = static_cast<char>(std::toupper((unsigned char)base[i]));
    }
    for (size_t i = 0; i < ext.size() && i < 3; ++i) {
        short_name[8 + i] = static_cast<char>(std::toupper((unsigned char)ext[i]));
    }
}

void FAT12::encodeTimeDate(uint16_t& out_time, uint16_t& out_date,
                          uint16_t year, uint8_t month, uint8_t day,
                          uint8_t hour, uint8_t minute, uint8_t second) {
    uint16_t t = (static_cast<uint16_t>(hour & 0x1F) << 11) |
                 (static_cast<uint16_t>(minute & 0x3F) << 5) |
                 (static_cast<uint16_t>((second / 2) & 0x1F));
    uint16_t y = 0;
    if (year >= 1980) y = static_cast<uint16_t>((year - 1980) & 0x7F);
    uint16_t d = (y << 9) | (static_cast<uint16_t>(month & 0x0F) << 5) | (static_cast<uint16_t>(day & 0x1F));

    out_time = t;
    out_date = d;
}

DirEntry* FAT12::findFileEntry(const char* filename) {
    if (!root_dir || !filename) return nullptr;
    char search_name[11];
    getShortName(filename, search_name);

    for (uint32_t i = 0; i < max_root_entries; ++i) {
        uint8_t first = static_cast<uint8_t>(root_dir[i].name[0]);
        if (first == 0x00) break;
        if (first == 0xE5) continue;
        if (root_dir[i].attributes & FILE_ATTR_VOLUME_LABEL) continue;
        if (std::memcmp(root_dir[i].name, search_name, 11) == 0) {
            return &root_dir[i];
        }
    }
    return nullptr;
}

DirEntry* FAT12::findFreeRootEntry() {
    if (!root_dir) return nullptr;
    for (uint32_t i = 1; i < max_root_entries; ++i) {
        uint8_t first = static_cast<uint8_t>(root_dir[i].name[0]);
        if (first == 0x00 || first == 0xE5) {
            return &root_dir[i];
        }
    }
    return nullptr;
}

bool FAT12::findFreeCluster(uint16_t& cluster) {
    for (uint16_t i = 2; i < total_clusters + 2 && i < 0xFFF; ++i) {
        if (getFatEntry(i) == 0x000) {
            cluster = i;
            return true;
        }
    }
    return false;
}

bool FAT12::allocateClusterChain(uint16_t& start_cluster, uint32_t needed_clusters) {
    start_cluster = 0;
    if (needed_clusters == 0) return true;

    std::vector<uint16_t> allocated;
    allocated.reserve(needed_clusters);

    for (uint32_t i = 0; i < needed_clusters; ++i) {
        uint16_t c = 0;
        if (!findFreeCluster(c)) {
            for (uint16_t ac : allocated) setFatEntry(ac, 0x000);
            return false;
        }
        setFatEntry(c, 0xFF7); // temporary mark
        allocated.push_back(c);
    }

    for (size_t i = 0; i < allocated.size(); ++i) {
        uint16_t cur = allocated[i];
        if (i + 1 < allocated.size()) {
            setFatEntry(cur, allocated[i + 1]);
        } else {
            setFatEntry(cur, 0xFFF); // EOF
        }
    }

    start_cluster = allocated[0];
    writeFatMirror();
    return true;
}

uint32_t FAT12::clusterToSector(uint16_t cluster) {
    if (cluster < 2) return 0;
    return data_region_start + static_cast<uint32_t>(cluster - 2) * sectors_per_cluster;
}

bool FAT12::updateRootEntry(DirEntry* entry_ptr, const char* filename,
                           uint32_t size, uint16_t start_cluster) {
    if (!entry_ptr || !filename) return false;

    getShortName(filename, entry_ptr->name);
    entry_ptr->attributes = FILE_ATTR_ARCHIVE;
    entry_ptr->nt_reserved = 0x00;
    entry_ptr->ctime_tenths = 0;
    
    // Get local time (updated with ntp if available at startup)
    time_t now = time(nullptr);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    // If local time is invalid (e.g. not set), use fixed timestamp
    if (now < 3600 * 24) {
        tm_now.tm_year = FIXED_YEAR - 1900; tm_now.tm_mon = FIXED_MONTH - 1; tm_now.tm_mday = FIXED_DAY;
        tm_now.tm_hour = FIXED_HOUR; tm_now.tm_min = FIXED_MINUTE; tm_now.tm_sec = FIXED_SECOND;
    }

    uint16_t t, d;
    encodeTimeDate(t, d, tm_now.tm_year + 1900, tm_now.tm_mon + 1, tm_now.tm_mday,
                         tm_now.tm_hour, tm_now.tm_min, tm_now.tm_sec);

    entry_ptr->ctime = t;
    entry_ptr->cdate = d;
    entry_ptr->adate = d;
    entry_ptr->mtime = t;
    entry_ptr->mdate = d;
    entry_ptr->first_cluster_hi = 0;
    entry_ptr->first_cluster_low = start_cluster;
    entry_ptr->file_size = size;

    return true;
}

bool FAT12::writeFile(const char* filename, const uint8_t* data, uint32_t size) {
    if (!filename || !disk_array) return false;

    DirEntry* existing = findFileEntry(filename);
    if (existing) deleteFile(filename);

    DirEntry* free_entry = findFreeRootEntry();
    if (!free_entry) return false;

    uint32_t needed_sectors = (size + sector_size - 1) / sector_size;
    uint32_t needed_clusters = (needed_sectors + sectors_per_cluster - 1) / sectors_per_cluster;

    uint16_t start_cluster = 0;
    if (needed_clusters > 0) {
        if (!allocateClusterChain(start_cluster, needed_clusters)) return false;
    }

    if (needed_clusters > 0) {
        uint16_t current_cluster = start_cluster;
        uint32_t bytes_written = 0;
        uint32_t remaining = size;

        while (current_cluster >= 2 && current_cluster <= 0xFF6 && remaining > 0) {
            uint32_t sector = clusterToSector(current_cluster);
            if (sector >= disk_sectors) break;
            uint8_t* sector_ptr = getSector(sector);
            if (!sector_ptr) break;

            uint32_t cluster_bytes = static_cast<uint32_t>(sector_size) * sectors_per_cluster;
            uint32_t write_len = std::min(cluster_bytes, remaining);

            std::memcpy(sector_ptr, data + bytes_written, write_len);

            bytes_written += write_len;
            remaining -= write_len;

            uint16_t next = getFatEntry(current_cluster);
            if (next == 0xFF7) { setFatEntry(current_cluster, 0xFFF); next = 0xFFF; }
            current_cluster = next;
        }
        writeFatMirror();
    }

    if (!updateRootEntry(free_entry, filename, size, start_cluster)) return false;
    return true;
}

bool FAT12::readFile(const char* filename, std::vector<uint8_t>& out) {
    if (!filename) return false;
    DirEntry* entry = findFileEntry(filename);
    if (!entry) return false;

    out.clear();
    out.reserve(entry->file_size);

    uint16_t current_cluster = entry->first_cluster_low;
    uint32_t remaining = entry->file_size;

    while (current_cluster >= 2 && current_cluster <= 0xFF6 && remaining > 0) {
        uint32_t sector = clusterToSector(current_cluster);
        if (sector >= disk_sectors) break;
        uint8_t* sector_ptr = getSector(sector);
        if (!sector_ptr) break;

        uint32_t cluster_bytes = static_cast<uint32_t>(sector_size) * sectors_per_cluster;
        uint32_t read_len = std::min(cluster_bytes, remaining);

        out.insert(out.end(), sector_ptr, sector_ptr + read_len);

        remaining -= read_len;

        uint16_t next = getFatEntry(current_cluster);
        if (next == 0xFF7) next = 0xFFF;
        current_cluster = next;
    }
    return true;
}

void FAT12::clearClusterChain(uint16_t start_cluster) {
    uint16_t cur = start_cluster;
    while (cur >= 2 && cur <= 0xFF6) {
        uint16_t next = getFatEntry(cur);
        setFatEntry(cur, 0x000);
        if (next == cur) break;
        cur = next;
    }
    writeFatMirror();
}

bool FAT12::deleteFile(const char* filename) {
    if (!filename) return false;
    DirEntry* entry = findFileEntry(filename);
    if (!entry) return false;

    entry->name[0] = static_cast<char>(0xE5);

    uint16_t start = entry->first_cluster_low;
    if (start >= 2 && start <= 0xFF6) clearClusterChain(start);

    entry->first_cluster_low = 0;
    entry->file_size = 0;
    return true;
}

uint32_t FAT12::sizeFile(const char* filename) {
    DirEntry* entry = findFileEntry(filename);
    return (entry) ? entry->file_size : 0;
}

std::vector<FileInfo> FAT12::listFiles() {
    std::vector<FileInfo> files;
    if (!root_dir) return files;

    for (uint32_t i = 0; i < max_root_entries; ++i) {
        uint8_t first = static_cast<uint8_t>(root_dir[i].name[0]);
        if (first == 0x00) break;   // end of dir
        if (first == 0xE5) continue; // deleted entry
        if (root_dir[i].attributes & FILE_ATTR_VOLUME_LABEL) continue;

        FileInfo fi;
        char rawname[12];
        std::memcpy(rawname, root_dir[i].name, 11);
        rawname[11] = '\0';

        // Trim spaces and insert dot before extension
        std::string base(rawname, 8);
        std::string ext(rawname + 8, 3);

        // Remove trailing spaces
        auto trim = [](std::string &s) {
            while (!s.empty() && s.back() == ' ') s.pop_back();
        };
        trim(base);
        trim(ext);

        std::string finalName = base;
        if (!ext.empty()) {
            finalName += ".";
            finalName += ext;
        }

        fi.name = finalName;
        fi.size = root_dir[i].file_size;
        fi.firstCluster = root_dir[i].first_cluster_low;
        fi.attributes = root_dir[i].attributes;

        files.push_back(fi);
    }
    return files;
}

void FAT12::checkFileOps(uint32_t lba, uint32_t offset, uint8_t* nbuffer, uint8_t* pbuffer, uint32_t bufsize, fileOpsCallback cb)
{
    // If not in root dir region, ignore
    if (lba < root_dir_start || lba >= root_dir_start + root_dir_sectors) return;

    // Check how many entries fit in the writed sector
    uint32_t entries = bufsize / sizeof(DirEntry);
    auto* entriesPtr = reinterpret_cast<DirEntry*>(nbuffer);
    auto* prevEntriesPtr = reinterpret_cast<DirEntry*>(pbuffer + offset);

    for (uint32_t i = 0; i < entries; i++) {
        DirEntry* e = &entriesPtr[i];
        DirEntry* p = &prevEntriesPtr[i];

        if (e->attributes & FILE_ATTR_VOLUME_LABEL) continue;
        if (p->attributes & FILE_ATTR_VOLUME_LABEL) continue;

        auto makeUsed = [](DirEntry* e) {
            uint8_t c = static_cast<uint8_t>(e->name[0]);
            return (c != 0x00 && c != 0xE5);
        };

        auto makeFilename = [this](const DirEntry& e) {
            std::string base(e.name, e.name + 8);
            std::string ext(e.name + 8, e.name + 11);

            auto trim = [](std::string& s) {
                s.erase(std::find_if(s.rbegin(), s.rend(), 
                    [](unsigned char ch) { return ch != ' '; }).base(),     
                s.end());
            };

            trim(base);
            trim(ext);

            std::string result = base;
            if (!ext.empty()) {
                result += ".";
                result += ext;
            }
            return result;
        };

        bool wasUsed = makeUsed(p);
        bool isUsed  = makeUsed(e);

        std::string nfinalName = makeFilename(*e);
        std::string pfinalName = makeFilename(*p);
        // Determine operation type
        if (!wasUsed && isUsed) {
            // New file created
            if (cb) cb(FileOpType::FILE_CREATE, pfinalName.c_str(), 0, nfinalName.c_str(), e->file_size);
        }
        else if (wasUsed && !isUsed) {
            // File deleted
            if (cb) cb(FileOpType::FILE_DELETE, pfinalName.c_str(), p->file_size, nfinalName.c_str(), 0);
        }
        else if (wasUsed && isUsed) {
            // File updated
            if (e->file_size != p->file_size || p->mtime != e->mtime || p->mdate != e->mdate) {
                if (cb) cb(FileOpType::FILE_UPDATE, pfinalName.c_str(), p->file_size, nfinalName.c_str(), e->file_size);
            }
            if (std::memcmp(e->name, p->name, 11) != 0) {
                if (cb) cb(FileOpType::FILE_RENAMED, pfinalName.c_str(), p->file_size, nfinalName.c_str(), e->file_size);
            }
        }
    }
}

uint8_t* FAT12::getSector(uint32_t sector_num) {
    if (!disk_array) return nullptr;
    if (sector_num >= disk_sectors) return nullptr;
    return disk_array + static_cast<size_t>(sector_num) * sector_size;
}
