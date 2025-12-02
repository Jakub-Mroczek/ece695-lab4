#include "ostraps.h"
#include "dlxos.h"
#include "process.h"
#include "dfs.h"
#include "files.h"
#include "synch.h"

// You have already been told about the most likely places where you should use locks. You may use 
// additional locks if it is really necessary.

static file_descriptor fds[FILE_MAX_OPEN_FILES];
static lock_t fd_lock;

// STUDENT: put your file-level functions here
void FileModuleInit() {
    int i;
    fd_lock = LockCreate();
    for(i = 0; i < FILE_MAX_OPEN_FILES; i++) {
        fds[i].inuse = 0;
    }
}

// int FileOpen(char *filename, char *mode): open the given filename with one of three possible modes: "r", "w", "a". 
// If opening the file in "w" mode, and the file already exists, the inode should first be deleted and then reopened. 
// Return FILE_FAIL on failure, and the handle of a file descriptor on success. Remember to use locks whenever you allocate a new file descriptor. 
// If opening the file in "a" mode, position the write pointer at EOF and create the file if it does not exist. You can use dstrncmp function (misc.c) to compare strings.
int FileOpen(char *filename, char *mode) {
    int i;
    int fds_index = -1;
    uint32 handle;
    uint32 filesize;
    int need_create = 0;

    if(mode[0] != 'w' && mode[0] != 'r' && mode[0] != 'a') {
        printf("FileOpen: invalid mode %c\n", mode[0]);
        return FILE_FAIL;
    }

    handle = DfsInodeFilenameExists(filename);
    
    if(handle != DFS_FAIL) {
        for(i = 0; i < FILE_MAX_OPEN_FILES; i++) {
            if(fds[i].inuse == 1 && fds[i].inode == handle) {
                return FILE_FAIL;
            }
        }

        if(mode[0] == 'w') {
            if(DfsInodeDelete(handle) == DFS_FAIL) {
                printf("FileOpen: DfsInodeDelete(%d) failed\n", handle);
                return FILE_FAIL;
            }
            need_create = 1;
        }
    } else {
        if(mode[0] == 'r') {
            printf("FileOpen: file does not exist\n");
            return FILE_FAIL;
        }
        need_create = 1;
    }

    if(need_create) {
        if((handle = DfsInodeOpen(filename)) == DFS_FAIL) {
            printf("FileOpen: DfsInodeOpen failed\n");
            return FILE_FAIL;
        }
    }

    LockHandleAcquire(fd_lock);
    for(i = 0; i < FILE_MAX_OPEN_FILES; i++) {
        if(fds[i].inuse == 0) {
            fds_index = i;
            fds[i].inuse = 1;
            fds[i].inode = handle;
            fds[i].mode = mode[0];
            dstrcpy(fds[i].filename, filename);
            fds[i].process_id = GetCurrentPid();
            fds[i].eof = 0;
            fds[i].current_pos = 0;
            break;
        }
    }
    if(fds_index == -1) {
        printf("FileOpen: No more available file descriptors\n");
        LockHandleRelease(fd_lock);
        return FILE_FAIL;
    }

    if(mode[0] == 'a') {
        filesize = DfsInodeFilesize(handle);
        if(filesize == DFS_FAIL) {
            printf("FileOpen: DfsInodeFilesize(%d) failed\n", handle);
            fds[fds_index].inuse = 0;
            LockHandleRelease(fd_lock);
            return FILE_FAIL;    
        }
        fds[fds_index].current_pos = filesize;
    }
    LockHandleRelease(fd_lock);

    return fds_index;
}
  
int FileClose(int handle) {
    file_descriptor *fd;

    if(handle < 0 || handle >= FILE_MAX_OPEN_FILES) {
        printf("FileClose: Invalid handle %d\n", handle);
        return FILE_FAIL;
    }
    fd = &fds[handle];
    if(fd->inuse == 0) {
        printf("FileClose: FD with handle %d is not in use\n", handle);
        return FILE_FAIL;
    }
    if(fd->process_id != GetCurrentPid()) {
        printf("FileClose: Process %d doesn't own FD %d\n", GetCurrentPid(), handle);
        return FILE_FAIL;
    }

    LockHandleAcquire(fd_lock);
    fd->inuse = 0;
    LockHandleRelease(fd_lock);

    return FILE_SUCCESS;
}

