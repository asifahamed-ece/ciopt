#if defined(_WIN32) && !defined(_WIN32_WINNT)
#define _WIN32_WINNT 0x0600     /* for GetFinalPathNameByHandle */
#endif
#include "file_path.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif

typedef struct {
    bool exists;
    bool regular;
    char id[FILE_ID_SIZE];
} FileInfo;

static bool _is_separator(char ch)
{
#ifdef _WIN32
    return ch == '/' || ch == '\\';
#else
    return ch == '/';
#endif
}

/* The part after the last separator */
static const char *_base_name(const char *path)
{
    const char *base = path;
    for (const char *p = path; *p; p++)
        if (_is_separator(*p)) base = p + 1;
    return base;
}

static char *_copy(const char *text, size_t length)
{
    char *copy = (char *)malloc(length + 1);
    if (!copy) return NULL;
    memcpy(copy, text, length);
    copy[length] = '\0';
    return copy;
}

#ifdef _WIN32

static HANDLE _open_handle(const char *path)
{
    return CreateFileA(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                       OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
}

static FileInfo _file_info(const char *path)
{
    FileInfo info = { false, false, "" };
    HANDLE file = _open_handle(path);
    if (file == INVALID_HANDLE_VALUE) return info;
    BY_HANDLE_FILE_INFORMATION data;
    if (GetFileInformationByHandle(file, &data)) {
        info.exists = true;
        info.regular = GetFileType(file) == FILE_TYPE_DISK &&
                       !(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
        snprintf(info.id, sizeof(info.id), "%lx:%lx:%lx", (unsigned long)data.dwVolumeSerialNumber,
                 (unsigned long)data.nFileIndexHigh, (unsigned long)data.nFileIndexLow);
    }
    CloseHandle(file);
    return info;
}

static bool _same_name(const char *a, const char *b)
{
    return _stricmp(a, b) == 0;
}

/* The final path starts with \\?\ or, for a network share, with \\?\UNC\ */
static char *_without_prefix(char *path)
{
    if (strncmp(path, "\\\\?\\UNC\\", 8) == 0) memmove(path + 1, path + 7, strlen(path + 7) + 1);
    else if (strncmp(path, "\\\\?\\", 4) == 0) memmove(path, path + 4, strlen(path + 4) + 1);
    return path;
}

char *path_canonical(const char *path)
{
    HANDLE file = _open_handle(path);
    if (file == INVALID_HANDLE_VALUE) return NULL;
    char *result = NULL;
    DWORD size = GetFinalPathNameByHandleA(file, NULL, 0, FILE_NAME_NORMALIZED);
    if (size > 0) result = (char *)calloc((size_t)size + 1, 1);
    DWORD length = result ? GetFinalPathNameByHandleA(file, result, size + 1, FILE_NAME_NORMALIZED) : 0;
    CloseHandle(file);
    if (length == 0 || length > size) {             /* some drives cannot tell */
        free(result);
        result = _fullpath(NULL, path, 0);
    }
    if (!result) return NULL;
    _without_prefix(result);
    for (char *p = result; *p; p++)
        if (*p == '\\') *p = '/';
    return result;
}

#else /* POSIX */

static FileInfo _file_info(const char *path)
{
    FileInfo info = { false, false, "" };
    struct stat data;
    if (stat(path, &data) != 0) return info;
    info.exists = true;
    info.regular = S_ISREG(data.st_mode);
    snprintf(info.id, sizeof(info.id), "%llx:%llx",
             (unsigned long long)data.st_dev, (unsigned long long)data.st_ino);
    return info;
}

static bool _same_name(const char *a, const char *b)
{
    return strcmp(a, b) == 0;
}

char *path_canonical(const char *path)
{
    return realpath(path, NULL);
}

#endif

bool path_file_id(const char *path, char id[FILE_ID_SIZE])
{
    FileInfo info = _file_info(path);
    memcpy(id, info.id, FILE_ID_SIZE);
    return info.exists;
}

bool path_is_file(const char *path)
{
    return _file_info(path).regular;
}

char *path_parent(const char *path)
{
    size_t length = (size_t)(_base_name(path) - path);
    if (length == 0) return _copy(".", 1);
    return _copy(path, length);
}

bool path_same_file(const char *a, const char *b)
{
    FileInfo x = _file_info(a), y = _file_info(b);
    if (x.exists != y.exists) return false;
    if (x.exists) return x.regular && y.regular && strcmp(x.id, y.id) == 0;

    /* Two files still to be written */
    if (!_same_name(_base_name(a), _base_name(b))) return false;
    char *parent_a = path_parent(a), *parent_b = path_parent(b);
    char id_a[FILE_ID_SIZE], id_b[FILE_ID_SIZE];
    bool same = parent_a && parent_b && path_file_id(parent_a, id_a) &&
                path_file_id(parent_b, id_b) && strcmp(id_a, id_b) == 0;
    free(parent_a);
    free(parent_b);
    return same;
}

char *path_relative(const char *directory, const char *path)
{
    size_t length = strlen(directory), shared = 0, i = 0;
    for (; i < length && directory[i] == path[i]; i++)
        if (path[i] == '/') shared = i + 1;
    if (i == length && path[i] == '/') shared = i + 1;      /* all of directory */
    if (shared == 0) return _copy(path, strlen(path));

    size_t up = 0;
    if (shared < length) {
        up = 1;
        for (i = shared; i < length; i++) up += directory[i] == '/';
    }
    const char *rest = path + shared;
    char *result = (char *)malloc(up * 3 + strlen(rest) + 1);
    if (!result) return NULL;
    for (i = 0; i < up; i++) memcpy(result + i * 3, "../", 3);
    strcpy(result + up * 3, rest);
    return result;
}
