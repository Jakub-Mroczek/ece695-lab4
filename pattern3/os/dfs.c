#include "ostraps.h"
#include "dlxos.h"
#include "traps.h"
#include "queue.h"
#include "disk.h"
#include "dfs.h"
#include "synch.h"
#include "clock.h"

static dfs_inode inodes[DFS_NUM_INODES]; // all inodes
static dfs_superblock sb; // superblock
static uint32 fbv[DFS_FBV_ARRAY_SIZE]; // Free block vector
static buffer_cache_item buffer_cache[DFS_BUFFER_CACHE_SIZE];

// You have already been told about the most likely places where you should use locks. You may use 
// additional locks if it is really necessary.
static lock_t cache_lock;
static lock_t inode_lock;
static lock_t fbv_lock;
static lock_t stats_lock;

static uint32 cache_use_counter = 0;
static uint32 disk_writes = 0;
static uint32 disk_reads = 0;
static float last_miss_latency_ms = 0.0f;
static float latency_ms = 0.0f;
static uint32 cache_hits = 0;
static uint32 cache_misses = 0;
static float hit_rate = 0.0f;
static float miss_rate = 0.0f;

static uint32 negativeone = 0xFFFFFFFF;
static inline uint32 invert(uint32 n) { return n ^ negativeone; }


// STUDENT: put your file system level functions below.
// Some skeletons are provided. You can implement additional functions.

///////////////////////////////////////////////////////////////////
// Non-inode functions first
///////////////////////////////////////////////////////////////////

//-----------------------------------------------------------------
// DfsModuleInit is called at boot time to initialize things and
// open the file system for use.
//-----------------------------------------------------------------

void DfsModuleInit() {
// You essentially set the file system as invalid and then open 
// using DfsOpenFileSystem().
    cache_lock = LockCreate();
    inode_lock = LockCreate();
    fbv_lock = LockCreate();
    stats_lock = LockCreate();

    DfsInvalidate();
    DfsOpenFileSystem();
}

//-----------------------------------------------------------------
// DfsInavlidate marks the current version of the filesystem in
// memory as invalid.  This is really only useful when formatting
// the disk, to prevent the current memory version from overwriting
// what you already have on the disk when the OS exits.
//-----------------------------------------------------------------

void DfsInvalidate() {
// This is just a one-line function which sets the valid bit of the 
// superblock to 0.
    sb.valid = 0;
}

//-------------------------------------------------------------------
// DfsOpenFileSystem loads the file system metadata from the disk
// into memory.  Returns DFS_SUCCESS on success, and DFS_FAIL on 
// failure.
//-------------------------------------------------------------------

int DfsOpenFileSystem() {
    int i;
    disk_block d_blk;
    dfs_block dfs_blk;

    //Basic steps:
    // Check that filesystem is not already open
    if (sb.valid == 1) {
        printf("DfsOpenFileSystem: filesystem already open!\n");
        return DFS_FAIL;
    }

    // Read superblock from disk.  Note this is using the disk read rather 
    // than the DFS read function because the DFS read requires a valid 
    // filesystem in memory already, and the filesystem cannot be valid 
    // until we read the superblock. Also, we don't know the block size 
    // until we read the superblock, either.
    if (DiskReadBlock(4, &d_blk) == DISK_FAIL) {
        printf("DfsOpenFileSystem: failed to read superblock\n");
        return DFS_FAIL;
    }
    // Copy the data from the block we just read into the superblock in memory
    bcopy(d_blk.data, (char *)&sb, sizeof(dfs_superblock));

    if (sb.valid != 1) {
        printf("DfsOpenFileSystem: superblock not valid on disk\n");
        return DFS_FAIL;
    }

    // All other blocks are sized by virtual block size:
    // Set buffer cache as invalid
    LockHandleAcquire(cache_lock);
    for(i = 0; i < DFS_BUFFER_CACHE_SIZE; i++) {
        buffer_cache[i].valid = 0;
    }
    LockHandleRelease(cache_lock);
    // Read inodes
    for(i = 0; i < sb.num_inode_blocks; i++) {
        if(DfsReadBlock(sb.inode_block_start + i, &dfs_blk) == DFS_FAIL) {
            printf("DfsOpenFileSystem: failed to read inode block%d\n", i);
            return DFS_FAIL;
        }
        bcopy(dfs_blk.data, (char *)&inodes[i * (sb.fs_block_size/sizeof(dfs_inode))], sb.fs_block_size);
    }
    // Read free block vector
    for(i = 0; i < sb.num_fbv_blocks; i++) {
        if(DfsReadBlock(sb.fbv_block_start + i, &dfs_blk) == DFS_FAIL) {
            printf("DfsOpenFileSystem: failed to read fbv block %d\n", i);
            return DFS_FAIL;
        }
        bcopy(dfs_blk.data, (char *)&fbv[i * (sb.fs_block_size / 4)], sb.fs_block_size);
    }
    // Change superblock to be invalid, write back to disk, then change 
    // it back to be valid in memory
    sb.valid = 0;
    bzero(d_blk.data, DISK_BLOCKSIZE);
    bcopy((char *)&sb, d_blk.data, sizeof(dfs_superblock));
    if (DiskWriteBlock(4, &d_blk) == DISK_FAIL) {
        printf("DfsOpenFileSystem: failed to invalidate superblock\n");
        return DFS_FAIL;
    }
    if (DiskWriteBlock(DFS_BACKUP_SUPERBLOCK_BLOCKNUM*(sb.fs_block_size/DISK_BLOCKSIZE), &d_blk) == DISK_FAIL) {
        printf("DfsOpenFileSystem: failed to invalidate backup superblock\n");
        return DFS_FAIL;
    }
    sb.valid = 1;

    printf("DfsOpenFileSystem: filesystem opened successfully\n");
    return DFS_SUCCESS;
}