int FileRead(int handle, void *mem, int num_bytes) {
    int bytes_read;
    file_descriptor *fd;

    if(handle < 0 || handle >= FILE_MAX_OPEN_FILES) {
        printf("FileRead: Invalid handle %d\n", handle);
        return FILE_FAIL;
    }
    if(mem == NULL) {
        printf("FileRead: Invalid mem\n");
        return FILE_FAIL;
    }
    if(num_bytes < 0) {
        printf("FileRead: Invalid num_bytes %d\n", num_bytes);
        return FILE_FAIL;
    }
    if(num_bytes > FILE_MAX_READWRITE_BYTES) {
        printf("FileRead: num_bytes %d exceeds maximum %d\n", num_bytes, FILE_MAX_READWRITE_BYTES);
        return FILE_FAIL;
    }

    fd = &fds[handle];
    if(fd->inuse == 0) {
        printf("FileRead: FD with handle %d is not in use\n", handle);
        return FILE_FAIL;
    }
    if(fd->process_id != GetCurrentPid()) {
        printf("FileRead: Process %d doesn't own FD %d\n", GetCurrentPid(), handle);
        return FILE_FAIL;
    }
    if(fd->eof == 1) {
        printf("FileRead: EOF flag already set\n");
        return FILE_FAIL;
    }

    bytes_read = DfsInodeReadBytes(fd->inode, mem, fd->current_pos, num_bytes);
    if(bytes_read == DFS_FAIL) {
        printf("FileRead: DfsInodeReadBytes() failure\n");
        return FILE_FAIL;
    }

    if(bytes_read < num_bytes) {
        fd->eof = 1;
    }
    fd->current_pos += bytes_read;

    return bytes_read;
}

// int FileWrite(int handle, void *mem, int num_bytes): write num_bytes to the open file descriptor identified by handle. 
// If the file is opened with mode="r", then return failure. Return FILE_FAIL on failure, and the number of bytes written on success.
int FileWrite(int handle, void *mem, int num_bytes) {
    int bytes_written;
    file_descriptor *fd;

    if(handle < 0 || handle >= FILE_MAX_OPEN_FILES) {
        printf("FileWrite: Invalid handle %d\n", handle);
        return FILE_FAIL;
    }
    if(mem == NULL) {
        printf("FileWrite: Invalid mem\n");
        return FILE_FAIL;
    }
    if(num_bytes < 0) {
        printf("FileWrite: Invalid num_bytes %d\n", num_bytes);
        return FILE_FAIL;
    }
    if(num_bytes > FILE_MAX_READWRITE_BYTES) {
        printf("FileWrite: num_bytes %d exceeds maximum %d\n", num_bytes, FILE_MAX_READWRITE_BYTES);
        return FILE_FAIL;
    }

    fd = &fds[handle];
    if(fd->inuse == 0) {
        printf("FileWrite: FD with handle %d is not in use\n", handle);
        return FILE_FAIL;
    }
    if(fd->process_id != GetCurrentPid()) {
        printf("FileWrite: Process %d doesn't own FD %d\n", GetCurrentPid(), handle);
        return FILE_FAIL;
    }
    if(fd->mode == 'r') {
        printf("FileWrite: FD with handle %d is in read mode only\n", handle);
        return FILE_FAIL;
    }

    bytes_written = DfsInodeWriteBytes(fd->inode, mem, fd->current_pos, num_bytes);
    if(bytes_written == DFS_FAIL) {
        printf("FileWrite: DfsInodeWriteBytes() failure\n");
        return FILE_FAIL;
    }

    fd->current_pos += bytes_written;
    fd->eof = 0;

    return bytes_written;
}

