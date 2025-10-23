// FAT16.cpp
// @author Oscar Castello (aoscarius+git@gmail.com)
#include "FAT16.h"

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

FAT16::FAT16() = default;
// FAT16::FAT16()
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
//       fat_table(nullptr)
// {}

bool FAT16::begin(uint8_t* arr, uint32_t total_sectors, uint16_t sec_size, const char* root_label, uint16_t max_entries) {
    if (!arr || total_sectors == 0 || sec_size == 0) return false;

    disk_array = arr;
    disk_sectors = total_sectors;
    sector_size = sec_size;
    max_root_entries = max_entries ? max_entries : 512;

    // defaults (can be adjusted later)
    fat_tables_num = 2;
    sectors_per_cluster = 1;

    // Calculate layout and create structures
    calculateOffsetsAndTables();

    // Map typed pointers (after offsets settled)
    boot_sector_ptr = reinterpret_cast<BootSector16*>(disk_array + boot_sector_start * sector_size);
    fat_table = reinterpret_cast<uint16_t*>(disk_array + fat_table_start * sector_size);
    root_dir = reinterpret_cast<DirEntry*>(disk_array + root_dir_start * sector_size);

    // Format the image (zeroes and writes BPB, FAT, root dir)
    format(root_label ? root_label : "NO NAME");

    return true;
}

void FAT16::calculateOffsetsAndTables() {
    // Iterative approach to compute sectors_per_table and cluster counts because they depend on each other.
    // Start with an initial guess.
    uint32_t reserved = 1; // boot sector only
    uint32_t rdir_sectors = (max_root_entries * DIR_ENTRY_SIZE + (sector_size - 1)) / sector_size;
    uint32_t spc = sectors_per_cluster;
    uint32_t fat_sectors = 1; // initial guess
    uint32_t last_fat_sectors = 0;

    // iterate until sectors_per_table stabilizes
    for (int iter = 0; iter < 16 && fat_sectors != last_fat_sectors; ++iter) {
        last_fat_sectors = fat_sectors;

        // layout: boot + FATs + root dir + data
        uint32_t fat_region = fat_tables_num * fat_sectors;
        uint32_t data_start = reserved + fat_region + rdir_sectors;
        uint32_t data_sectors_local = (disk_sectors > data_start) ? (disk_sectors - data_start) : 0;
        uint32_t total_clusters_local = (spc == 0) ? 0 : (data_sectors_local / spc);

        // required FAT entries = total_clusters_local + 2
        // each FAT16 entry is 2 bytes
        uint32_t required_fat_bytes = (total_clusters_local + 2) * 2;
        fat_sectors = (required_fat_bytes + sector_size - 1) / sector_size;
    }

    // Save computed values
    boot_sector_start = 0;
    sectors_per_table = std::max<uint32_t>(1, last_fat_sectors);
    root_dir_sectors = rdir_sectors;
    fat_table_start = boot_sector_start + 1;
    root_dir_start = fat_table_start + (fat_tables_num * sectors_per_table);
    data_region_start = root_dir_start + root_dir_sectors;

    data_sectors = (disk_sectors > data_region_start) ? (disk_sectors - data_region_start) : 0;
    total_clusters = (sectors_per_cluster == 0) ? 0 : (data_sectors / sectors_per_cluster);

    // Ensure sector pointers are within bounds (simple sanity)
    if ((uint64_t)root_dir_start * sector_size > (uint64_t)disk_sectors * sector_size
        || (uint64_t)data_region_start * sector_size > (uint64_t)disk_sectors * sector_size) {
        // fallback to safe small layout
        sectors_per_table = 1;
        fat_table_start = 1;
        root_dir_start = fat_table_start + (fat_tables_num * sectors_per_table);
        data_region_start = root_dir_start + root_dir_sectors;
        data_sectors = (disk_sectors > data_region_start) ? (disk_sectors - data_region_start) : 0;
        total_clusters = (sectors_per_cluster == 0) ? 0 : (data_sectors / sectors_per_cluster);
    }
}

void FAT16::format(const char* root_label) {
    // clear disk
    std::memset(disk_array, 0, (size_t)disk_sectors * sector_size);

    // create boot sector
    createBootSector(root_label);

    // create FAT(s)
    createFatTable();

    // create root directory (including volume label)
    createRootDir(root_label);

    // mirror FATs (ensure all copies are identical)
    writeFatMirror();
}

void FAT16::createBootSector(const char* root_label) {
    BootSector16* bs = boot_sector_ptr;
    std::memset(bs, 0, sizeof(BootSector16));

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

    // Volume label (11 bytes)
    char label_buf[11];
    std::memset(label_buf, ' ', 11);
    if (root_label) {
        size_t inlen = std::min<size_t>(11, std::strlen(root_label));
        for (size_t i = 0; i < inlen; ++i) label_buf[i] = root_label[i];
    }
    std::memcpy(bs->volume_label, label_buf, 11);
    std::memcpy(bs->file_system_type, "FAT16   ", 8);

    bs->boot_signature = 0xAA55;
}

