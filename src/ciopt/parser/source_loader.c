#include "source_loader.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
    #include <windows.h>
    #include <direct.h>
#else
    #include <dirent.h>
    #include <sys/stat.h>
#endif

static bool _has_extension(const char *filename, const char *const *extensions, size_t ext_count)
{
    const char *dot = strrchr(filename, '.');
    if (!dot) return false;

    for (size_t i = 0; i < ext_count; i++) {
        if (strcmp(dot, extensions[i]) == 0)
            return true;
    }
    return false;
}

static bool _is_excluded(const char *dirname, const char *const *exclude_dirs, size_t exclude_count)
{
    for (size_t i = 0; i < exclude_count; i++) {
        if (strcmp(dirname, exclude_dirs[i]) == 0)
            return true;
    }
    return false;
}

static int _count_lines(const char *content, size_t length)
{
    int lines = 1;
    for (size_t i = 0; i < length; i++)
        if (content[i] == '\n') lines++;
    return lines;
}

SourceFile *source_load(const char *path)
{
    if (!path) return NULL;

    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;

    /* Read until end of file rather than asking for the size first: size
     * queries give nonsense for directories, pipes and /dev/stdin. */
    size_t capacity = 8192, length = 0;
    char *content = (char *)malloc(capacity);
    while (content) {
        length += fread(content + length, 1, capacity - length - 1, fp);
        if (length < capacity - 1) break;           /* end of file or error */
        char *grown = capacity <= SIZE_MAX / 2
            ? (char *)realloc(content, capacity * 2) : NULL;
        if (!grown) { free(content); content = NULL; break; }
        content = grown;
        capacity *= 2;
    }
    bool failed = !content || ferror(fp);
    fclose(fp);

    SourceFile *sf = failed ? NULL : (SourceFile *)calloc(1, sizeof(SourceFile));
    if (sf) sf->path = strdup(path);
    if (!sf || !sf->path) {
        free(sf);
        free(content);
        return NULL;
    }

    content[length] = '\0';
    sf->content = content;
    sf->content_len = length;
    sf->line_count = _count_lines(content, length);
    return sf;
}

SourceFile *source_from_string(const char *content, const char *filename)
{
    if (!content) return NULL;

    SourceFile *sf = (SourceFile *)calloc(1, sizeof(SourceFile));
    if (!sf) return NULL;

    sf->path = strdup(filename ? filename : "<string>");
    sf->content_len = strlen(content);
    sf->content = strdup(content);
    if (!sf->path || !sf->content) {
        source_free(sf);
        return NULL;
    }
    sf->line_count = _count_lines(sf->content, sf->content_len);
    return sf;
}

void source_free(SourceFile *sf)
{
    if (!sf) return;
    free(sf->path);
    free(sf->content);
    free(sf);
}

char *source_get_line(const SourceFile *sf, int lineno)
{
    if (!sf || lineno < 1 || lineno > sf->line_count) return NULL;

    const char *p = sf->content;
    int current = 1;

    while (current < lineno && *p) {
        if (*p == '\n') current++;
        p++;
    }

    if (!*p) return NULL;

    /* Find end of line */
    const char *start = p;
    while (*p && *p != '\n') p++;

    /* Strip trailing \r (Windows CRLF) */
    size_t len = (size_t)(p - start);
    if (len > 0 && start[len - 1] == '\r') len--;
    
    char *line = (char *)malloc(len + 1);
    if (!line) return NULL;

    memcpy(line, start, len);
    line[len] = '\0';
    return line;
}

/*============================================================================
 * Recursive directory scan: collect paths, sort them, then load the files.
 *============================================================================*/

typedef struct {
    char **items;
    size_t count;
    size_t capacity;
} PathList;

static bool _path_list_add(PathList *list, char *path)
{
    if (list->count == list->capacity) {
        size_t capacity = list->capacity ? list->capacity * 2 : 32;
        char **items = (char **)realloc(list->items, capacity * sizeof(char *));
        if (!items) return false;
        list->items = items;
        list->capacity = capacity;
    }
    list->items[list->count++] = path;
    return true;
}