// int FileSeek(int handle, int num_bytes, int from_where): seek num_bytes within the file descriptor identified by handle, from the location specified by from_where. 
// There are three possible values for from_where: FILE_SEEK_CUR (seek relative to the current position), FILE_SEEK_SET (seek relative to the beginning of the file), 
// and FILE_SEEK_END (seek relative to the end of the file). Any seek operation will clear the eof flag.
int FileSeek(int handle, int num_bytes, int from_where) {
    file_descriptor *fd;
    int new_pos;
    uint32 filesize;
    
    if(handle < 0 || handle >= FILE_MAX_OPEN_FILES) {
        printf("FileSeek: Invalid handle %d\n", handle);
        return FILE_FAIL;
    }
    if(from_where != FILE_SEEK_CUR && from_where != FILE_SEEK_SET && from_where != FILE_SEEK_END) {
        printf("FileSeek: Invalid from_where %d\n", from_where);
        return FILE_FAIL;
    }
    
    fd = &fds[handle];
    if(fd->inuse == 0) {
        printf("FileSeek: FD with handle %d is not in use\n", handle);
        return FILE_FAIL;
    }
    if(fd->process_id != GetCurrentPid()) {
        printf("FileSeek: Process %d doesn't own FD %d\n", GetCurrentPid(), handle);
        return FILE_FAIL;
    }
    
    if(from_where == FILE_SEEK_SET) {
        new_pos = num_bytes;
    } else if(from_where == FILE_SEEK_CUR) {
        new_pos = fd->current_pos + num_bytes;
    } else {
        filesize = DfsInodeFilesize(fd->inode);
        if(filesize == DFS_FAIL) {
            printf("FileSeek: DfsInodeFilesize failed\n");
            return FILE_FAIL;
        }
        new_pos = filesize + num_bytes;
    }
    
    if(new_pos < 0) {
        printf("FileSeek: Cannot seek to negative position\n");
        return FILE_FAIL;
    }
    
    if(fd->mode == 'r') {
        filesize = DfsInodeFilesize(fd->inode);
        if(filesize == DFS_FAIL) {
            printf("FileSeek: DfsInodeFilesize failed\n");
            return FILE_FAIL;
        }
        if(new_pos > filesize) {
            printf("FileSeek: Cannot seek past EOF in read mode\n");
            return FILE_FAIL;
        }
    }
    
    fd->current_pos = new_pos;
    fd->eof = 0;
    
    return FILE_SUCCESS;
}

int FileDelete(char *filename) {
    int i;
    uint32 inode_handle;
    
    if(filename == NULL) {
        printf("FileDelete: filename is NULL\n");
        return FILE_FAIL;
    }
    
    inode_handle = DfsInodeFilenameExists(filename);
    if(inode_handle == DFS_FAIL) {
        printf("FileDelete: file '%s' does not exist\n", filename);
        return FILE_FAIL;
    }
    
    for(i = 0; i < FILE_MAX_OPEN_FILES; i++) {
        if(fds[i].inuse == 1 && fds[i].inode == inode_handle) {
            printf("FileDelete: file '%s' is currently open\n", filename);
            return FILE_FAIL;
        }
    }
    
    if(DfsInodeDelete(inode_handle) == DFS_FAIL) {
        printf("FileDelete: DfsInodeDelete failed for '%s'\n", filename);
        return FILE_FAIL;
    }
    
    return FILE_SUCCESS;
}

int FileRename(char *oldname, char *newname) {
    int i;
    uint32 inode_handle;
    
    if(oldname == NULL || newname == NULL) {
        printf("FileRename: NULL filename provided\n");
        return FILE_FAIL;
    }
    
    inode_handle = DfsInodeFilenameExists(oldname);
    if(inode_handle == DFS_FAIL) {
        printf("FileRename: file '%s' does not exist\n", oldname);
        return FILE_FAIL;
    }
    
    if(DfsInodeFilenameExists(newname) != DFS_FAIL) {
        printf("FileRename: file '%s' already exists\n", newname);
        return FILE_FAIL;
    }
    
    if(DfsInodeRename(inode_handle, newname) == DFS_FAIL) {
        printf("FileRename: DfsInodeRename failed\n");
        return FILE_FAIL;
    }
    
    for(i = 0; i < FILE_MAX_OPEN_FILES; i++) {
        if(fds[i].inuse == 1 && fds[i].inode == inode_handle) {
            dstrcpy(fds[i].filename, newname);
            break;
        }
    }
    
    return FILE_SUCCESS;
}

