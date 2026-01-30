#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <fs/hfs.h>
#include <driver/block.h>
#include <mm/kheap.h>

#define LOG_MOD_NAME "HFS"
#define LOG_MOD_ENABLE 1
#include <log.h>
/* We register a defined filesystem in the VFS layer by exporting a global                                                                                                                    
        object here, other instances in the kernel use this object. */

//! defines the HFS filesystem type, uniquely determined by name and ops  

fs_type_t hfs_fs_type = {
    .fs_name = "hfs",

    /* IMPORTANT: add the mount and unmount functions here */
    
    .vfs_ops = { .mount = hfs_mount, 
        .unmount = hfs_unmount }
};

//! Operations table for vnode associated operations
static vnode_ops_t hfs_vnode_ops = {
    /* IMPORTANT: add the vnode operation functions such as hfs_open here */

    .open = hfs_open, 
    .close = hfs_close, 
    .read = hfs_read, 
    .write = hfs_write,
    .readdir = NULL, 
    .create = hfs_create, 
    .mkdir = hfs_mkdir, 
    .remove = hfs_remove
};

// Private structures
typedef struct {
    block_device_t* device;
    struct superblock sb;
    uint32_t* block_bitmap;
    uint32_t* inode_bitmap;
} hfs_data_t;

typedef struct {
    uint32_t inode_num;
    struct inode inode;
} hfs_vnode_data_t;

// Bitmap operations
static inline void set_bit(uint32_t* bm, uint32_t bit) { bm[bit/32] |= (1U << (bit%32)); }
static inline void clear_bit(uint32_t* bm, uint32_t bit) { bm[bit/32] &= ~(1U << (bit%32)); }
static inline bool test_bit(uint32_t* bm, uint32_t bit) { return (bm[bit/32] & (1U << (bit%32))) != 0; }

static int32_t alloc_block(hfs_data_t* fs) {
    for (uint32_t i = fs->sb.s_data_blocks_start; i < fs->sb.s_blocks_count; i++) {
        if (!test_bit(fs->block_bitmap, i)) {
            set_bit(fs->block_bitmap, i);
            union block b;
            memcpy(b.bitmap, fs->block_bitmap, BLOCK_SIZE);
            blkwrite(fs->device, fs->sb.s_block_bitmap, &b);
            return i;
        }
    }
    return -1;
}

static void free_block(hfs_data_t* fs, uint32_t bn) {
    if (bn < fs->sb.s_data_blocks_start || bn >= fs->sb.s_blocks_count) return;
    clear_bit(fs->block_bitmap, bn);
    union block b;
    memcpy(b.bitmap, fs->block_bitmap, BLOCK_SIZE);
    blkwrite(fs->device, fs->sb.s_block_bitmap, &b);
}

static int32_t alloc_inode(hfs_data_t* fs) {
    for (uint32_t i = 0; i < fs->sb.s_inodes_count; i++) {
        if (!test_bit(fs->inode_bitmap, i)) {
            set_bit(fs->inode_bitmap, i);
            union block b;
            memcpy(b.bitmap, fs->inode_bitmap, BLOCK_SIZE);
            blkwrite(fs->device, fs->sb.s_inode_bitmap, &b);
            return i;
        }
    }
    return -1;
}

static void free_inode(hfs_data_t* fs, uint32_t in) {
    if (in >= fs->sb.s_inodes_count) return;
    clear_bit(fs->inode_bitmap, in);
    union block b;
    memcpy(b.bitmap, fs->inode_bitmap, BLOCK_SIZE);
    blkwrite(fs->device, fs->sb.s_inode_bitmap, &b);
}

// Inode I/O
static int32_t read_inode(hfs_data_t* fs, uint32_t inum, struct inode* out) {
    if (inum >= fs->sb.s_inodes_count) return -1;
    uint32_t blk = fs->sb.s_inode_table_block_start + inum / INODES_PER_BLOCK;
    uint32_t off = inum % INODES_PER_BLOCK;
    union block b;
    if (blkread(fs->device, blk, &b) < 0) return -1;
    memcpy(out, &b.inodes[off], sizeof(struct inode));
    return 0;
}

