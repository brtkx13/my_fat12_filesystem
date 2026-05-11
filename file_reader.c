#include <stdio.h>
#include "file_reader.h"

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#define SECTOR_SIZE 512
#define FAT_SIG 0xAA55

struct disk_t* disk_open_from_file(const char* volume_file_name) {
    if (volume_file_name == NULL) {
        errno = EFAULT;
        return NULL;
    }

    FILE *disk = fopen(volume_file_name, "rb");
    if(disk == NULL) {
        errno = ENOENT;
        return NULL;
    }

    struct disk_t *result = malloc(sizeof(struct disk_t));
    if (result == NULL) {
        fclose(disk);
        errno = ENOMEM;
        return NULL;
    }

    result->file = disk;

    fseek(result->file, 0, SEEK_END);
    result->size = ftell(result->file);
    rewind(result->file);

    return result;
}

int disk_read(struct disk_t* pdisk, int32_t first_sector, void* buffer, int32_t sectors_to_read) {
    if(pdisk == NULL || pdisk->file == NULL || buffer == NULL) {
        errno = EFAULT;
        return -1;
    }

    if (first_sector < 0 || sectors_to_read < 0) {
        errno = ERANGE;
        return -1;
    }
    fseek(pdisk->file, first_sector * SECTOR_SIZE, SEEK_SET);

    return fread(buffer, SECTOR_SIZE, sectors_to_read, pdisk->file);
}

int disk_close(struct disk_t* pdisk)
{
    if(pdisk==NULL || pdisk->file==NULL)
    {
        errno = EFAULT;
        return -1;
    }
    fclose(pdisk->file);
    free(pdisk);
    return 0;
}


struct volume_t* fat_open(struct disk_t* pdisk, uint32_t first_sector) {
    if (pdisk == NULL || pdisk->file == NULL) {
        errno = EFAULT;
        return NULL;
    }

    struct volume_t* volume = malloc(sizeof(struct volume_t));

    if (volume == NULL) {
        errno = ENOMEM;
        return NULL;
    }
    volume->disk = pdisk;
    uint8_t buffer[SECTOR_SIZE];

    if (disk_read(pdisk, first_sector, buffer, 1) == -1) {
        free(volume);
        errno = EINVAL;
        return NULL;
    }
    memcpy(&volume->FAT_boot_sector, buffer, sizeof(struct FAT_BOOT_SECTOR));

    if (volume->FAT_boot_sector.bytes_per_sector != SECTOR_SIZE || volume->FAT_boot_sector.signature != FAT_SIG) {
        printf("test1");
        free(volume);
        errno = EINVAL;
        return NULL;
    }

    volume->fat1_pos = volume->FAT_boot_sector.reserved_sectors;
    volume->root_pos = volume->FAT_boot_sector.reserved_sectors + volume->FAT_boot_sector.fat_count * volume->FAT_boot_sector.sectors_per_fat;
    volume->root_sectors = volume->FAT_boot_sector.max_root_dir_entries * 32 / volume->FAT_boot_sector.bytes_per_sector;
    if(volume->FAT_boot_sector.max_root_dir_entries * 32 % volume->FAT_boot_sector.bytes_per_sector != 0) volume->root_sectors++;

    volume->cluster2_pos = volume->FAT_boot_sector.reserved_sectors + volume->FAT_boot_sector.fat_count * volume->FAT_boot_sector.sectors_per_fat + volume->root_sectors;
    uint32_t temp = volume->FAT_boot_sector.total_sectors_short == 0 ? volume->FAT_boot_sector.total_sectors_long : volume->FAT_boot_sector.total_sectors_short;
    temp = (temp - (volume->FAT_boot_sector.fat_count * volume->FAT_boot_sector.sectors_per_fat) - volume->root_sectors ) / volume->FAT_boot_sector.sectors_per_cluster;

    uint8_t *temp2 = malloc(volume->FAT_boot_sector.sectors_per_fat * volume->FAT_boot_sector.bytes_per_sector);

    if(temp2 == NULL) {
        free(volume);
        errno = ENOMEM;
        return NULL;
    }