//-------------------------------------------------------------------
// DfsCloseFileSystem writes the current memory version of the
// filesystem metadata to the disk, and invalidates the memory's 
// version.
//-------------------------------------------------------------------

int DfsCloseFileSystem() {
    int i;
    disk_block d_blk;
    dfs_block dfs_blk;

    if (sb.valid != 1) {
        printf("DfsCloseFileSystem: filesystem not open!\n");
        return DFS_FAIL;
    }

    // Write inodes
    for(i = 0; i < sb.num_inode_blocks; i++) {
        bcopy((char *)&inodes[i * (sb.fs_block_size/sizeof(dfs_inode))], dfs_blk.data, sb.fs_block_size);
        if(DfsWriteBlock(sb.inode_block_start + i, &dfs_blk) == DFS_FAIL) {
            printf("DfsCloseFileSystem: failed to write inode block %d\n", i);
            return DFS_FAIL;
        }
    }
    // Write free block vector
    for(i = 0; i < sb.num_fbv_blocks; i++) {
        bcopy((char *)&fbv[i * (sb.fs_block_size / 4)], dfs_blk.data, sb.fs_block_size);
        if(DfsWriteBlock(sb.fbv_block_start + i, &dfs_blk) == DFS_FAIL) {
            printf("DfsCloseFileSystem: failed to write fbv block %d\n", i);
            return DFS_FAIL;
        }
    }

    if(DfsCacheFlush() == DFS_FAIL) {
        printf("DfsCloseFileSystem: failed to write back cache\n");
        return DFS_FAIL;
    }

    // Write superblock
    sb.valid = 1;
    bzero(d_blk.data, DISK_BLOCKSIZE);
    bcopy((char *)&sb, d_blk.data, sizeof(dfs_superblock));
    if (DiskWriteBlock(4, &d_blk) == DISK_FAIL) {
        printf("DfsCloseFileSystem: failed to write superblock\n");
        return DFS_FAIL;
    }
    if (DiskWriteBlock(DFS_BACKUP_SUPERBLOCK_BLOCKNUM*(sb.fs_block_size/DISK_BLOCKSIZE), &d_blk) == DISK_FAIL) {
        printf("DfsCloseFileSystem: failed to write backup superblock\n");
        return DFS_FAIL;
    }

    sb.valid = 0;
    return DFS_SUCCESS;
}


//-----------------------------------------------------------------
// DfsAllocateBlock allocates a DFS block for use. Remember to use 
// locks where necessary.
//-----------------------------------------------------------------

uint32 DfsAllocateBlock() {
// Check that file system has been validly loaded into memory
// Find the first free block using the free block vector (FBV), mark it in use
// Return handle to block
    int i;
    int j;
    uint32 fbv_word;
    if (sb.valid != 1) {
        printf("DfsAllocateBlock: filesystem not open!\n");
        return DFS_FAIL;
    }
    LockHandleAcquire(fbv_lock);

    for (i = 0; i < DFS_FBV_ARRAY_SIZE; i++) {
        if (fbv[i] != 0) {  // has at least one free slot 
            fbv_word = fbv[i];
            for (j = 0; j < 32; j++) {
                if (fbv_word & (1 << j)) {
                    fbv[i] &= invert(1 << j);
                    LockHandleRelease(fbv_lock);
                    return (i * 32) + j;
                }
            }
        }
    }
    LockHandleRelease(fbv_lock); 
    return DFS_FAIL;
}


//-----------------------------------------------------------------
// DfsFreeBlock deallocates a DFS block.
//-----------------------------------------------------------------

int DfsFreeBlock(uint32 blocknum) {
    if (sb.valid != 1) {
        printf("DfsFreeBlock: filesystem not open!\n");
        return DFS_FAIL;
    }
    if (blocknum >= sb.num_total_blocks) {
        printf("DfsFreeBlock: invalid block number %d\n", blocknum);
        return DFS_FAIL;
    }
    LockHandleAcquire(fbv_lock);
    fbv[blocknum / 32] |= (1 << (blocknum % 32));
    LockHandleRelease(fbv_lock); 
    return DFS_SUCCESS;
}


//-----------------------------------------------------------------
// DfsReadBlockUncached reads an allocated DFS block from the disk
// (which could span multiple physical disk blocks).  The block
// must be allocated in order to read from it.  Returns DFS_FAIL
// on failure, and the number of bytes read on success.  
//-----------------------------------------------------------------

int DfsReadBlockUncached(uint32 blocknum, dfs_block *b) {
    int i;
    volatile int j;
    disk_block db;
    if (sb.valid != 1) {
        printf("DfsReadBlockUncached: filesystem not valid\n");
        return DFS_FAIL;
    }
        if (blocknum >= sb.num_total_blocks) {
        printf("DfsReadBlockUncached: block %d out of range\n", blocknum);
        return DFS_FAIL;
    }

    for (i = 0; i < sb.fs_block_size/DISK_BLOCKSIZE; i++) {
        if(DiskReadBlock(blocknum*(sb.fs_block_size/DISK_BLOCKSIZE) + i, &db) == DISK_FAIL) {
            return DFS_FAIL;
        }
        bcopy(db.data, b->data + i*DISK_BLOCKSIZE, DISK_BLOCKSIZE);
    }
    LockHandleAcquire(stats_lock);
    disk_reads++;
    last_miss_latency_ms += 4;
    // printf("DEBUG:  Disk Reads: %u\n", disk_reads);
    LockHandleRelease(stats_lock);
    return sb.fs_block_size;    
}

//-----------------------------------------------------------------
// DfsReadBlock reads an allocated DFS block from the disk
// (which could span multiple physical disk blocks).  The block
// must be allocated in order to read from it.  Returns DFS_FAIL
// on failure, and the number of bytes read on success.  
//-----------------------------------------------------------------