static int32_t write_inode(hfs_data_t* fs, uint32_t inum, struct inode* in) {
    if (inum >= fs->sb.s_inodes_count) return -1;
    uint32_t blk = fs->sb.s_inode_table_block_start + inum / INODES_PER_BLOCK;
    uint32_t off = inum % INODES_PER_BLOCK;
    union block b;
    if (blkread(fs->device, blk, &b) < 0) return -1;
    memcpy(&b.inodes[off], in, sizeof(struct inode));
    return blkwrite(fs->device, blk, &b);
}

// Directory operations
static int32_t find_in_dir(hfs_data_t* fs, uint32_t dir_inum, const char* name, uint32_t* found) {
    struct inode dir;
    if (read_inode(fs, dir_inum, &dir) < 0 || !dir.i_is_directory) return -1;
    if (strlen(name) >= DIRECTORY_NAME_SIZE) return -1;
    
    for (uint32_t i = 0; i < INODE_DIRECT_POINTERS && dir.i_direct_pointers[i]; i++) {
        union block b;
        if (blkread(fs->device, dir.i_direct_pointers[i], &b) < 0) continue;
        for (uint32_t j = 0; j < DIRECTORY_ENTRIES_PER_BLOCK; j++) {
            if (b.directory_block.entries[j].inode_number != 0 &&
                strcmp(b.directory_block.entries[j].name, name) == 0) {
                *found = b.directory_block.entries[j].inode_number;
                return 0;
            }
        }
    }
    return -1;
}

static int32_t add_to_dir(hfs_data_t* fs, uint32_t dir_inum, const char* name, uint32_t new_inum) {
    struct inode dir;
    if (read_inode(fs, dir_inum, &dir) < 0 || !dir.i_is_directory) return -1;
    
    uint32_t existing;
    if (find_in_dir(fs, dir_inum, name, &existing) == 0) return -1;
    
    // Find empty slot or allocate new block
    for (uint32_t i = 0; i < INODE_DIRECT_POINTERS; i++) {
        union block b;
        if (!dir.i_direct_pointers[i]) {
            int32_t bn = alloc_block(fs);
            if (bn < 0) return -1;
            dir.i_direct_pointers[i] = bn;
            dir.i_size = BLOCK_SIZE;
            memset(&b, 0, BLOCK_SIZE);
            b.directory_block.entries[0].inode_number = new_inum;
            strncpy(b.directory_block.entries[0].name, name, DIRECTORY_NAME_SIZE - 1);
            if (blkwrite(fs->device, bn, &b) < 0 || write_inode(fs, dir_inum, &dir) < 0) {
                free_block(fs, bn);
                return -1;
            }
            return 0;
        }
        
        if (blkread(fs->device, dir.i_direct_pointers[i], &b) < 0) continue;
        for (uint32_t j = 0; j < DIRECTORY_ENTRIES_PER_BLOCK; j++) {
            if (b.directory_block.entries[j].inode_number == 0) {
                b.directory_block.entries[j].inode_number = new_inum;
                memset(b.directory_block.entries[j].name, 0, DIRECTORY_NAME_SIZE);
                strncpy(b.directory_block.entries[j].name, name, DIRECTORY_NAME_SIZE - 1);
                return blkwrite(fs->device, dir.i_direct_pointers[i], &b) < 0 ? -1 : 0;
            }
        }
    }
    return -1;
}