    if(disk_read(pdisk, volume->fat1_pos, temp2, volume->FAT_boot_sector.sectors_per_fat) == -1){
        free(temp2);
        free(volume);
        errno = EINVAL;
        return NULL;
    }
    uint32_t *fat_data = malloc(sizeof(uint32_t) * (temp+3));
    if(fat_data == NULL){
        return NULL;
    }
    for(uint32_t i = 0, j = 0; i < temp+2; i += 2, j+= 3){
        uint8_t b1 = temp2[j];
        uint8_t b2 = temp2[j + 1];
        uint8_t b3 = temp2[j + 2];

        uint32_t c1 = ((b2 & 0x0F) << 8) | b1;
        uint32_t c2 = ((b2 & 0xF0) >> 4) | (b3 << 4);

        fat_data[i] = c1;
        fat_data[i + 1] = c2;
    }

    volume->fat_table = fat_data;
    free(temp2);
    return volume;
}

int fat_close(struct volume_t* pvolume) {
    if (pvolume == NULL) {
        errno = EFAULT;
        return -1;
    }
    free(pvolume->fat_table);
    free(pvolume);
    return 0;
}

struct file_t* file_open(struct volume_t* pvolume, const char* file_name) {
    if (pvolume == NULL || file_name == NULL) {
        errno = EFAULT;
        return NULL;
    }

    size_t dir_size = pvolume->root_sectors * pvolume->FAT_boot_sector.bytes_per_sector;
    uint8_t* dir = malloc(dir_size);
    if (dir == NULL) {
        errno = ENOMEM;
        return NULL;
    }

    if (disk_read(pvolume->disk, pvolume->root_pos, dir, pvolume->root_sectors) == -1) {
        free(dir);
        errno = EINVAL;
        return NULL;
    }

    for (int i = 0; i < pvolume->FAT_boot_sector.max_root_dir_entries; ++i) {
        struct FAT_DIR_ENTRY* entry = (struct FAT_DIR_ENTRY*)(dir + i * 32);

        char name[13];
        char ext[4];
        int j = 0;
        for (int k = 0; k < 8; k++) {
            if (entry->name[k] == ' ') break;
            name[j++] = entry->name[k];
        }
        name[j] = '\0';
        j=0;
        for (int k = 8; k < 11; k++) {
            if (entry->name[k] == ' ') break;
            ext[j++] = entry->name[k];
        }
        ext[j] = '\0';
        j=0;
        if (*ext != '\0') {
            for (;name[j] != '\0'; j++);
            name[j++] = '.';
            for(int k = 0; ext[k] != '\0'; k++) {
                name[j++] = ext[k];
            }
            name[j] = '\0';
        }

        if (strcmp(name, file_name) == 0) {
            if (entry->attributes & 0x10) {
                free(dir);
                errno = EISDIR;
                return NULL;
            }

            struct file_t* file = malloc(sizeof(struct file_t));
            if (file == NULL) {
                free(dir);
                errno = ENOMEM;
                return NULL;
            }

            file->entry = (struct FAT_DIR_ENTRY*)malloc(sizeof(struct FAT_DIR_ENTRY));
            if (file->entry == NULL) {
                free(file);
                free(dir);
                errno = ENOMEM;
                return NULL;
            }

            memcpy(file->entry, entry, sizeof(struct FAT_DIR_ENTRY));
            file->volume = pvolume;
            file->offset = 0;

            free(dir);
            return file;
        }
    }

    free(dir);
    errno = ENOENT;
    return NULL;
}

int file_close(struct file_t* stream) {
    if (stream == NULL) {
        errno = EFAULT;
        return -1;
    }
    free(stream->entry);
    free(stream);
    return 0;
}