int DfsReadBlock(uint32 blocknum, dfs_block *b) {
    uint32 cache_index;

    if (sb.valid != 1) {
        printf("DfsReadBlock: filesystem not valid\n");
        return DFS_FAIL;
    }
        if (blocknum >= sb.num_total_blocks) {
        printf("DfsReadBlock: block %d out of range\n", blocknum);
        return DFS_FAIL;
    }

    if((cache_index = DfsCacheHit(blocknum)) != DFS_FAIL) {
        // cache hit
        cache_hits++;
        LockHandleAcquire(cache_lock);
        bcopy(buffer_cache[cache_index].block.data, b->data, sb.fs_block_size);
        buffer_cache[cache_index].count = cache_use_counter++;
        LockHandleRelease(cache_lock);
    }
    else {
        //cache miss
        cache_misses++;
        LockHandleAcquire(stats_lock);
        last_miss_latency_ms = 0;
        LockHandleRelease(stats_lock);
        if((cache_index = DfsCacheAllocateSlot(blocknum)) == DFS_FAIL) {
            printf("DfsReadBlock: failed to allocate block %d in cache\n", blocknum);
            return DFS_FAIL;
        }
        LockHandleAcquire(cache_lock);
        bcopy(buffer_cache[cache_index].block.data, b->data, sb.fs_block_size);
        LockHandleRelease(cache_lock);

        latency_ms = (last_miss_latency_ms + latency_ms*(cache_misses-1))/cache_misses;
        hit_rate = ((float)cache_hits/(float)(cache_misses + cache_hits))*100.0f;
        miss_rate = ((float)cache_misses/(float)(cache_misses + cache_hits))*100.0f;
        LockHandleAcquire(stats_lock);
        printf("Cache Miss: Hit Rate = %.3f%%, Miss Rate = %.3f%%, ", hit_rate, miss_rate);
        printf("Disk Reads = %u, Disk Writes = %u, ", disk_reads, disk_writes);
        printf("Miss Handling Latency = %.2fms\n", latency_ms);
        LockHandleRelease(stats_lock);
    }
    return sb.fs_block_size;
}



//-----------------------------------------------------------------
// DfsWriteBlockUncached writes to an allocated DFS block on the disk
// (which could span multiple physical disk blocks).  The block
// must be allocated in order to write to it.  Returns DFS_FAIL
// on failure, and the number of bytes written on success.  
//-----------------------------------------------------------------

int DfsWriteBlockUncached(uint32 blocknum, dfs_block *b){
    int i;
    volatile int j;
    disk_block db;
    if (sb.valid != 1) {
        printf("DfsWriteBlockUncached: filesystem not valid\n");
        return DFS_FAIL;
    }
    if (blocknum >= sb.num_total_blocks) {
        printf("DfsWriteBlockUncached: block %d out of range\n", blocknum);
        return DFS_FAIL;
    }

    for (i = 0; i < sb.fs_block_size/DISK_BLOCKSIZE; i++) {
        bcopy(b->data + i*DISK_BLOCKSIZE, db.data, DISK_BLOCKSIZE);
        if(DiskWriteBlock(blocknum*(sb.fs_block_size/DISK_BLOCKSIZE) + i, &db) == DISK_FAIL) {
          return DFS_FAIL;
        }
    }
    LockHandleAcquire(stats_lock);
    disk_writes++;
    last_miss_latency_ms += 4;
    // printf("DEBUG:  Disk Writes: %u\n", disk_writes);
    LockHandleRelease(stats_lock);
    return sb.fs_block_size;    
}

//-----------------------------------------------------------------
// DfsWriteBlock writes to an allocated DFS block on the disk
// (which could span multiple physical disk blocks).  The block
// must be allocated in order to write to it.  Returns DFS_FAIL
// on failure, and the number of bytes written on success.  
//-----------------------------------------------------------------

int DfsWriteBlock(uint32 blocknum, dfs_block *b){
    uint32 cache_index;

    if (sb.valid != 1) {
        printf("DfsWriteBlock: filesystem not valid\n");
        return DFS_FAIL;
    }
        if (blocknum >= sb.num_total_blocks) {
        printf("DfsWriteBlock: block %d out of range\n", blocknum);
        return DFS_FAIL;
    }

    if((cache_index = DfsCacheHit(blocknum)) != DFS_FAIL) {
        // cache hit
        cache_hits++;
        LockHandleAcquire(cache_lock);
        bcopy(b->data, buffer_cache[cache_index].block.data, sb.fs_block_size);
        buffer_cache[cache_index].count = cache_use_counter++;
        buffer_cache[cache_index].dirty = 1;
        LockHandleRelease(cache_lock);
    }
    else {
        //cache miss
        cache_misses++;
        LockHandleAcquire(stats_lock);
        last_miss_latency_ms = 0;
        LockHandleRelease(stats_lock);
        if((cache_index = DfsCacheAllocateSlot(blocknum)) == DFS_FAIL) {
            printf("DfsWriteBlock: failed to allocate block %d in cache\n", blocknum);
            return DFS_FAIL;
        }
        LockHandleAcquire(cache_lock);
        bcopy(b->data, buffer_cache[cache_index].block.data, sb.fs_block_size);
        buffer_cache[cache_index].dirty = 1;
        LockHandleRelease(cache_lock);

        latency_ms = (last_miss_latency_ms + latency_ms*(cache_misses-1))/cache_misses;
        hit_rate = ((float)cache_hits/(float)(cache_misses + cache_hits))*100.0f;
        miss_rate = ((float)cache_misses/(float)(cache_misses + cache_hits))*100.0f;
        LockHandleAcquire(stats_lock);
        printf("Cache Miss: Hit Rate = %.3f%%, Miss Rate = %.3f%%, ", hit_rate, miss_rate);
        printf("Disk Reads = %u, Disk Writes = %u, ", disk_reads, disk_writes);
        printf("Miss Handling Latency = %.2fms\n", latency_ms);
        LockHandleRelease(stats_lock);
    }
    return sb.fs_block_size;
}