static int32_t remove_from_dir(hfs_data_t* fs, uint32_t dir_inum, const char* name) {
    struct inode dir;
    if (read_inode(fs, dir_inum, &dir) < 0) return -1;
    
    for (uint32_t i = 0; i < INODE_DIRECT_POINTERS && dir.i_direct_pointers[i]; i++) {
        union block b;
        if (blkread(fs->device, dir.i_direct_pointers[i], &b) < 0) continue;
        
        for (uint32_t j = 0; j < DIRECTORY_ENTRIES_PER_BLOCK; j++) {
            if (b.directory_block.entries[j].inode_number && 
                strcmp(b.directory_block.entries[j].name, name) == 0) {
                b.directory_block.entries[j].inode_number = 0;
                memset(b.directory_block.entries[j].name, 0, DIRECTORY_NAME_SIZE);
                if (blkwrite(fs->device, dir.i_direct_pointers[i], &b) < 0) return -1;
                
                // Check if block empty and free
                bool empty = true;
                for (uint32_t k = 0; k < DIRECTORY_ENTRIES_PER_BLOCK; k++) {
                    if (b.directory_block.entries[k].inode_number) { empty = false; break; }
                }
                if (empty) {
                    free_block(fs, dir.i_direct_pointers[i]);
                    dir.i_direct_pointers[i] = 0;
                    bool has_blocks = false;
                    for (uint32_t m = 0; m < INODE_DIRECT_POINTERS; m++) {
                        if (dir.i_direct_pointers[m]) { has_blocks = true; break; }
                    }
                    if (!has_blocks) dir.i_size = 0;
                    write_inode(fs, dir_inum, &dir);
                }
                return 0;
            }
        }
    }
    return -1;
}

static int32_t remove_inode_recursive(hfs_data_t* fs, uint32_t inum) {
    struct inode ino;
    if (read_inode(fs, inum, &ino) < 0) return -1;
    
    if (ino.i_is_directory) {
        for (uint32_t i = 0; i < INODE_DIRECT_POINTERS && ino.i_direct_pointers[i]; i++) {
            union block b;
            if (blkread(fs->device, ino.i_direct_pointers[i], &b) < 0) continue;
            for (uint32_t j = 0; j < DIRECTORY_ENTRIES_PER_BLOCK; j++) {
                if (b.directory_block.entries[j].inode_number)
                    remove_inode_recursive(fs, b.directory_block.entries[j].inode_number);
            }
            free_block(fs, ino.i_direct_pointers[i]);
        }
    } else {
        for (uint32_t i = 0; i < INODE_DIRECT_POINTERS && ino.i_direct_pointers[i]; i++)
            free_block(fs, ino.i_direct_pointers[i]);
        
        if (ino.i_single_indirect_pointer) {
            union block ib;
            if (blkread(fs->device, ino.i_single_indirect_pointer, &ib) == 0) {
                for (uint32_t i = 0; i < INODE_INDIRECT_POINTERS_PER_BLOCK && ib.pointers[i]; i++)
                    free_block(fs, ib.pointers[i]);
            }
            free_block(fs, ino.i_single_indirect_pointer);
        }
    }
    free_inode(fs, inum);
    return 0;
}

// Path resolution - VFS strips mount point
static int32_t resolve_path(vnode* root, const char* path, uint32_t* parent, char* fname) {
    hfs_data_t* fs = (hfs_data_t*)root->vfs_ptr->fs_data;
    if (!path || path[0] != '/') return -1;
    
    if (strcmp(path, "/") == 0) {
        *parent = 0;
        if (fname) fname[0] = '\0';
        return 0;
    }
    
    char buf[256];
    size_t len = strlen(path + 1);
    if (len >= 256) return -1;
    memcpy(buf, path + 1, len);
    buf[len] = '\0';
    
    if (!buf[0]) { *parent = 0; if (fname) fname[0] = '\0'; return 0; }
    
    uint32_t curr = 0;
    char* saveptr = NULL;
    char* token = strtok_r(buf, "/", &saveptr);
    
    while (token) {
        char* next = strtok_r(NULL, "/", &saveptr);
        if (!next) {
            *parent = curr;
            if (fname) {
                len = strlen(token);
                if (len >= DIRECTORY_NAME_SIZE) len = DIRECTORY_NAME_SIZE - 1;
                memcpy(fname, token, len);
                fname[len] = '\0';
            }
            return 0;
        }
        
        uint32_t found;
        if (find_in_dir(fs, curr, token, &found) < 0) return -1;
        
        struct inode ino;
        if (read_inode(fs, found, &ino) < 0 || !ino.i_is_directory) return -1;
        
        curr = found;
        token = next;
    }
    return -1;
}

