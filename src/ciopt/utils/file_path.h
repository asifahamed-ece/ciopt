#ifndef CIOPT_FILE_PATH_H
#define CIOPT_FILE_PATH_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * Telling files apart and naming them the same way on every system.
 * Returned strings must be freed by the caller.
 *============================================================================*/

/* Long enough for any file id */
#define FILE_ID_SIZE 64

/* Write a text that is the same for every way to reach this file: other
 * spellings of its path, and links. Returns false if there is no such file. */
bool path_file_id(const char *path, char id[FILE_ID_SIZE]);

/* Is this an ordinary file, and not a directory, device or pipe? */
bool path_is_file(const char *path);

/* Would writing to one of these change the other? Neither has to exist.
 * Devices and pipes never count as the same. */
bool path_same_file(const char *a, const char *b);

/* The directory part of a path, "." if it has none. */
char *path_parent(const char *path);

/* The absolute path without links, "." and "..", with '/' on every system.
 * Returns NULL if nothing is there. */
char *path_canonical(const char *path);

/* A canonical path as seen from a canonical directory, for example "src/a.c"
 * or "../b.c". Stays absolute when it is on another drive. */
char *path_relative(const char *directory, const char *path);

#ifdef __cplusplus
}
#endif

#endif /* CIOPT_FILE_PATH_H */