int DfsCacheHit(int blocknum) {
    int i;
    for (i = 0; i < DFS_BUFFER_CACHE_SIZE; i++) {
        if (buffer_cache[i].block_num == blocknum && buffer_cache[i].valid) {
            return i;
        }
    }

    return DFS_FAIL;
}

int DfsCacheFlush() {
    int i;
    for (i = 0; i < DFS_BUFFER_CACHE_SIZE; i++) {
        if (buffer_cache[i].valid) {
            if (buffer_cache[i].dirty) {
                if(DfsWriteBlockUncached(buffer_cache[i].block_num, &buffer_cache[i].block) == DFS_FAIL) {
                    printf("DfsCacheFlush: failed to write DfsWriteBlockUncached\n");
                    return DFS_FAIL;
                }
            }
            buffer_cache[i].valid = 0;
        }
    }

    return DFS_SUCCESS;
}

int DfsCacheAllocateSlot(int blocknum) {
    int i;
    uint32 count = cache_use_counter;
    int evict_cache_block = 0;

    LockHandleAcquire(cache_lock);

    for (i = 0; i < DFS_BUFFER_CACHE_SIZE; i++) {
        if (!buffer_cache[i].valid) {
            if(DfsReadBlockUncached(blocknum, &buffer_cache[i].block) == DFS_FAIL) {
                printf("DfsCacheAllocateSlot: failed to copy block\n");
                LockHandleRelease(cache_lock);
                return DFS_FAIL;
            }
            buffer_cache[i].block_num = blocknum;
            buffer_cache[i].valid = 1;
            buffer_cache[i].dirty = 0;
            buffer_cache[i].count = cache_use_counter++;
            
            LockHandleRelease(cache_lock);
            return i;
        }
    }

    // evict block
    for (i = 0; i < DFS_BUFFER_CACHE_SIZE; i++) {
        if((int)(buffer_cache[i].count - count) < 0) {
            count = buffer_cache[i].count;
            evict_cache_block = i;
        }
    }

    if(buffer_cache[evict_cache_block].dirty == 1) {
        if(DfsWriteBlockUncached(buffer_cache[evict_cache_block].block_num, &buffer_cache[evict_cache_block].block) == DFS_FAIL) {
            printf("DfsCacheAllocateSlot: failed to write dirty block back\n");
            LockHandleRelease(cache_lock);
            return DFS_FAIL;
        }
    }

    if(DfsReadBlockUncached(blocknum, &buffer_cache[evict_cache_block].block) == DFS_FAIL) {
        printf("DfsCacheAllocateSlot: failed to copy block\n");
        LockHandleRelease(cache_lock);
        return DFS_FAIL;
    }
    buffer_cache[evict_cache_block].block_num = blocknum;
    buffer_cache[evict_cache_block].valid = 1;
    buffer_cache[evict_cache_block].dirty = 0;
    buffer_cache[evict_cache_block].count = cache_use_counter++;

    LockHandleRelease(cache_lock);
    return evict_cache_block;
}

////////////////////////////////////////////////////////////////////////////////
// Inode-based functions
////////////////////////////////////////////////////////////////////////////////

//-----------------------------------------------------------------
// DfsInodeFilenameExists looks through all the inuse inodes for 
// the given filename. If the filename is found, return the handle 
// of the inode. If it is not found, return DFS_FAIL.
//-----------------------------------------------------------------

uint32 DfsInodeFilenameExists(char *filename) {
    int i;
    int j;
    if (sb.valid != 1) {
        printf("DfsInodeFilenameExists: filesystem not valid\n");
        return DFS_FAIL;
    }
    if (filename == NULL) {
        printf("DfsInodeFilenameExists: filename is NULL\n");
        return DFS_FAIL;
    }
    for(i = 0; i < DFS_NUM_INODES; i++) {
        if (inodes[i].inuse == 1) {
            j = 0;
            while(filename[j] != '\0' && inodes[i].filename[j] != '\0') {
                if (filename[j] != inodes[i].filename[j]) {
                    break;
                }
                j++;
            }
            if (filename[j] == '\0' && inodes[i].filename[j] == '\0') {
                return i;
            }
        }
    }
    return DFS_FAIL;
}


//-----------------------------------------------------------------
// DfsInodeOpen: search the list of all inuse inodes for the 
// specified filename. If the filename exists, return the handle 
// of the inode. If it does not, allocate a new inode for this 
// filename and return its handle. Return DFS_FAIL on failure. 
// Remember to use locks whenever you allocate a new inode.
//-----------------------------------------------------------------

uint32 DfsInodeOpen(char *filename) {
    int i;
    int j;
    uint32 file_name_exists;

    if (sb.valid != 1) {
        printf("DfsInodeOpen: filesystem not valid\n");
        return DFS_FAIL;
    }
    if (filename == NULL) {
        printf("DfsInodeOpen: filename is NULL\n");
        return DFS_FAIL;
    }
    
    file_name_exists = DfsInodeFilenameExists(filename);
    if (file_name_exists != DFS_FAIL) {
        return file_name_exists;
    }

    LockHandleAcquire(inode_lock);
    for(i = 0; i < DFS_NUM_INODES; i++) {
        if (inodes[i].inuse == 0) {
            inodes[i].inuse = 1;
            inodes[i].size = 0;
            j = 0;
            while(filename[j] != '\0' && j < DFS_MAX_FILENAME_LENGTH - 1) {
                inodes[i].filename[j] = filename[j];
                j++;
            }
            // write last index as \0 termination
            inodes[i].filename[j] = '\0';
            for(j = 0; j < 10; j++) {
                inodes[i].direct[j] = 0;
            }
            inodes[i].indirect = 0;
            inodes[i].double_indirect = 0;
            LockHandleRelease(inode_lock);
            return i;
        }
    }
    LockHandleRelease(inode_lock);
    return DFS_FAIL;
}