// Data block access with indirect support
static uint32_t get_data_block(hfs_data_t* fs, struct inode* ino, uint32_t idx, bool alloc) {
    if (idx < INODE_DIRECT_POINTERS) {
        if (!ino->i_direct_pointers[idx] && alloc) {
            int32_t bn = alloc_block(fs);
            if (bn < 0) return 0;
            ino->i_direct_pointers[idx] = bn;
        }
        return ino->i_direct_pointers[idx];
    }
    
    idx -= INODE_DIRECT_POINTERS;
    if (idx >= INODE_INDIRECT_POINTERS_PER_BLOCK) return 0;
    
    if (!ino->i_single_indirect_pointer) {
        if (!alloc) return 0;
        int32_t ibn = alloc_block(fs);
        if (ibn < 0) return 0;
        ino->i_single_indirect_pointer = ibn;
        union block ib;
        memset(&ib, 0, BLOCK_SIZE);
        if (blkwrite(fs->device, ibn, &ib) < 0) {
            free_block(fs, ibn);
            ino->i_single_indirect_pointer = 0;
            return 0;
        }
    }
    
    union block ib;
    if (blkread(fs->device, ino->i_single_indirect_pointer, &ib) < 0) return 0;
    
    if (!ib.pointers[idx] && alloc) {
        int32_t bn = alloc_block(fs);
        if (bn < 0) return 0;
        ib.pointers[idx] = bn;
        if (blkwrite(fs->device, ino->i_single_indirect_pointer, &ib) < 0) {
            free_block(fs, bn);
            return 0;
        }
    }
    return ib.pointers[idx];
}

// Format filesystem - inodes equal to blocks
int32_t hfs_format(const char* device) {
    block_device_t* dev = blkdev_get_by_name(device);
    if (!dev) return -1;
    
    size_t total = blkdev_get_num_blocks(dev);
    uint32_t ninodes = total; // Equal inodes to blocks
    uint32_t inode_blocks = (ninodes + INODES_PER_BLOCK - 1) / INODES_PER_BLOCK;
    uint32_t data_start = 3 + inode_blocks;
    
    union block zero;
    memset(&zero, 0, BLOCK_SIZE);
    for (uint32_t i = 0; i < total; i++) 
        if (blkwrite(dev, i, &zero) < 0) return -1;
    
    // Superblock
    union block sb;
    memset(&sb, 0, BLOCK_SIZE);
    sb.superblock.s_blocks_count = total;
    sb.superblock.s_inodes_count = ninodes;
    sb.superblock.s_block_bitmap = 1;
    sb.superblock.s_inode_bitmap = 2;
    sb.superblock.s_inode_table_block_start = 3;
    sb.superblock.s_data_blocks_start = data_start;
    sb.superblock.s_magic = HFS_MAGIC;
    if (blkwrite(dev, 0, &sb) < 0) return -1;
    
    // Block bitmap
    memset(&sb, 0, BLOCK_SIZE);
    for (uint32_t i = 0; i < data_start; i++) set_bit(sb.bitmap, i);
    if (blkwrite(dev, 1, &sb) < 0) return -1;
    
    // Inode bitmap (root only)
    memset(&sb, 0, BLOCK_SIZE);
    set_bit(sb.bitmap, 0);
    if (blkwrite(dev, 2, &sb) < 0) return -1;
    
    // Root inode
    struct inode root;
    memset(&root, 0, sizeof(root));
    root.i_is_directory = 1;
    union block ib;
    memset(&ib, 0, BLOCK_SIZE);
    memcpy(&ib.inodes[0], &root, sizeof(root));
    return blkwrite(dev, 3, &ib);
}

