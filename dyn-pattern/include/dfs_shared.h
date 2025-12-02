#ifndef __DFS_SHARED__
#define __DFS_SHARED__

typedef struct dfs_superblock {
  uint32 valid;
  uint32 fs_block_size;
  uint32 num_total_blocks;
  uint32 inode_block_start;
  uint32 num_inode_blocks;
  uint32 num_inodes;
  uint32 fbv_block_start;
  uint32 num_fbv_blocks;
} dfs_superblock;

#define DFS_BLOCKSIZE 1024  // Must be an integer multiple of the disk blocksize

typedef struct dfs_block {
  char data[DFS_BLOCKSIZE];
} dfs_block;

typedef struct dfs_inode {
  // STUDENT: put inode structure internals here
  // IMPORTANT: sizeof(dfs_inode) MUST return 128 in order to fit in enough
  // inodes in the filesystem (and to make your life easier).  To do this, 
  // adjust the maximumm length of the filename until the size of the overall inode 
  // is 128 bytes.
  char inuse; // 1 byte
  uint32 size; // 4 bytes
  char filename[75]; // 75 bytes
  uint32 direct[10]; // 40 bytes
  uint32 indirect; // 4 bytes
  uint32 double_indirect; // 4 bytes
} dfs_inode;

typedef struct buffer_cache_item {
  uint32 block_num;
  dfs_block block;
  char dirty;
  char valid;
  uint32 count;
} buffer_cache_item;


#define DFS_MAX_FILESYSTEM_SIZE 0x4000000  // 64MB

#define DFS_FAIL -1
#define DFS_SUCCESS 1

#endif