//-----------------------------------------------------------------
// DfsInodeDelete de-allocates any data blocks used by this inode, 
// including the indirect addressing block if necessary, then mark 
// the inode as no longer in use. Use locks when modifying the 
// "inuse" flag in an inode.Return DFS_FAIL on failure, and 
// DFS_SUCCESS on success.
//-----------------------------------------------------------------

int DfsInodeDelete(uint32 handle) {
    int i, j;
    dfs_block indirect_blk;
    dfs_block double_indirect_blk;
    uint32 *indirect_table;
    uint32 *double_indirect_table;

    if (sb.valid != 1) {
        printf("DfsInodeDelete: filesystem not valid\n");
        return DFS_FAIL;
    }
    if (handle >= sb.num_inodes) {
        printf("DfsInodeDelete: invalid handle %d\n", handle);
        return DFS_FAIL;
    }
    if (inodes[handle].inuse == 0) {
        printf("DfsInodeDelete: inode %d not in use\n", handle);
        return DFS_FAIL;
    }

    LockHandleAcquire(inode_lock);

    // free direct blocks
    for (i = 0; i < 10; i++) {
        if (inodes[handle].direct[i] != 0) {
            if (DfsFreeBlock(inodes[handle].direct[i]) == DFS_FAIL) {
                printf("DfsInodeDelete: failed to free direct block %d\n", inodes[handle].direct[i]);
                LockHandleRelease(inode_lock);
                return DFS_FAIL;
            }
            inodes[handle].direct[i] = 0;
        }
    }

    // fre indirect blocks
    if (inodes[handle].indirect != 0) {
        // Read the indirect block
        if (DfsReadBlock(inodes[handle].indirect, &indirect_blk) == DFS_FAIL) {
            printf("DfsInodeDelete: failed to read indirect block\n");
            LockHandleRelease(inode_lock);
            return DFS_FAIL;
        }
        indirect_table = (uint32 *)indirect_blk.data;
        
        // free all data blocks in indirect block
        for (i = 0; i < sb.fs_block_size / 4; i++) {
            if (indirect_table[i] != 0) {
                if (DfsFreeBlock(indirect_table[i]) == DFS_FAIL) {
                    printf("DfsInodeDelete: failed to free indirect data block %d\n", indirect_table[i]);
                    LockHandleRelease(inode_lock);
                    return DFS_FAIL;
                }
            }
        }
        
        // free the indirect block
        if (DfsFreeBlock(inodes[handle].indirect) == DFS_FAIL) {
            printf("DfsInodeDelete: failed to free indirect block\n");
            LockHandleRelease(inode_lock);
            return DFS_FAIL;
        }
        inodes[handle].indirect = 0;
    }

    // free double-indirect blocks
    if (inodes[handle].double_indirect != 0) {
        // Read the double_indirect block
        if (DfsReadBlock(inodes[handle].double_indirect, &double_indirect_blk) == DFS_FAIL) {
            printf("DfsInodeDelete: failed to read double_indirect block\n");
            LockHandleRelease(inode_lock);
            return DFS_FAIL;
        }
        double_indirect_table = (uint32 *)double_indirect_blk.data;
        
        // loop over each indirect block in the double_indirect
        for (i = 0; i < sb.fs_block_size / 4; i++) {
            if (double_indirect_table[i] != 0) {
                // Read this indirect block
                if (DfsReadBlock(double_indirect_table[i], &indirect_blk) == DFS_FAIL) {
                    printf("DfsInodeDelete: failed to read indirect block in double_indirect\n");
                    LockHandleRelease(inode_lock);
                    return DFS_FAIL;
                }
                indirect_table = (uint32 *)indirect_blk.data;
                
                // free all data blocks in this indirect block
                for (j = 0; j < sb.fs_block_size / 4; j++) {
                    if (indirect_table[j] != 0) {
                        if (DfsFreeBlock(indirect_table[j]) == DFS_FAIL) {
                            printf("DfsInodeDelete: failed to free double_indirect data block %d\n", indirect_table[j]);
                            LockHandleRelease(inode_lock);
                            return DFS_FAIL;
                        }
                    }
                }
                
                // free this indirect block
                if (DfsFreeBlock(double_indirect_table[i]) == DFS_FAIL) {
                    printf("DfsInodeDelete: failed to free indirect block in double_indirect\n");
                    LockHandleRelease(inode_lock);
                    return DFS_FAIL;
                }
            }
        }
        
        // free the double_indirect block
        if (DfsFreeBlock(inodes[handle].double_indirect) == DFS_FAIL) {
            printf("DfsInodeDelete: failed to free double_indirect block\n");
            LockHandleRelease(inode_lock);
            return DFS_FAIL;
        }
        inodes[handle].double_indirect = 0;
    }

    inodes[handle].inuse = 0;
    inodes[handle].size = 0;

    LockHandleRelease(inode_lock);
    return DFS_SUCCESS;
}

//-----------------------------------------------------------------
// DfsInodeReadBytes reads num_bytes from the file represented by 
// the inode handle, starting at virtual byte start_byte, copying 
// the data to the address pointed to by mem. Return DFS_FAIL on 
// failure, and the number of bytes read on success.
//-----------------------------------------------------------------