// Mount/Unmount
vfs* hfs_mount(const char* device) {
    block_device_t* dev = blkdev_get_by_name(device);
    if (!dev) return NULL;
    
    union block sb;
    if (blkread(dev, 0, &sb) < 0 || sb.superblock.s_magic != HFS_MAGIC) return NULL;
    
    hfs_data_t* fs = malloc(sizeof(hfs_data_t));
    if (!fs) return NULL;
    
    fs->device = dev;
    memcpy(&fs->sb, &sb.superblock, sizeof(struct superblock));
    fs->block_bitmap = malloc(BLOCK_SIZE);
    fs->inode_bitmap = malloc(BLOCK_SIZE);
    
    if (!fs->block_bitmap || !fs->inode_bitmap) goto fail;
    
    union block bm;
    if (blkread(dev, fs->sb.s_block_bitmap, &bm) < 0) goto fail;
    memcpy(fs->block_bitmap, bm.bitmap, BLOCK_SIZE);
    
    if (blkread(dev, fs->sb.s_inode_bitmap, &bm) < 0) goto fail;
    memcpy(fs->inode_bitmap, bm.bitmap, BLOCK_SIZE);
    
    vnode* root = malloc(sizeof(vnode));
    if (!root) goto fail;
    memset(root, 0, sizeof(vnode));
    strcpy(root->name, "/");
    root->type = V_DIRECTORY;
    root->ops = &hfs_vnode_ops;
    
    hfs_vnode_data_t* vdata = malloc(sizeof(hfs_vnode_data_t));
    if (!vdata) { free(root); goto fail; }
    vdata->inode_num = 0;
    if (read_inode(fs, 0, &vdata->inode) < 0) { free(vdata); free(root); goto fail; }
    root->data = vdata;
    
    vfs* vfs_obj = malloc(sizeof(vfs));
    if (!vfs_obj) { free(vdata); free(root); goto fail; }
    memset(vfs_obj, 0, sizeof(vfs));
    vfs_obj->type = &hfs_fs_type;
    vfs_obj->vroot = root;
    vfs_obj->fs_data = fs;
    root->vfs_ptr = vfs_obj;
    return vfs_obj;
    
fail:
    if (fs->block_bitmap) free(fs->block_bitmap);
    if (fs->inode_bitmap) free(fs->inode_bitmap);
    free(fs);
    return NULL;
}

int32_t hfs_unmount(vfs* fsys) {
    if (!fsys) return -1;
    hfs_data_t* fs = (hfs_data_t*)fsys->fs_data;
    if (fs) {
        if (fs->block_bitmap) free(fs->block_bitmap);
        if (fs->inode_bitmap) free(fs->inode_bitmap);
        free(fs);
    }
    if (fsys->vroot) {
        if (fsys->vroot->data) free(fsys->vroot->data);
        free(fsys->vroot);
    }
    free(fsys);
    return 0;
}

// File operations
int32_t hfs_create(vnode* root, const char* path) {
    hfs_data_t* fs = (hfs_data_t*)root->vfs_ptr->fs_data;
    uint32_t parent;
    char fname[DIRECTORY_NAME_SIZE];
    
    if (resolve_path(root, path, &parent, fname) < 0) return -1;
    
    int32_t inum = alloc_inode(fs);
    if (inum < 0) return -1;
    
    struct inode ino;
    memset(&ino, 0, sizeof(ino));
    if (write_inode(fs, inum, &ino) < 0 || add_to_dir(fs, parent, fname, inum) < 0) {
        free_inode(fs, inum);
        return -1;
    }
    return 0;
}

int32_t hfs_mkdir(vnode* root, const char* path) {
    hfs_data_t* fs = (hfs_data_t*)root->vfs_ptr->fs_data;
    uint32_t parent;
    char dname[DIRECTORY_NAME_SIZE];
    
    if (resolve_path(root, path, &parent, dname) < 0) return -1;
    
    int32_t inum = alloc_inode(fs);
    if (inum < 0) return -1;
    
    struct inode ino;
    memset(&ino, 0, sizeof(ino));
    ino.i_is_directory = 1;
    
    if (write_inode(fs, inum, &ino) < 0 || add_to_dir(fs, parent, dname, inum) < 0) {
        free_inode(fs, inum);
        return -1;
    }
    return 0;
}

int32_t hfs_remove(vnode* root, const char* path) {
    hfs_data_t* fs = (hfs_data_t*)root->vfs_ptr->fs_data;
    uint32_t parent;
    char fname[DIRECTORY_NAME_SIZE];
    
    if (resolve_path(root, path, &parent, fname) < 0) return -1;
    
    uint32_t inum;
    if (find_in_dir(fs, parent, fname, &inum) < 0) return -1;
    if (remove_inode_recursive(fs, inum) < 0) return -1;
    return remove_from_dir(fs, parent, fname);
}

