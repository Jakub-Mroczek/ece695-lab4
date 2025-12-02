#ifndef __FILES_SHARED__
#define __FILES_SHARED__

#ifndef __dlxos_h__
typedef unsigned int uint32;
#endif

#define FILE_SEEK_SET 1
#define FILE_SEEK_END 2
#define FILE_SEEK_CUR 3

#define FILE_MAX_FILENAME_LENGTH 75

#define FILE_MAX_READWRITE_BYTES 4096

typedef struct file_descriptor {
  // STUDENT: put file descriptor info here
  char inuse;
  char filename[75];
  uint32 inode;
  char eof;
  char mode;
  uint32 current_pos;
  uint32 process_id;

} file_descriptor;

#define FILE_FAIL -1
#define FILE_EOF -1
#define FILE_SUCCESS 1

#endif
