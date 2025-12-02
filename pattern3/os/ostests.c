#include "ostraps.h"
#include "dlxos.h"
#include "traps.h"
#include "disk.h"
#include "dfs.h"

void RunOSTests() {
  int i, j;
  uint32 h, bytes, errors, filesize;
  uint32 pattern = 0xDEADBEEF;
  uint32 pattern_out = 0;
  char buf[2000];
  char buf2[2000];
  char persist[1000];

  printf("\nStarting OS tests\n");

  printf("\nTest 1: Basic read/write\n");
  h = DfsInodeOpen("test1.txt");
  if (h == DFS_FAIL) {
    printf("Failed to open file\n");
    return;
  }
  
  bytes = DfsInodeWriteBytes(h, &pattern, 0, sizeof(pattern));
  printf("Wrote 0x%08X (%d bytes)\n", pattern, bytes);
  
  bytes = DfsInodeReadBytes(h, &pattern_out, 0, sizeof(pattern_out));
  printf("Read 0x%08X (%d bytes)\n", pattern_out, bytes);
  
  if(pattern == pattern_out) {
    printf("PASS\n");
  } else {
    printf("FAIL: got 0x%08X\n", pattern_out);
  }

  printf("\nTest 2: Non-aligned write\n");
  h = DfsInodeOpen("test2.txt");
  if (h == DFS_FAIL) {
    printf("Failed to open file\n");
    return;
  }
  
  for (i = 0; i < 347; i++) {
    buf[i] = 'A' + (i % 26);
  }
  
  bytes = DfsInodeWriteBytes(h, buf, 137, 347);
  printf("Wrote %d bytes at offset 137\n", bytes);
  
  bytes = DfsInodeReadBytes(h, buf2, 137, 347);
  printf("Read %d bytes\n", bytes);
  
  errors = 0;
  for (i = 0; i < 347; i++) {
    if (buf[i] != buf2[i]) errors++;
  }
  
  if (errors == 0) {
    printf("PASS\n");
  } else {
    printf("FAIL: %d mismatches\n", errors);
  }

  printf("\nTest 3: Large file with indirect\n");
  h = DfsInodeOpen("large.bin");
  if (h == DFS_FAIL) {
    printf("Failed to open file\n");
    return;
  }

  for (i = 0; i < 15000; i += 2000) {
    int size = (i + 2000 <= 15000) ? 2000 : (15000 - i);
    for (j = 0; j < size; j++) {
      buf[j] = (char)((i + j) % 256);
    }
    bytes = DfsInodeWriteBytes(h, buf, i, size);
    if (bytes != size) {
      printf("FAIL: write returned %d\n", bytes);
      return;
    }
  }
  printf("Wrote 15000 bytes total\n");

  filesize = DfsInodeFilesize(h);
  if (filesize != 15000) {
    printf("FAIL: size is %d\n", filesize);
    return;
  }

  bytes = DfsInodeReadBytes(h, buf2, 11000, 2000);
  printf("Read %d bytes from offset 11000\n", bytes);

  errors = 0;
  for (i = 0; i < 2000; i++) {
    if (buf2[i] != (char)((11000 + i) % 256)) errors++;
  }

  if (errors == 0) {
    printf("PASS\n");
  } else {
    printf("FAIL: %d mismatches\n", errors);
  }

  printf("\nTest 4: Persistence\n");
  h = DfsInodeOpen("persist.bin");
  if (h == DFS_FAIL) {
    printf("Failed to open file\n");
    return;
  }
  
  filesize = DfsInodeFilesize(h);
  
  if (filesize == 0) {
    printf("First run, writing data\n");
    for (i = 0; i < 1000; i++) {
      persist[i] = 0xAA + (i % 3);
    }
    bytes = DfsInodeWriteBytes(h, persist, 0, 1000);
    printf("Wrote %d bytes, rerun to verify\n", bytes);
  } else {
    printf("Second run, verifying data (size=%d)\n", filesize);
    bytes = DfsInodeReadBytes(h, persist, 0, 1000);
    
    errors = 0;
    for (i = 0; i < 1000; i++) {
      if (persist[i] != (char)(0xAA + (i % 3))) errors++;
    }
    
    if (errors == 0) {
      printf("PASS\n");
      DfsInodeDelete(h);
      printf("Deleted for clean test\n");
    } else {
      printf("FAIL: %d mismatches\n", errors);
    }
  }

  printf("\nFinished OS tests\n");
}