int DfsInodeReadBytes(uint32 handle, void *mem, int start_byte, int num_bytes) {
    uint32 current_byte;
    uint32 bytes_read = 0;
    uint32 end_byte;
    dfs_block blk;
    uint32 virtual_blocknum;
    uint32 fs_block_num;
    uint32 block_offset;
    uint32 bytes_to_read_in_block;

    if (sb.valid != 1) {
        printf("DfsInodeReadBytes: filesystem not valid\n");
        return DFS_FAIL;
    }
    if (handle >= sb.num_inodes) {
        printf("DfsInodeReadBytes: invalid handle %d\n", handle);
        return DFS_FAIL;
    }
    if (inodes[handle].inuse == 0) {
        printf("DfsInodeReadBytes: inode %d not in use\n", handle);
        return DFS_FAIL;
    }
    if (mem == NULL) {
        printf("DfsInodeReadBytes: mem is NULL\n");
        return DFS_FAIL;
    }
    if (num_bytes <= 0) {
        return 0;
    }

    current_byte = start_byte;
    end_byte = start_byte + num_bytes;

    if (end_byte > inodes[handle].size) {
        end_byte = inodes[handle].size;
    }

    while (current_byte < end_byte) {
        virtual_blocknum = current_byte / sb.fs_block_size;
        block_offset = current_byte % sb.fs_block_size;
        bytes_to_read_in_block = sb.fs_block_size - block_offset;
        if(bytes_to_read_in_block > (end_byte - current_byte)) {
            bytes_to_read_in_block = end_byte - current_byte;
        }
        fs_block_num = DfsInodeTranslateVirtualToFilesys(handle, virtual_blocknum);

        if(fs_block_num == DFS_FAIL) {
            printf("DfsInodeReadBytes: failed to translate virtual blocknum to file system block number\n");
            return DFS_FAIL;
        }

        // block is not allocated, read all 0's
        if(fs_block_num == 0) {
            bzero((char *)mem + bytes_read, bytes_to_read_in_block);
        } 
        // else read block
        else {
            if(DfsReadBlock(fs_block_num, &blk) == DFS_FAIL) {
                printf("DfsInodeReadBytes: failed to read virtual block\n");
                return DFS_FAIL;
            }
            bcopy(blk.data + block_offset, (char *)mem + bytes_read, bytes_to_read_in_block);
        }

        current_byte += bytes_to_read_in_block;
        bytes_read += bytes_to_read_in_block;
    }
    
    return bytes_read;
}


//-----------------------------------------------------------------
// DfsInodeWriteBytes writes num_bytes from the memory pointed to 
// by mem to the file represented by the inode handle, starting at 
// virtual byte start_byte. Note that if you are only writing part 
// of a given file system block, you'll need to read that block 
// from the disk first. Return DFS_FAIL on failure and the number 
// of bytes written on success.
//-----------------------------------------------------------------

int DfsInodeWriteBytes(uint32 handle, void *mem, int start_byte, int num_bytes) {
    uint32 current_byte;
    uint32 bytes_written = 0;
    uint32 end_byte;
    dfs_block blk;
    uint32 virtual_blocknum;
    uint32 fs_block_num;
    uint32 block_offset;
    uint32 bytes_to_write_in_block;

    if (sb.valid != 1) {
        printf("DfsInodeWriteBytes: filesystem not valid\n");
        return DFS_FAIL;
    }
    if (handle >= sb.num_inodes) {
        printf("DfsInodeWriteBytes: invalid handle %d\n", handle);
        return DFS_FAIL;
    }
    if (inodes[handle].inuse == 0) {
        printf("DfsInodeWriteBytes: inode %d not in use\n", handle);
        return DFS_FAIL;
    }
    if (mem == NULL) {
        printf("DfsInodeWriteBytes: mem is NULL\n");
        return DFS_FAIL;
    }
    if (num_bytes <= 0) {
        return 0;
    }

    current_byte = start_byte;
    end_byte = start_byte + num_bytes;

    while (current_byte < end_byte) {
        virtual_blocknum = current_byte / sb.fs_block_size;
        block_offset = current_byte % sb.fs_block_size;
        bytes_to_write_in_block = sb.fs_block_size - block_offset;
        if(bytes_to_write_in_block > (end_byte - current_byte)) {
            bytes_to_write_in_block = end_byte - current_byte;
        }
        fs_block_num = DfsInodeTranslateVirtualToFilesys(handle, virtual_blocknum);

        if(fs_block_num == DFS_FAIL) {
            printf("DfsInodeWriteBytes: failed to translate virtual blocknum to file system block number\n");
            return DFS_FAIL;
        }

        // block is not allocated, allocate
        if(fs_block_num == 0) {
            fs_block_num = DfsInodeAllocateVirtualBlock(handle, virtual_blocknum);
            if(fs_block_num == DFS_FAIL) {
                printf("DfsInodeWriteBytes: failed to allocate virtual block\n");
                return DFS_FAIL;
            }
            bzero(blk.data, sb.fs_block_size);
        } 
        // if writing partially to block, read block first
        else if (bytes_to_write_in_block < sb.fs_block_size) {
            if(DfsReadBlock(fs_block_num, &blk) == DFS_FAIL) {
                printf("DfsInodeWriteBytes: failed to read virtual block\n");
                return DFS_FAIL;
            }
        }

        bcopy((char *)mem + bytes_written, blk.data + block_offset, bytes_to_write_in_block);
        if(DfsWriteBlock(fs_block_num, &blk) == DFS_FAIL) {
            printf("DfsInodeWriteBytes: failed to write virtual block\n");
            return DFS_FAIL;
        }

        current_byte += bytes_to_write_in_block;
        bytes_written += bytes_to_write_in_block;
    }

    LockHandleAcquire(inode_lock);
    if (end_byte > inodes[handle].size) {
        inodes[handle].size = end_byte;
    }
    LockHandleRelease(inode_lock);
    return bytes_written;
}


//-----------------------------------------------------------------
// DfsInodeFilesize simply returns the size of an inode's file. 
// This is defined as the maximum virtual byte number that has 
// been written to the inode thus far. Return DFS_FAIL on failure.
//-----------------------------------------------------------------