size_t file_read(void *ptr, size_t size, size_t nmemb, struct file_t *stream) {
    if(ptr == NULL || stream == NULL){
        errno = EFAULT;
        return -1;
    }

    if(stream->entry->file_size <= stream->offset){
        errno = ENXIO;
        return 0;
    }
    uint32_t file_size = 0;
    if(stream->entry->file_size <= size * nmemb || size * nmemb + stream->offset > stream->entry->file_size)
        file_size = stream->entry->file_size - stream->offset;
    else
        file_size = size * nmemb;

    uint32_t current = stream->entry->first_cluster_low;
    int counter = 0;
    for(; current < 0xFF8; counter++){
        current = *(stream->volume->fat_table+current);
    }

    uint8_t* buffer = malloc(counter * stream->volume->FAT_boot_sector.sectors_per_cluster * stream->volume->FAT_boot_sector.bytes_per_sector);
    if(buffer == NULL){
        errno = ENOMEM;
        return -1;
    }

    current = stream->entry->first_cluster_low;
    uint32_t i = 0;
    while(current < 0xFF8){
        uint32_t cluster_pos = stream->volume->cluster2_pos + (current - 2) * stream->volume->FAT_boot_sector.sectors_per_cluster;
        disk_read(stream->volume->disk, cluster_pos, buffer + i * (stream->volume->FAT_boot_sector.sectors_per_cluster * stream->volume->FAT_boot_sector.bytes_per_sector), stream->volume->FAT_boot_sector.sectors_per_cluster);
        current = *(stream->volume->fat_table+current);
        i++;
    }
    memcpy(ptr, buffer + stream->offset, file_size);
    stream->offset += file_size;
    free(buffer);
    return  file_size / size;
}

int32_t file_seek(struct file_t* stream, int32_t offset, int whence) {
    if (stream == NULL) {
        errno = EFAULT;
        return -1;
    }
    if(whence != 0 && whence != 1 && whence != 2){
        errno = EINVAL;
        return -1;
    }
    if(whence == 0) {
        stream->offset = offset;
    }
    if(whence == 1) {
        stream->offset += offset;
    }
    if(whence == 2) {
        stream->offset = stream->entry->file_size + offset;
    }
    return stream->offset;
}

struct dir_t* dir_open(struct volume_t* pvolume, const char* dir_path) {
    if (pvolume == NULL || dir_path == NULL){
        errno = EFAULT;
        return NULL;
    }
    if(strcmp(dir_path ,"\\") != 0){
        errno = ENOENT;
        return NULL;
    }
    struct FAT_DIR_ENTRY* root = malloc(pvolume->root_sectors * pvolume->FAT_boot_sector.bytes_per_sector);
    if(root == NULL){
        errno = ENOMEM;
        return NULL;
    }
    if(disk_read(pvolume->disk, pvolume->root_pos, root, pvolume->root_sectors ) == -1){
        free(root);
        return NULL;
    }
    struct dir_t* dir = malloc(sizeof(struct dir_t));
    if(dir == NULL){
        free(root);
        errno = ENOMEM;
        return NULL;
    }
    dir->volume = pvolume;
    dir->entry = root;
    dir->offset = 0;
    dir->size = pvolume->FAT_boot_sector.max_root_dir_entries;
    return dir;
}
int dir_read(struct dir_t* pdir, struct dir_entry_t* pentry) {
    if (pdir == NULL || pentry == NULL){
        errno = EFAULT;
        return -1;
    }

    while (pdir->offset < pdir->size) {
        struct FAT_DIR_ENTRY* entry = &pdir->entry[pdir->offset];
        pdir->offset++;

        if (entry->name[0] == 0 || entry->name[0] == (char)0xE5) continue;


        char name[13];
        char ext[4];
        int j = 0;
        for (int k = 0; k < 8; k++) {
            if (entry->name[k] == ' ') break;
            name[j++] = entry->name[k];
        }
        name[j] = '\0';
        j=0;
        for (int k = 8; k < 11; k++) {
            if (entry->name[k] == ' ') break;
            ext[j++] = entry->name[k];
        }
        ext[j] = '\0';
        j=0;
        if (*ext != '\0') {
            for (;name[j] != '\0'; j++);
            name[j++] = '.';
            for(int k = 0; ext[k] != '\0'; k++) {
                name[j++] = ext[k];
            }
            name[j] = '\0';
        }
        printf("%s\n", name);

        strncpy(pentry->name, name, sizeof(pentry->name));
        pentry->size = entry->file_size;
        pentry->is_directory = (entry->attributes & 0x10) != 0;
        pentry->is_readonly = (entry->attributes & 0x01) != 0;
        pentry->is_hidden = (entry->attributes & 0x02) != 0;
        pentry->is_system = (entry->attributes & 0x04) != 0;
        pentry->is_archived = (entry->attributes & 0x20) != 0;

        return 0;
    }
    return 1;
}
int dir_close(struct dir_t* pdir) {
    if (pdir == NULL){
        errno = EFAULT;
        return -1;
    }
    free(pdir->entry);
    free(pdir);
    return 0;
}