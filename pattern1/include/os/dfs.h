#ifndef __DFS_H__
#define __DFS_H__

#include "dfs_shared.h"

#define DFS_SUPERBLOCK_BLOCKNUM 1
#define DFS_BACKUP_SUPERBLOCK_BLOCKNUM 65535
#define DFS_FBV_ARRAY_SIZE 2048
#define DFS_NUM_INODES 256
#define DFS_MAX_FILENAME_LENGTH 75
#define DFS_BUFFER_CACHE_SIZE 128

void DfsModuleInit();
void DfsInvalidate();
int DfsOpenFileSystem();
int DfsCloseFileSystem();
uint32 DfsAllocateBlock();
int DfsFreeBlock(uint32 blocknum);
int DfsReadBlockUncached(uint32 blocknum, dfs_block *b);
int DfsWriteBlockUncached(uint32 blocknum, dfs_block *b);

uint32 DfsInodeFilenameExists(char *filename);
uint32 DfsInodeOpen(char *filename);
int DfsInodeDelete(uint32 handle);
int DfsInodeReadBytes(uint32 handle, void *mem, int start_byte, int num_bytes);
int DfsInodeWriteBytes(uint32 handle, void *mem, int start_byte, int num_bytes);
uint32 DfsInodeFilesize(uint32 handle);
uint32 DfsInodeAllocateVirtualBlock(uint32 handle, uint32 virtual_blocknum);
uint32 DfsInodeTranslateVirtualToFilesys(uint32 handle, uint32 virtual_blocknum);
int DfsInodeRename(uint32 handle, char *newname);

int DfsReadBlock(uint32 blocknum, dfs_block *b);
int DfsWriteBlock(uint32 blocknum, dfs_block *b);
int DfsCacheHit(int blocknum);
int DfsCacheAllocateSlot(int blocknum);
int DfsCacheFlush();

#endif