uint32 DfsInodeFilesize(uint32 handle) {
    if (sb.valid != 1) {
        printf("DfsInodeFilesize: filesystem not valid\n");
        return DFS_FAIL;
    }
    if (handle < 0 || handle >= sb.num_inodes) {
        printf("DfsInodeFilesize: invalid handle %d\n", handle);
        return DFS_FAIL;
    }
    if (inodes[handle].inuse == 0) {
        printf("DfsInodeFilesize: inode %d not in use\n", handle);
        return DFS_FAIL;
    }
    return inodes[handle].size;
}


//-----------------------------------------------------------------
// DfsInodeAllocateVirtualBlock allocates a new filesystem block 
// for the given inode, storing its blocknumber at index 
// virtual_blocknumber in the translation table. If the 
// virtual_blocknumber resides in the indirect address space, and 
// there is not an allocated indirect addressing table, allocate it. 
// Return DFS_FAIL on failure, and the newly allocated file system 
// block number on success.
//-----------------------------------------------------------------

uint32 DfsInodeAllocateVirtualBlock(uint32 handle, uint32 virtual_blocknum) {
    dfs_block indirect_blk;
    dfs_block double_indirect_blk;
    uint32 *indirect_table;
    uint32 *double_indirect_table;
    uint32 offset_from_double_indirect;
    uint32 indirect_table_index;
    uint32 block_index_in_indirect;
    uint32 fs_block_num;

    if (sb.valid != 1) {
        printf("DfsInodeAllocateVirtualBlock: filesystem not valid\n");
        return DFS_FAIL;
    }
    if (handle >= sb.num_inodes) {
        printf("DfsInodeAllocateVirtualBlock: invalid handle %d\n", handle);
        return DFS_FAIL;
    }
    if (inodes[handle].inuse == 0) {
        printf("DfsInodeAllocateVirtualBlock: inode %d not in use\n", handle);
        return DFS_FAIL;
    }

    LockHandleAcquire(inode_lock);
    
    if(virtual_blocknum < 10) {
        fs_block_num = DfsAllocateBlock();
        if (fs_block_num == DFS_FAIL) {
            printf("DfsInodeAllocateVirtualBlock: failed to allocate data block\n");
            LockHandleRelease(inode_lock);
            return DFS_FAIL;
        }
        inodes[handle].direct[virtual_blocknum] = fs_block_num;
        LockHandleRelease(inode_lock);
        return fs_block_num;
    }
    else if(virtual_blocknum < 10 + sb.fs_block_size/4) {
        // check if the indirect block needs to be allocated
        if (inodes[handle].indirect == 0) {
            inodes[handle].indirect = DfsAllocateBlock();
            if (inodes[handle].indirect == DFS_FAIL) {
                printf("DfsInodeAllocateVirtualBlock: failed to allocate indirect_blk\n");
                LockHandleRelease(inode_lock);
                return DFS_FAIL;
            }
            // init to zeros in memory
            bzero(indirect_blk.data, sb.fs_block_size);
        } else {
            // read existing indirect block
            if(DfsReadBlock(inodes[handle].indirect, &indirect_blk) == DFS_FAIL) {
                printf("DfsInodeAllocateVirtualBlock: failed to read indirect_blk\n");
                LockHandleRelease(inode_lock);
                return DFS_FAIL;
            }
        }
        
        fs_block_num = DfsAllocateBlock();
        if (fs_block_num == DFS_FAIL) {
            printf("DfsInodeAllocateVirtualBlock: failed to allocate data block\n");
            LockHandleRelease(inode_lock);
            return DFS_FAIL;
        }
        
        indirect_table = (uint32 *)indirect_blk.data;
        indirect_table[virtual_blocknum - 10] = fs_block_num;
        if(DfsWriteBlock(inodes[handle].indirect, &indirect_blk) == DFS_FAIL) {
            printf("DfsInodeAllocateVirtualBlock: failed to write indirect block\n");
            LockHandleRelease(inode_lock);
            return DFS_FAIL;
        }
        LockHandleRelease(inode_lock);
        return fs_block_num;
    }
    else if(virtual_blocknum < 10 + sb.fs_block_size/4 + (sb.fs_block_size/4)*(sb.fs_block_size/4)) {
        // check if the double_indirect block needs to be allocated
        if (inodes[handle].double_indirect == 0) {
            inodes[handle].double_indirect = DfsAllocateBlock();
            if (inodes[handle].double_indirect == DFS_FAIL) {
                printf("DfsInodeAllocateVirtualBlock: failed to allocate double_indirect_blk\n");
                LockHandleRelease(inode_lock);
                return DFS_FAIL;
            }
            // init to zeros in memory
            bzero(double_indirect_blk.data, sb.fs_block_size);
        } else {
            // read existing double_indirect block
            if(DfsReadBlock(inodes[handle].double_indirect, &double_indirect_blk) == DFS_FAIL) {
                printf("DfsInodeAllocateVirtualBlock: failed to read double_indirect_blk\n");
                LockHandleRelease(inode_lock);
                return DFS_FAIL;
            }
        }        

        offset_from_double_indirect = virtual_blocknum - (10 + sb.fs_block_size/4);
        indirect_table_index = offset_from_double_indirect / (sb.fs_block_size/4);
        block_index_in_indirect = offset_from_double_indirect % (sb.fs_block_size/4);
        double_indirect_table = (uint32 *)double_indirect_blk.data;

        // check if the single indirect block needs to be allocated in double_indirect
        if (double_indirect_table[indirect_table_index] == 0) {
            double_indirect_table[indirect_table_index] = DfsAllocateBlock();
            if (double_indirect_table[indirect_table_index] == DFS_FAIL) {
                printf("DfsInodeAllocateVirtualBlock: failed to allocate indirect_blk in double_indirect\n");
                LockHandleRelease(inode_lock);
                return DFS_FAIL;
            }
            // init to zeros in memory
            bzero(indirect_blk.data, sb.fs_block_size);
            // write double indirect block
            if(DfsWriteBlock(inodes[handle].double_indirect, &double_indirect_blk) == DFS_FAIL) {
                printf("DfsInodeAllocateVirtualBlock: failed to write double_indirect block\n");
                LockHandleRelease(inode_lock);
                return DFS_FAIL;
            }    
        } else {
            // read existing indirect block
            if(DfsReadBlock(double_indirect_table[indirect_table_index], &indirect_blk) == DFS_FAIL) {
                printf("DfsInodeAllocateVirtualBlock: failed to read indirect_blk in double_indirect\n");
                LockHandleRelease(inode_lock);
                return DFS_FAIL;
            }
        }        

        fs_block_num = DfsAllocateBlock();
        if (fs_block_num == DFS_FAIL) {
            printf("DfsInodeAllocateVirtualBlock: failed to allocate data block in double_indirect\n");
            LockHandleRelease(inode_lock);
            return DFS_FAIL;
        }

        // write single indirect block in double_indirect
        indirect_table = (uint32 *)indirect_blk.data;
        indirect_table[block_index_in_indirect] = fs_block_num;
        if(DfsWriteBlock(double_indirect_table[indirect_table_index], &indirect_blk) == DFS_FAIL) {
            printf("DfsInodeAllocateVirtualBlock: failed to write indirect block in double_indirect\n");
            LockHandleRelease(inode_lock);
            return DFS_FAIL;
        }
        LockHandleRelease(inode_lock);
        return fs_block_num;
    }

    printf("DfsInodeAllocateVirtualBlock: virtual_blocknum %d too large\n", virtual_blocknum);
    LockHandleRelease(inode_lock);
    return DFS_FAIL;
}


