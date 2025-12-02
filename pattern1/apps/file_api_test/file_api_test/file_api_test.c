#include "usertraps.h"
#include "misc.h"
#include "file_api_test.h"

#define TEST_DATA "Hello, this is a test of the file API! 123456789"
#define TEST_SIZE 50
#define LARGE_SIZE 2000

void main (int argc, char *argv[])
{
    int fd, i, bytes_written, bytes_read;
    char write_buf[LARGE_SIZE];
    char read_buf[LARGE_SIZE];
    
    Printf("Starting file API tests\n");
    
    Printf("\nTest 1: Write and read\n");
    fd = file_open("test.txt", "w");
    if (fd < 0) {
        Printf("ERROR: failed to open file\n");
        Exit();
    }
    
    bytes_written = file_write(fd, TEST_DATA, TEST_SIZE);
    if (bytes_written != TEST_SIZE) {
        Printf("ERROR: wrote %d bytes, expected %d\n", bytes_written, TEST_SIZE);
        Exit();
    }
    Printf("Wrote %d bytes\n", bytes_written);
    file_close(fd);
    
    fd = file_open("test.txt", "r");
    if (fd < 0) {
        Printf("ERROR: failed to reopen file\n");
        Exit();
    }
    
    bzero(read_buf, LARGE_SIZE);
    bytes_read = file_read(fd, read_buf, TEST_SIZE);
    if (bytes_read != TEST_SIZE) {
        Printf("ERROR: read %d bytes, expected %d\n", bytes_read, TEST_SIZE);
        Exit();
    }
    
    for (i = 0; i < TEST_SIZE; i++) {
        if (read_buf[i] != TEST_DATA[i]) {
            Printf("ERROR: mismatch at byte %d\n", i);
            Exit();
        }
    }
    Printf("Read and verified %d bytes\n", bytes_read);
    file_close(fd);
    
    Printf("\nTest 2: Append mode\n");
    fd = file_open("test.txt", "a");
    if (fd < 0) {
        Printf("ERROR: failed to open for append\n");
        Exit();
    }
    
    bytes_written = file_write(fd, " MORE", 5);
    Printf("Appended %d bytes\n", bytes_written);
    file_close(fd);
    
    fd = file_open("test.txt", "r");
    bzero(read_buf, LARGE_SIZE);
    bytes_read = file_read(fd, read_buf, TEST_SIZE + 5);
    Printf("Full file: %s\n", read_buf);
    file_close(fd);
    
    Printf("\nTest 3: Large file\n");
    for (i = 0; i < LARGE_SIZE; i++) {
        write_buf[i] = 'A' + (i % 26);
    }
    
    fd = file_open("large.txt", "w");
    bytes_written = file_write(fd, write_buf, LARGE_SIZE);
    if (bytes_written != LARGE_SIZE) {
        Printf("ERROR: wrote %d bytes, expected %d\n", bytes_written, LARGE_SIZE);
        Exit();
    }
    Printf("Wrote %d bytes\n", bytes_written);
    file_close(fd);
    
    fd = file_open("large.txt", "r");
    bzero(read_buf, LARGE_SIZE);
    bytes_read = file_read(fd, read_buf, LARGE_SIZE);
    
    for (i = 0; i < LARGE_SIZE; i++) {
        if (read_buf[i] != write_buf[i]) {
            Printf("ERROR: mismatch at byte %d\n", i);
            Exit();
        }
    }
    Printf("Verified %d bytes\n", bytes_read);
    file_close(fd);
    
    Printf("\nTest 4: Seek\n");
    fd = file_open("test.txt", "r");
    file_seek(fd, 7, FILE_SEEK_SET);
    
    bzero(read_buf, LARGE_SIZE);
    bytes_read = file_read(fd, read_buf, 10);
    Printf("Read from pos 7: %s\n", read_buf);
    
    file_seek(fd, 5, FILE_SEEK_CUR);
    bzero(read_buf, LARGE_SIZE);
    bytes_read = file_read(fd, read_buf, 10);
    Printf("After seek: %s\n", read_buf);
    file_close(fd);
    
    Printf("\nTest 5: Delete\n");
    if (file_delete("large.txt") < 0) {
        Printf("ERROR: delete failed\n");
        Exit();
    }
    
    fd = file_open("large.txt", "r");
    if (fd >= 0) {
        Printf("ERROR: file still exists\n");
        Exit();
    }
    Printf("Delete verified\n");
    
    Printf("\nAll tests passed!\n");
}