void FAT16::createFatTable() {
    // Primary FAT pointer already set in begin; ensure pointer is valid
    if (!fat_table) fat_table = reinterpret_cast<uint16_t*>(disk_array + fat_table_start * sector_size);

    // zero primary FAT area
    uint32_t entries_per_fat = (sectors_per_table * sector_size) / sizeof(uint16_t);
    for (uint32_t i = 0; i < entries_per_fat; ++i) {
        fat_table[i] = 0x0000;
    }

    // Standard initial values for FAT16:
    // FAT[0] low byte = media descriptor, high bits set to 0xFF (0xFFF8 typical),
    // FAT[1] = 0xFFFF (reserved)
    if (entries_per_fat >= 2) {
        fat_table[0] = 0xFFF8; // media descriptor & reserved bits
        fat_table[1] = 0xFFFF; // reserved
    } else if (entries_per_fat == 1) {
        fat_table[0] = 0xFFF8;
    }

    // Mark the rest free (already zeroed by loop). Ensure EOF markers are placed only when allocated.

    // Note: we'll mirror the FATs to other copies after root dir creation
}

void FAT16::createRootDir(const char* root_label) {
    // root_dir pointer already set
    if (!root_dir) root_dir = reinterpret_cast<DirEntry*>(disk_array + root_dir_start * sector_size);

    // Clear root dir area
    uint8_t* rptr = reinterpret_cast<uint8_t*>(root_dir);
    std::memset(rptr, 0x00, root_dir_sectors * sector_size);

    // Volume label entry at index 0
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

    // The rest of root dir entries remain 0x00 = unused
}

void FAT16::writeFatMirror() {
    // Copy primary FAT to subsequent FAT copies
    if (!fat_table) fat_table = reinterpret_cast<uint16_t*>(disk_array + fat_table_start * sector_size);

    size_t fat_bytes = sectors_per_table * sector_size;
    uint8_t* primary_ptr = reinterpret_cast<uint8_t*>(fat_table);

    for (uint8_t ft = 1; ft < fat_tables_num; ++ft) {
        uint8_t* mirror_ptr = disk_array + (fat_table_start + ft * sectors_per_table) * sector_size;
        std::memcpy(mirror_ptr, primary_ptr, fat_bytes);
    }
}

