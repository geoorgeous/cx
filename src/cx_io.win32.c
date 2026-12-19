#include <stdio.h>
#include <sys/stat.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "cx_io.h"

#include <string.h>

int cx_io_filepath_is_file(const char* s_filepath) {
	struct stat st;
	return stat(s_filepath, &st) == 0 && (((st.st_mode) & _S_IFMT) == _S_IFREG);
}

int cx_io_filepath_is_dir(const char* s_filepath) {
	struct stat st;
	return stat(s_filepath, &st) == 0 && (((st.st_mode) & _S_IFMT) == _S_IFDIR);
}

struct cx_io_dir_internals {
    HANDLE find_handle;
};

struct cx_io_dir_entry_internals {
    int unused;
};

cx_result cx_io_dir_open(const char* s_dir, struct cx_io_dir* p_out) {
    size_t path_len = strlen(s_dir);

    if (path_len > (MAX_PATH - 3)) {
        return CX_ERROR_INVALID_ARG;
    }

    char path[MAX_PATH];
    snprintf(path, MAX_PATH, "%s\\*", s_dir);

    DWORD dir_attribs = GetFileAttributes(path);

    if (dir_attribs == INVALID_FILE_ATTRIBUTES) {
        return CX_ERROR_NOT_FOUND;
    }

    if (!(dir_attribs & FILE_ATTRIBUTE_DIRECTORY)) {
        return CX_ERROR_NOT_FOUND;
    }

    WIN32_FIND_DATA find_data;
    HANDLE find_handle = FindFirstFile(path, &find_data);

    if (find_handle == INVALID_HANDLE_VALUE) 
    {
        DWORD error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND)
        {
            return CX_ERROR_UNKNOWN;
        }
    } 

    *p_out = (struct cx_io_dir) {
        .s_dir = s_dir
    };

	struct cx_io_dir_internals* p_internals = (void*)p_out->internals_.bytes_;
    *p_internals = (struct cx_io_dir_internals) {
        .find_handle = find_handle
    };

    return CX_SUCCESS;
}

cx_result cx_io_dir_next_entry(struct cx_io_dir* p_dir, struct cx_io_dir_entry* p_out) {
	DWORD error;

    struct cx_io_dir_internals* p_internals = (void*)p_dir->internals_.bytes_;

    if (p_internals->find_handle == INVALID_HANDLE_VALUE) {
        *p_out = (struct cx_io_dir_entry) {
            .p_dir = p_dir,
            .type = CX_IO_DIR_ENTRY_TYPE_end
        };
        return CX_SUCCESS;
    }

    WIN32_FIND_DATA find_data;
    FindNextFile(p_internals->find_handle, &find_data);

    if (FindNextFile(p_internals->find_handle, &find_data) == 0) {
        error = GetLastError();

        if (error == ERROR_NO_MORE_FILES) {
            *p_out = (struct cx_io_dir_entry) {
                .p_dir = p_dir,
                .type = CX_IO_DIR_ENTRY_TYPE_end
            };
            return CX_SUCCESS;
        }

        // actual error
        return CX_ERROR_UNKNOWN;
    }
    
    *p_out = (struct cx_io_dir_entry) {
        .p_dir = p_dir,
        .s_name = find_data.cFileName
    };

    if (find_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
        p_out->type = CX_IO_DIR_ENTRY_TYPE_dir;
    } else {
        p_out->type = CX_IO_DIR_ENTRY_TYPE_file;
    }

    return CX_SUCCESS;
}

void cx_io_dir_close(struct cx_io_dir* p_dir) {
	struct cx_io_dir_internals* p_internals = (void*)p_dir->internals_.bytes_;
    FindClose(p_internals->find_handle);
	*p_dir = (struct cx_io_dir){0};
}
