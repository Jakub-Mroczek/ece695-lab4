#include "usertraps.h"
#include "misc.h"

#include "fdisk.h"

int diskblocksize = 0; // These are global in order to speed things up
int disksize = 0;      // (i.e. fewer traps to OS to get the same number)

dfs_superblock sb;
dfs_inode inodes[FDISK_NUM_INODES];
uint32 fbv[DFS_FBV_MAX_NUM_WORDS];

int FdiskWriteBlock(uint32 blocknum, dfs_block *b); //You can use your own function. This function 
//calls disk_write_block() to write physical blocks to disk

static int negativeone = 0xFFFFFFFF;
static inline uint32 invert (uint32 n) {
  return (n ^ negativeone);
}

void main (int argc, char *argv[])
{
	// STUDENT: put your code here. Follow the guidelines below. They are just the main steps. 
	// You need to think of the finer details. You can use bzero() to zero out bytes in memory

  //Initializations and argc check

  // Need to invalidate filesystem before writing to it to make sure that the OS
  // doesn't wipe out what we do here with the old version in memory
  // You can use dfs_invalidate(); but it will be implemented in Problem 2. You can just do sb.valid = 0
  int i;
  int j;
  int num_filesystem_blocks = 0;
  dfs_block dfs_block_obj;
  int num_fbv_blocks = 0;
  
  dfs_invalidate();
  disksize = disk_size();
  diskblocksize = disk_blocksize();
  num_filesystem_blocks = disksize / DFS_BLOCKSIZE;
  num_fbv_blocks = (num_filesystem_blocks/8) / (DFS_BLOCKSIZE);
  
  // Make sure the disk exists before doing anything else
  if (disk_create() == DISK_FAIL) {
    Printf("fdisk (%d): ERROR - could not create disk\n", getpid());
    Exit();
  }
  // Write all inodes as not in use and empty (all zeros)
  for (i = 0; i < FDISK_NUM_INODES; i++) {
    inodes[i].inuse = 0;
    inodes[i].size = 0;
    inodes[i].filename[0] = '\0';
    for (j = 0; j < 10; j++) {
      inodes[i].direct[j] = 0;
    }
    inodes[i].indirect = 0;
    inodes[i].double_indirect = 0;
  }
  for (i = FDISK_INODE_BLOCK_START; i < FDISK_INODE_BLOCK_END; i++) {
    bcopy(&inodes[(i-FDISK_INODE_BLOCK_START)*(DFS_BLOCKSIZE/FDISK_INODE_SIZE)], dfs_block_obj.data, DFS_BLOCKSIZE);
    if (FdiskWriteBlock(i, &dfs_block_obj) == DFS_FAIL) {
      Printf("fdisk (%d): ERROR - could not write inode to disk\n", getpid());
      Exit();
    }
  }
  // Next, setup free block vector (fbv) and write free block vector to the disk
  for (i = 0; i < DFS_FBV_MAX_NUM_WORDS; i++) {
    fbv[i] = 0xFFFFFFFF;
  }
  for (i = 0; i < FDISK_FBV_BLOCK_START + num_fbv_blocks; i++) {
    fbv[i/32] &= invert(1 << (i%32));
  }
  fbv[DFS_FBV_MAX_NUM_WORDS-1] = 0x7FFFFFFF; // File disk block containing copy of super block

  for (i = FDISK_FBV_BLOCK_START; i < FDISK_FBV_BLOCK_START + num_fbv_blocks; i++) {
    bcopy(&fbv[(i-FDISK_FBV_BLOCK_START)*(DFS_BLOCKSIZE/4)], dfs_block_obj.data, DFS_BLOCKSIZE);
    if (FdiskWriteBlock(i, &dfs_block_obj) == DFS_FAIL) {
      Printf("fdisk (%d): ERROR - could not write fbv to disk\n", getpid());
      Exit();
    }
  }
  // Finally, setup superblock as valid filesystem and write superblock and boot record to disk: 
  // boot record is all zeros in the first physical block, and superblock structure goes into the second physical block
  sb.valid = 1;
  sb.fs_block_size = DFS_BLOCKSIZE;
  sb.num_total_blocks = num_filesystem_blocks;
  sb.inode_block_start = FDISK_INODE_BLOCK_START;
  sb.num_inode_blocks = FDISK_INODE_NUM_BLOCKS;
  sb.num_inodes = FDISK_NUM_INODES;
  sb.fbv_block_start = FDISK_FBV_BLOCK_START;
  sb.num_fbv_blocks = num_fbv_blocks;

  // write superblock (block 1)
  bzero(dfs_block_obj.data, DFS_BLOCKSIZE);
  bcopy(&sb, dfs_block_obj.data, sizeof(dfs_superblock));
  if (FdiskWriteBlock(1, &dfs_block_obj) == DFS_FAIL) {
    Printf("fdisk (%d): ERROR - could not write superblock\n", getpid());
    Exit();
  }
  // write backup superblock (block 65535)
  if (FdiskWriteBlock(65535, &dfs_block_obj) == DFS_FAIL) {
    Printf("fdisk (%d): ERROR - could not write backup superblock\n", getpid());
    Exit();
  }
  
  // write book record
  bzero(&dfs_block_obj, sizeof(dfs_block));
  if (FdiskWriteBlock(FDISK_BOOT_FILESYSTEM_BLOCKNUM, &dfs_block_obj) == DFS_FAIL) {
    Printf("fdisk (%d): ERROR - could not write boot record\n", getpid());
    Exit();
  }
  Printf("fdisk (%d): Formatted DFS disk for %d bytes.\n", getpid(), disksize);
}

int FdiskWriteBlock(uint32 blocknum, dfs_block *b) {
  int i;
  for (i = 0; i < DFS_BLOCKSIZE/diskblocksize; i++) {
    if(disk_write_block(blocknum*(DFS_BLOCKSIZE/diskblocksize) + i, b->data + i*diskblocksize) == DISK_FAIL) {
      return DISK_FAIL;
    }
  }
  return DFS_BLOCKSIZE;
}