vnode* hfs_open(vnode* root, const char* path, uint32_t flags) {
    hfs_data_t* fs = (hfs_data_t*)root->vfs_ptr->fs_data;
    uint32_t parent;
    char fname[DIRECTORY_NAME_SIZE];
    
    if (resolve_path(root, path, &parent, fname) < 0) return NULL;
    
    uint32_t inum;
    if (find_in_dir(fs, parent, fname, &inum) < 0) return NULL;
    
    vnode* node = malloc(sizeof(vnode));
    if (!node) return NULL;
    memset(node, 0, sizeof(vnode));
    strncpy(node->name, fname, sizeof(node->name) - 1);
    node->ops = &hfs_vnode_ops;
    node->flags = flags;
    node->vfs_ptr = root->vfs_ptr;
    
    hfs_vnode_data_t* vdata = malloc(sizeof(hfs_vnode_data_t));
    if (!vdata) { free(node); return NULL; }
    vdata->inode_num = inum;
    if (read_inode(fs, inum, &vdata->inode) < 0) { free(vdata); free(node); return NULL; }
    
    node->type = vdata->inode.i_is_directory ? V_DIRECTORY : V_FILE;
    node->data = vdata;
    return node;
}

int32_t hfs_close(vnode* node) {
    if (!node) return -1;
    if (node->data) free(node->data);
    free(node);
    return 0;
}

// I/O operations
int32_t hfs_read(vnode* node, uint32_t offset, uint32_t size, void* buf) {
    if (!node || !buf || size == 0) return size == 0 ? 0 : -1;
    
    hfs_vnode_data_t* vdata = (hfs_vnode_data_t*)node->data;
    hfs_data_t* fs = (hfs_data_t*)node->vfs_ptr->fs_data;
    struct inode* ino = &vdata->inode;
    
    if (offset >= ino->i_size) return 0;
    if (offset + size > ino->i_size) size = ino->i_size - offset;
    
    uint32_t read_cnt = 0;
    while (read_cnt < size) {
        uint32_t bidx = (offset + read_cnt) / BLOCK_SIZE;
        uint32_t boff = (offset + read_cnt) % BLOCK_SIZE;
        uint32_t to_read = BLOCK_SIZE - boff;
        if (to_read > size - read_cnt) to_read = size - read_cnt;
        
        uint32_t bn = get_data_block(fs, ino, bidx, false);
        if (!bn) { // Sparse file hole
            memset((uint8_t*)buf + read_cnt, 0, to_read);
            read_cnt += to_read;
            continue;
        }
        
        union block b;
        if (blkread(fs->device, bn, &b) < 0) return -1;
        memcpy((uint8_t*)buf + read_cnt, b.data + boff, to_read);
        read_cnt += to_read;
    }
    return read_cnt;
}

int32_t hfs_write(vnode* node, uint32_t offset, uint32_t size, void* buf) {
    if (!node || !buf || size == 0) return size == 0 ? 0 : -1;
    
    hfs_vnode_data_t* vdata = (hfs_vnode_data_t*)node->data;
    hfs_data_t* fs = (hfs_data_t*)node->vfs_ptr->fs_data;
    struct inode* ino = &vdata->inode;
    
    uint32_t written = 0;
    while (written < size) {
        uint32_t bidx = (offset + written) / BLOCK_SIZE;
        uint32_t boff = (offset + written) % BLOCK_SIZE;
        uint32_t to_write = BLOCK_SIZE - boff;
        if (to_write > size - written) to_write = size - written;
        
        uint32_t bn = get_data_block(fs, ino, bidx, true);
        if (!bn) return -1;
        
        union block b;
        if (boff || to_write != BLOCK_SIZE) {
            if (blkread(fs->device, bn, &b) < 0) memset(&b, 0, BLOCK_SIZE);
        }
        
        memcpy(b.data + boff, (uint8_t*)buf + written, to_write);
        if (blkwrite(fs->device, bn, &b) < 0) return -1;
        written += to_write;
    }
    
    if (offset + written > ino->i_size) ino->i_size = offset + written;
    return write_inode(fs, vdata->inode_num, ino) < 0 ? -1 : written;
}