//-----------------------------------------------------------------
// DfsInodeTranslateVirtualToFilesys translates the 
// virtual_blocknum to the corresponding file system block using 
// the inode identified by handle. Return DFS_FAIL on failure.
//-----------------------------------------------------------------

uint32 DfsInodeTranslateVirtualToFilesys(uint32 handle, uint32 virtual_blocknum) {
    dfs_block dfs_blk;
    dfs_block double_indirect_blk;
    uint32 *indirect_table;
    uint32 *double_indirect_table;
    uint32 offset_from_double_indirect;
    uint32 indirect_table_index;
    uint32 block_index_in_indirect;

    if (sb.valid != 1) {
        printf("DfsInodeTranslateVirtualToFilesys: filesystem not valid\n");
        return DFS_FAIL;
    }
    if (handle >= sb.num_inodes) {
        printf("DfsInodeTranslateVirtualToFilesys: invalid handle %d\n", handle);
        return DFS_FAIL;
    }
    if (inodes[handle].inuse == 0) {
        printf("DfsInodeTranslateVirtualToFilesys: inode %d not in use\n", handle);
        return DFS_FAIL;
    }

    if(virtual_blocknum < 10) {
        return inodes[handle].direct[virtual_blocknum];
    }
    else if(virtual_blocknum < 10 + sb.fs_block_size/4) {
        if(inodes[handle].indirect == 0) {
            return 0;
        }
        if(DfsReadBlock(inodes[handle].indirect, &dfs_blk) == DFS_FAIL) {
            printf("DfsInodeTranslateVirtualToFilesys: failed to read indirect block\n");
            return DFS_FAIL;
        }
        indirect_table = (uint32 *)dfs_blk.data;
        return indirect_table[(virtual_blocknum - 10)];
    }
    else if(virtual_blocknum < 10 + sb.fs_block_size/4 + (sb.fs_block_size/4)*(sb.fs_block_size/4)) {
        if(inodes[handle].double_indirect == 0) {
            return 0;
        }
        if(DfsReadBlock(inodes[handle].double_indirect, &double_indirect_blk) == DFS_FAIL) {
            printf("DfsInodeTranslateVirtualToFilesys: failed to read double-indirect block\n");
            return DFS_FAIL;
        }
        
        offset_from_double_indirect = virtual_blocknum - (10 + sb.fs_block_size/4);
        indirect_table_index = offset_from_double_indirect / (sb.fs_block_size/4);
        block_index_in_indirect = offset_from_double_indirect % (sb.fs_block_size/4);
        double_indirect_table = (uint32 *)double_indirect_blk.data;
        
        if(double_indirect_table[indirect_table_index] == 0) {
            return 0;
        }
        if(DfsReadBlock(double_indirect_table[indirect_table_index], &dfs_blk) == DFS_FAIL) {
            printf("DfsInodeTranslateVirtualToFilesys: failed to read indirect block from double-indirect\n");
            return DFS_FAIL;
        }
        
        indirect_table = (uint32 *)dfs_blk.data;
        return indirect_table[block_index_in_indirect];    
    }

    printf("DfsInodeTranslateVirtualToFilesys: virtual_blocknum %d too large\n", virtual_blocknum);
    return DFS_FAIL;
}

int DfsInodeRename(uint32 handle, char *newname) {
    int i;
    
    if (sb.valid != 1) {
        printf("DfsInodeRename: filesystem not valid\n");
        return DFS_FAIL;
    }
    if (handle >= sb.num_inodes) {
        printf("DfsInodeRename: invalid handle %d\n", handle);
        return DFS_FAIL;
    }
    if (inodes[handle].inuse == 0) {
        printf("DfsInodeRename: inode %d not in use\n", handle);
        return DFS_FAIL;
    }
    if (newname == NULL) {
        printf("DfsInodeRename: newname is NULL\n");
        return DFS_FAIL;
    }
    
    // Copy the new filename
    i = 0;
    while(newname[i] != '\0' && i < DFS_MAX_FILENAME_LENGTH - 1) {
        inodes[handle].filename[i] = newname[i];
        i++;
    }
    inodes[handle].filename[i] = '\0';
    
    return DFS_SUCCESS;
}