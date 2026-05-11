#ifndef FILE_READER_H
#define FILE_READER_H

#include <stdint.h>
#include <stdio.h>


struct FAT_BOOT_SECTOR {
    uint8_t jump_code[3];
    char oem_name[8];
    uint16_t bytes_per_sector;
    uint8_t sectors_per_cluster;
    uint16_t reserved_sectors;
    uint8_t fat_count;
    uint16_t max_root_dir_entries;
    uint16_t total_sectors_short;
    uint8_t media_descriptor;
    uint16_t sectors_per_fat;
    uint16_t sectors_per_track;
    uint16_t head_count;
    uint32_t hidden_sectors;
    uint32_t total_sectors_long;
    uint8_t drive_number;
    uint8_t unused_1;
    uint8_t boot_signature;
    uint32_t volume_id;
    char volume_label[11];
    char type[8];
    uint8_t unused_2[448];
    uint16_t signature;
} __attribute__((__packed__));

struct FAT_DIR_ENTRY {
    char name[11];
    uint8_t attributes;
    uint8_t reserved;
    uint8_t creation_time_tenths;
    uint16_t creation_time;
    uint16_t creation_date;
    uint16_t last_access_date;
    uint16_t high_cluster_number;
    uint16_t last_mod_time;
    uint16_t last_mod_date;
    uint16_t first_cluster_low;
    uint32_t file_size;
} __attribute__((__packed__));

struct disk_t {
    FILE * file;
    uint32_t size;
} __attribute__((__packed__));


struct volume_t {
    struct disk_t *disk;
    struct FAT_BOOT_SECTOR FAT_boot_sector;
    uint32_t fat1_pos;
    uint32_t root_pos;
    uint32_t root_sectors;
    uint32_t cluster2_pos;
    uint32_t* fat_table;
} __attribute__((__packed__));

struct file_t {
    struct volume_t *volume;
    struct FAT_DIR_ENTRY *entry;
    uint32_t offset;

} __attribute__((__packed__));


struct dir_t {
    struct volume_t *volume;
    uint32_t size;
    uint32_t offset;
    struct FAT_DIR_ENTRY *entry;
} __attribute__((__packed__));

struct dir_entry_t {
    char name[13];
    uint32_t size;
    uint8_t is_archived;
    uint8_t is_readonly;
    uint8_t is_system;
    uint8_t is_hidden;
    uint8_t is_directory;
} __attribute__((__packed__));

struct disk_t* disk_open_from_file(const char* volume_file_name);
int disk_read(struct disk_t* pdisk, int32_t first_sector, void* buffer, int32_t sectors_to_read);
int disk_close(struct disk_t* pdisk);


struct volume_t* fat_open(struct disk_t* pdisk, uint32_t first_sector);
int fat_close(struct volume_t* pvolume);

struct file_t* file_open(struct volume_t* pvolume, const char* file_name);
int file_close(struct file_t* stream);
size_t file_read(void *ptr, size_t size, size_t nmemb, struct file_t *stream);
int32_t file_seek(struct file_t* stream, int32_t offset, int whence);

struct dir_t* dir_open(struct volume_t* pvolume, const char* dir_path);
int dir_read(struct dir_t* pdir, struct dir_entry_t* pentry);
int dir_close(struct dir_t* pdir);

#endif