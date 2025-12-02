# Files Modified Per Assignment Part

## Part 1: fdisk
- `flat/apps/fdisk/fdisk/fdisk.c` - Format disk with DFS filesystem
- `flat/include/dfs_shared.h` - Superblock and inode structures
- `flat/include/os/disk.h` - Updated DISK_FILENAME and DISK_NUMBLOCKS

## Part 2: DFS Driver
- `flat/os/dfs.c` - DFS functions (DfsModuleInit, DfsOpenFileSystem, DfsInvalidate, DfsCloseFileSystem, DfsAllocateBlock, DfsFreeBlock, DfsReadBlock, DfsWriteBlock)
- `flat/os/process.c` - Added DfsModuleInit() call in ProcessModuleInit()
- `flat/include/dfs_shared.h` - Superblock, inode, and DFS constants
- `flat/include/os/dfs.h` - DFS function prototypes

## Part 3: Inode Functions
- `flat/os/dfs.c` - Inode functions (DfsInodeFilenameExists, DfsInodeOpen, DfsInodeDelete, DfsInodeReadBytes, DfsInodeWriteBytes, DfsInodeFilesize, DfsInodeAllocateVirtualBlock, DfsInodeTranslateVirtualToFilesys)

## Part 4: OS Tests
- `flat/os/ostests.c` - Test code for DFS driver and inode functions

## Part 5: File API
- `flat/os/files.c` - File descriptor functions (FileOpen, FileClose, FileRead, FileWrite, FileSeek, FileDelete, FileRename)
- `flat/os/process.c` - Added FileModuleInit() call in ProcessModuleInit()
- `flat/os/traps.c` - Added trap handlers (TrapFileOpen, TrapFileClose, TrapFileRead, TrapFileWrite, TrapFileSeek, TrapFileDelete)
- `flat/os/usertraps.s` - User trap interface definitions
- `flat/include/usertraps.h` - User trap function prototypes (file_open, file_close, file_read, file_write, file_seek, file_delete)
- `flat/include/files_shared.h` - File descriptor structure, constants, and uint32 typedef (for OS/user compatibility)
- `flat/include/os/files.h` - File API function prototypes

## Part 6: File API Test Application
- `flat/apps/file_api_test/file_api_test/file_api_test.c` - Application to test file API

## Part 7: Buffer Cache
- `flat/os/dfs.c` - Cache functions (DfsReadBlock, DfsWriteBlock, DfsCacheHit, DfsCacheAllocateSlot, DfsCacheFlush, DfsReadBlockUncached, DfsWriteBlockUncached)
- `flat/include/os/dfs.h` - Buffer cache structure (buffer_cache_item)

## Part 8: Pattern-Specific Cache Replacement
- `pattern1/os/dfs.c` - Cache replacement policy
- `pattern2/os/dfs.c` - Cache replacement policy
- `pattern3/os/dfs.c` - Cache replacement policy

## Part 9: Adaptive Buffer Cache
- `dyn-pattern/os/dfs.c` - Adaptive replacement algorithm

# Top Level
## dir
```
cd ~/ece695/lab4
```

## set env variables
```
export PATH="/home/min/a/ece695x/labs/common/dlxos/bin:$PATH"
export LD_LIBRARY_PATH=/home/min/a/ece695x/labs/common/gcc/lib
```

# Part 1 to 7
## dir
```
cd ~/ece695/lab4/flat
```

## make os
```
cd os && make clean
cd ..
mainframer.sh 'cd os && make'
```

## make fdisk
```
cd apps/fdisk && make clean
cd ../..
mainframer.sh 'cd apps/fdisk && make'
```

## run fdisk
```
cd os && make fdisk > ../fdisk_out.txt && cd ..
```

## make ostests
```
cd apps/ostests && make clean
cd ../..
mainframer.sh 'cd apps/ostests && make'
```

## run ostests
```
cd os && make ostests > ../ostests_out.txt && cd ..
```

## make file_api_test
```
cd apps/file_api_test && make clean
cd ../..
mainframer.sh 'cd apps/file_api_test && make'
```

## run file_api_test
```
cd os && make file_api_test > ../file_api_test_out.txt && cd ..
```


## blockprint
```
// physical block 4, FS block 1 (superblock)
./scripts/blockprint 4 /tmp/ece69520.img
```

# Part 8
## dir
```
cd ~/ece695/lab4/pattern1
cd ~/ece695/lab4/pattern2
cd ~/ece695/lab4/pattern3
```

## make os
```
cd os && make clean
cd ..
mainframer.sh 'cd os && make'
```

## pattern
```
cd apps/pattern && make clean
cd ../..
mainframer.sh 'cd apps/pattern && make'
cd os && make pattern > ../pattern_out.txt && cd ..
```

# Part 9
## dir
```
cd ~/ece695/lab4/dyn-pattern
```

## make os
```
cd os && make clean
cd ..
mainframer.sh 'cd os && make'
```

## pattern
```
cd apps/pattern && make clean
cd ../..
mainframer.sh 'cd apps/pattern && make'
cd os && make pattern > ../pattern_out.txt && cd ..
```