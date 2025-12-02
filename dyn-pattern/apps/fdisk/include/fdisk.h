#ifndef __FDISK_H__
#define __FDISK_H__

typedef unsigned int uint32;

#include "dfs_shared.h" // This gets us structures and #define's from main filesystem driver

#define FDISK_INODE_BLOCK_START 2
#define FDISK_INODE_NUM_BLOCKS 32 // Number of file system blocks to use for inodes
#define FDISK_NUM_INODES 256 //STUDENT: define this
#define FDISK_FBV_BLOCK_START 34 //STUDENT: define this
#define FDISK_BOOT_FILESYSTEM_BLOCKNUM 0 // Where the boot record and superblock reside in the filesystem

#ifndef NULL
#define NULL (void *)0x0
#endif

//STUDENT: define additional parameters here, if any
#define DFS_FBV_MAX_NUM_WORDS ((0x4000000/DFS_BLOCKSIZE)/32) // (64MB / 1024 bytes per block) / 32 bits per word = 8192 bytes
#define FDISK_INODE_BLOCK_END (FDISK_INODE_BLOCK_START + FDISK_INODE_NUM_BLOCKS)
#define FDISK_INODE_SIZE 128

#endif