static char *_join_path(const char *dir, const char *name)
{
    size_t dir_len = strlen(dir), name_len = strlen(name);
    bool has_separator = dir_len > 0 && dir[dir_len - 1] == '/';
#ifdef _WIN32
    has_separator = has_separator || (dir_len > 0 && dir[dir_len - 1] == '\\');
    const char separator = '\\';
#else
    const char separator = '/';
#endif
    char *path = (char *)malloc(dir_len + name_len + 2);
    if (!path) return NULL;
    memcpy(path, dir, dir_len);
    if (!has_separator) path[dir_len++] = separator;
    memcpy(path + dir_len, name, name_len + 1);
    return path;
}

typedef struct {
    const char *const *extensions;
    size_t ext_count;
    const char *const *exclude_dirs;
    size_t exclude_count;
    PathList files;
} Scan;

static bool _scan(const char *dir_path, Scan *scan);

/* Takes ownership of path. Linked directories are skipped by the callers, so
 * a link that points back up the tree cannot cause endless recursion. */
static void _scan_entry(Scan *scan, const char *name, char *path,
                        bool is_dir, bool is_file)
{
    if (path && is_dir &&
        !_is_excluded(name, scan->exclude_dirs, scan->exclude_count)) {
        if (!_scan(path, scan))
            fprintf(stderr, "Warning: Skipped unreadable directory %s\n", path);
    } else if (path && is_file &&
               _has_extension(name, scan->extensions, scan->ext_count) &&
               _path_list_add(&scan->files, path)) {
        return;                                     /* the list owns it now */
    }
    free(path);
}

#ifdef _WIN32

static bool _scan(const char *dir_path, Scan *scan)
{
    char *pattern = _join_path(dir_path, "*");
    if (!pattern) return false;
    WIN32_FIND_DATAA entry;
    HANDLE handle = FindFirstFileA(pattern, &entry);
    free(pattern);
    if (handle == INVALID_HANDLE_VALUE) return false;
    do {
        const char *name = entry.cFileName;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        bool is_dir = (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        bool is_link = (entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        _scan_entry(scan, name, _join_path(dir_path, name), is_dir && !is_link, !is_dir);
    } while (FindNextFileA(handle, &entry));
    FindClose(handle);
    return true;
}

#else /* POSIX */

static bool _scan(const char *dir_path, Scan *scan)
{
    DIR *dir = opendir(dir_path);
    if (!dir) return false;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        const char *name = entry->d_name;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        char *path = _join_path(dir_path, name);
        struct stat link_info, info;
        if (!path || lstat(path, &link_info) != 0 || stat(path, &info) != 0) {
            free(path);
            continue;
        }
        _scan_entry(scan, name, path, S_ISDIR(link_info.st_mode), S_ISREG(info.st_mode));
    }
    closedir(dir);
    return true;
}

#endif

static int _compare_paths(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

SourceFile **source_scan_directory(const char *dir_path,
                                    const char *const *extensions,
                                    size_t ext_count,
                                    const char *const *exclude_dirs,
                                    size_t exclude_count)
{
    if (!dir_path) return NULL;

    Scan scan = { extensions, ext_count, exclude_dirs, exclude_count, { NULL, 0, 0 } };
    bool opened = _scan(dir_path, &scan);

    /* Directory order differs between machines; sorted output does not. */
    if (scan.files.count > 1)
        qsort(scan.files.items, scan.files.count, sizeof(char *), _compare_paths);

    SourceFile **files = opened
        ? (SourceFile **)calloc(scan.files.count + 1, sizeof(SourceFile *)) : NULL;
    size_t loaded = 0;
    for (size_t i = 0; i < scan.files.count; i++) {
        if (files) {
            SourceFile *sf = source_load(scan.files.items[i]);
            if (sf) files[loaded++] = sf;
            else fprintf(stderr, "Warning: Skipped unreadable file %s\n", scan.files.items[i]);
        }
        free(scan.files.items[i]);
    }
    free(scan.files.items);
    return files;
}

void source_scan_free(SourceFile **files)
{
    if (!files) return;
    for (size_t i = 0; files[i] != NULL; i++)
        source_free(files[i]);
    free(files);
}
