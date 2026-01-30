#ifndef _HFS_H
#define _HFS_H
/*******************************************************************************
 *
 *   @file		hfs.h
 *   @author    
 *   @brief		Implements an inode based simple filesystem with support for files
 *              and directories.
 *   @version	0.1
 *
*******************************************************************************/
//-----------------------------------------------------------------------------
// 		REQUIRED HEADERS
//-----------------------------------------------------------------------------

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include <fs/vfs.h>
#include <driver/block.h>

//-----------------------------------------------------------------------------
// 		INTERFACE DEFINES/TYPES
//-----------------------------------------------------------------------------

#define BLOCK_SIZE 						  512
#define INODE_SIZE 						  (sizeof(struct inode))

#define INODES_PER_BLOCK 				  (BLOCK_SIZE / INODE_SIZE)
#define INODE_DIRECT_POINTERS 			  13
#define INODE_INDIRECT_POINTERS_PER_BLOCK (BLOCK_SIZE / sizeof(uint16_t))

#define DIRECTORY_ENTRY_SIZE 			  ((sizeof(struct directory_entry)))
#define DIRECTORY_NAME_SIZE 			  28
#define DIRECTORY_DEPTH_LIMIT 			  10
#define DIRECTORY_ENTRIES_PER_BLOCK 	  (BLOCK_SIZE / DIRECTORY_ENTRY_SIZE)

#define FLAGS_PER_BLOCK 				  (BLOCK_SIZE / sizeof(uint32_t))

#define HFS_MAGIC 						  0x48465331  // "HFS1" in hex

typedef uint32_t off_t;

//-----------------------------------------------------------------------------
// 		INTERFACE DATA STRUCTURES
//-----------------------------------------------------------------------------

/* directory entry present in a directory block */
struct directory_entry {
    uint32_t inode_number;
    char name[DIRECTORY_NAME_SIZE];
};

/* a directory block contains a bunch of directory entries */
struct directory_block {
    struct directory_entry entries[DIRECTORY_ENTRIES_PER_BLOCK];
};

/* inode structure - represents a file or directory */
struct inode {
    uint32_t i_size;                                    // size of file in bytes
    uint32_t i_is_directory;                           // 1 if directory, 0 if file
    uint32_t i_direct_pointers[INODE_DIRECT_POINTERS]; // direct block pointers
    uint32_t i_single_indirect_pointer;                // indirect block pointer
};

/* superblock structure - contains filesystem metadata */
struct superblock {
    uint32_t s_blocks_count;            // total number of blocks
    uint32_t s_inodes_count;            // total number of inodes
    uint32_t s_block_bitmap;            // block number of block bitmap
    uint32_t s_inode_bitmap;            // block number of inode bitmap
    uint32_t s_inode_table_block_start; // first block of inode table
    uint32_t s_data_blocks_start;       // first data block
    uint32_t s_magic;                   // magic number for validation
};

/* union representing a generic block */
union block {
    struct superblock superblock;                                    // Superblock
    struct inode inodes[INODES_PER_BLOCK];                          // Inode block
    uint32_t bitmap[FLAGS_PER_BLOCK];                               // Bitmap block
    struct directory_block directory_block;                          // Directory block
    uint8_t data[BLOCK_SIZE];                                       // Data block
    uint16_t pointers[INODE_INDIRECT_POINTERS_PER_BLOCK];          // Indirect pointers
};

//-----------------------------------------------------------------------------
// 		INTERFACE FUNCTION PROTOTYPES
//-----------------------------------------------------------------------------

// Core filesystem operations
int32_t hfs_format(const char* device);
vfs*    hfs_mount(const char* device);
int32_t hfs_unmount(vfs* fsys);

// File/directory operations
int32_t hfs_create(vnode* root, const char* path);
int32_t hfs_mkdir(vnode* root, const char* path);
int32_t hfs_remove(vnode* root, const char* path);
vnode*  hfs_open(vnode* root, const char* path, uint32_t flags);
int32_t hfs_close(vnode* node);

// File I/O operations
int32_t hfs_read(vnode* node, uint32_t offset, uint32_t size, void* buf);
int32_t hfs_write(vnode* node, uint32_t offset, uint32_t size, void* buf);

// Debug/utility functions
int32_t fs_list(vfs* fsys, const char* path);
int32_t fs_stat_file(vfs* fsys, const char* path);
void    fs_stat(vfs* fsys);

//*****************************************************************************
//**
//** 	END [hfs.h]
//**
//*****************************************************************************
#endif // _HFS_H