void FAT16::getShortName(const char* filename, char short_name[11]) {
    std::memset(short_name, ' ', 11);
    if (!filename) return;

    std::string full(filename);
    // trim spaces
    while (!full.empty() && std::isspace((unsigned char)full.back())) full.pop_back();

    size_t dot = full.find('.');
    std::string base = (dot == std::string::npos) ? full : full.substr(0, dot);
    std::string ext  = (dot == std::string::npos) ? ""  : full.substr(dot + 1);

    // remove leading/trailing spaces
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

void FAT16::encodeTimeDate(uint16_t& out_time, uint16_t& out_date, uint16_t year, uint8_t month, uint8_t day, uint8_t hour, uint8_t minute, uint8_t second) {
    // FAT time: bits 15-11 hour (0-23), bits 10-5 minute (0-59), bits 4-0 seconds/2 (0-29 representing 0-58)
    uint16_t t = (static_cast<uint16_t>(hour & 0x1F) << 11) |
                 (static_cast<uint16_t>(minute & 0x3F) << 5) |
                 (static_cast<uint16_t>((second / 2) & 0x1F));
    // FAT date: bits 15-9 year-1980 (0..127), bits 8-5 month (1..12), bits 4-0 day (1..31)
    uint16_t y = 0;
    if (year >= 1980) y = static_cast<uint16_t>((year - 1980) & 0x7F);
    uint16_t d = (y << 9) | (static_cast<uint16_t>(month & 0x0F) << 5) | (static_cast<uint16_t>(day & 0x1F));

    out_time = t;
    out_date = d;
}

DirEntry* FAT16::findFileEntry(const char* filename) {
    if (!root_dir || !filename) return nullptr;
    char search_name[11];
    getShortName(filename, search_name);

    for (uint32_t i = 0; i < max_root_entries; ++i) {
        uint8_t first = static_cast<uint8_t>(root_dir[i].name[0]);
        if (first == 0x00) break; // no more entries
        if (first == 0xE5) continue; // deleted

        if (root_dir[i].attributes & FILE_ATTR_VOLUME_LABEL) continue;

        if (std::memcmp(root_dir[i].name, search_name, 11) == 0) {
            return &root_dir[i];
        }
    }
    return nullptr;
}

DirEntry* FAT16::findFreeRootEntry() {
    if (!root_dir) return nullptr;

    // Prefer any unused slot (0x00) or deleted (0xE5). Keep index 0 reserved for volume label.
    for (uint32_t i = 1; i < max_root_entries; ++i) {
        uint8_t first = static_cast<uint8_t>(root_dir[i].name[0]);
        if (first == 0x00 || first == 0xE5) {
            return &root_dir[i];
        }
    }
    return nullptr;
}

bool FAT16::findFreeCluster(uint16_t& cluster) {
    if (!fat_table) return false;

    // Number of FAT entries per table
    uint32_t entries_per_fat = (sectors_per_table * sector_size) / sizeof(uint16_t);
    // Search from cluster 2 to total_clusters+1 inclusive
    uint32_t max_search = std::min<uint32_t>(entries_per_fat, total_clusters + 2);
    for (uint32_t i = 2; i < max_search; ++i) {
        if (fat_table[i] == 0x0000) {
            cluster = static_cast<uint16_t>(i);
            return true;
        }
    }
    return false;
}

bool FAT16::allocateClusterChain(uint16_t& start_cluster, uint32_t needed_clusters) {
    start_cluster = 0;
    if (needed_clusters == 0) return true;

    std::vector<uint16_t> allocated;
    allocated.reserve(needed_clusters);

    for (uint32_t i = 0; i < needed_clusters; ++i) {
        uint16_t c = 0;
        if (!findFreeCluster(c)) {
            // rollback
            for (uint16_t ac : allocated) {
                fat_table[ac] = 0x0000;
            }
            return false;
        }
        // tentatively mark as reserved (0xFFF7 used as bad cluster marker? we use 0xFFFF later)
        fat_table[c] = 0xFFF7; // temporary marker to avoid reusing in same allocation
        allocated.push_back(c);
    }

    // link chain
    for (size_t i = 0; i < allocated.size(); ++i) {
        uint16_t cur = allocated[i];
        if (i + 1 < allocated.size()) {
            fat_table[cur] = allocated[i + 1];
        } else {
            fat_table[cur] = 0xFFFF; // EOF
        }
    }

    // done
    start_cluster = allocated[0];

    // update mirrors
    writeFatMirror();

    return true;
}

uint32_t FAT16::clusterToSector(uint16_t cluster) {
    if (cluster < 2) return 0; // invalid cluster
    return data_region_start + static_cast<uint32_t>(cluster - 2) * sectors_per_cluster;
}

bool FAT16::updateRootEntry(DirEntry* entry_ptr, const char* filename, uint32_t size, uint16_t start_cluster) {
    if (!entry_ptr || !filename) return false;

    getShortName(filename, entry_ptr->name);
    entry_ptr->attributes = FILE_ATTR_ARCHIVE;
    entry_ptr->nt_reserved = 0x00;
    entry_ptr->ctime_tenths = 0; // choose 0 (no sub-second)
    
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

    // Ensure entry written into disk root dir (root_dir memory is mapped directly to disk_array)
    return true;
}

bool FAT16::writeFile(const char* filename, const uint8_t* data, uint32_t size) {
    if (!filename || !disk_array) return false;

    // if exists, delete first
    DirEntry* existing = findFileEntry(filename);
    if (existing) {
        deleteFile(filename);
    }

    DirEntry* free_entry = findFreeRootEntry();
    if (!free_entry) {
        std::cerr << "Error: no free root directory entry\n";
        return false;
    }

    // compute needed clusters
    uint32_t needed_sectors = (size + sector_size - 1) / sector_size;
    uint32_t needed_clusters = (needed_sectors + sectors_per_cluster - 1) / sectors_per_cluster;

    uint16_t start_cluster = 0;
    if (needed_clusters > 0) {
        if (!allocateClusterChain(start_cluster, needed_clusters)) {
            std::cerr << "Error: no free clusters\n";
            return false;
        }
    }

    // write file data to cluster chain
    if (needed_clusters > 0) {
        uint16_t current_cluster = start_cluster;
        uint32_t bytes_written = 0;
        uint32_t remaining = size;

        while (current_cluster >= 2 && current_cluster != 0xFFFF && remaining > 0) {
            uint32_t sector = clusterToSector(current_cluster);
            if (sector >= disk_sectors) {
                // out of bounds (shouldn't happen)
                break;
            }
            uint8_t* sector_ptr = getSector(sector);
            if (!sector_ptr) break;

            uint32_t cluster_bytes = static_cast<uint32_t>(sector_size) * sectors_per_cluster;
            uint32_t write_len = std::min(cluster_bytes, remaining);

            // write into consecutive sectors representing the cluster
            std::memcpy(sector_ptr, data + bytes_written, write_len);

            bytes_written += write_len;
            remaining -= write_len;

            uint16_t next = fat_table[current_cluster];
            if (next == 0xFFF7) {
                // should not happen; treat as end
                fat_table[current_cluster] = 0xFFFF;
                next = 0xFFFF;
            }
            current_cluster = next;
        }
        // update FAT mirrors
        writeFatMirror();
    }

    // finalize directory entry
    if (!updateRootEntry(free_entry, filename, size, start_cluster)) {
        std::cerr << "Error: failed to update root entry\n";
        return false;
    }

    return true;
}

bool FAT16::readFile(const char* filename, std::vector<uint8_t>& out) {
    if (!filename) return false;
    DirEntry* entry = findFileEntry(filename);
    if (!entry) {
        std::cerr << "Error: file not found\n";
        return false;
    }

    out.clear();
    out.reserve(entry->file_size);

    uint16_t current_cluster = entry->first_cluster_low;
    uint32_t bytes_read = 0;
    uint32_t remaining = entry->file_size;

    while (current_cluster >= 2 && current_cluster != 0xFFFF && remaining > 0) {
        uint32_t sector = clusterToSector(current_cluster);
        if (sector >= disk_sectors) break;
        uint8_t* sector_ptr = getSector(sector);
        if (!sector_ptr) break;

        uint32_t cluster_bytes = static_cast<uint32_t>(sector_size) * sectors_per_cluster;
        uint32_t read_len = std::min(cluster_bytes, remaining);

        out.insert(out.end(), sector_ptr, sector_ptr + read_len);

        bytes_read += read_len;
        remaining -= read_len;

        uint16_t next = fat_table[current_cluster];
        if (next == 0xFFF7) { // treat as EOF if corrupted
            next = 0xFFFF;
        }
        current_cluster = next;
    }

    return true;
}

void FAT16::clearClusterChain(uint16_t start_cluster) {
    if (!fat_table) return;
    uint16_t cur = start_cluster;
    while (cur >= 2 && cur != 0xFFFF) {
        uint16_t next = fat_table[cur];
        fat_table[cur] = 0x0000;
        if (next == cur) break; // avoid infinite loop on corruption
        cur = next;
    }
    writeFatMirror();
}

bool FAT16::deleteFile(const char* filename) {
    if (!filename) return false;
    DirEntry* entry = findFileEntry(filename);
    if (!entry) {
        std::cerr << "Error: file not found for deletion\n";
        return false;
    }

    // mark as deleted
    entry->name[0] = static_cast<char>(0xE5);

    // clear clusters
    uint16_t start = entry->first_cluster_low;
    if (start >= 2 && start != 0xFFFF) {
        clearClusterChain(start);
    }

    entry->first_cluster_low = 0;
    entry->file_size = 0;

    return true;
}

uint32_t FAT16::sizeFile(const char* filename) {
    DirEntry* entry = findFileEntry(filename);
    return (entry) ? entry->file_size : 0;
}

std::vector<FileInfo> FAT16::listFiles() {
    std::vector<FileInfo> files;
    if (!root_dir) return files;

    for (uint32_t i = 0; i < max_root_entries; ++i) {
        uint8_t first = static_cast<uint8_t>(root_dir[i].name[0]);
        if (first == 0x00) break;   // end of directory
        if (first == 0xE5) continue; // deleted entry
        if (root_dir[i].attributes & FILE_ATTR_VOLUME_LABEL) continue; // skip volume label

        FileInfo fi;

        // Convert raw 11-byte FAT name into standard "NAME.EXT"
        char rawname[12];
        std::memcpy(rawname, root_dir[i].name, 11);
        rawname[11] = '\0';

        std::string base(rawname, 8);
        std::string ext(rawname + 8, 3);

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

void FAT16::checkFileOps(uint32_t lba, uint8_t* nbuffer, uint8_t* pbuffer, uint32_t bufsize, fileOpsCallback cb)
{
    // If not in root dir region, ignore
    if (lba < root_dir_start || lba >= root_dir_start + root_dir_sectors) return;

    // Check how many entries fit in the writed sector
    uint32_t entries = bufsize / sizeof(DirEntry);
    auto* entriesPtr = reinterpret_cast<DirEntry*>(nbuffer);
    auto* prevEntriesPtr = reinterpret_cast<DirEntry*>(pbuffer);

    for (uint32_t i = 0; i < entries; i++) {
        DirEntry* e = &entriesPtr[i];
        DirEntry* p = &prevEntriesPtr[i];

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

uint8_t* FAT16::getSector(uint32_t sector_num) {
    if (!disk_array) return nullptr;
    if (sector_num >= disk_sectors) return nullptr;
    return disk_array + static_cast<size_t>(sector_num) * sector_size;
}
