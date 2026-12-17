#pragma once

#include <stdbool.h>
#include <stddef.h>

// JSON array built in a fixed buffer: an item that does not fit is skipped,
// so the buffer always ends with "]" and NUL, never past its end.
// No ESP-IDF dependency.

typedef struct {
    char *buf;
    size_t size;
    size_t len;
    size_t count;
} json_list_t;

// size >= 3; writes "[" and a terminating NUL
void json_list_begin(json_list_t *list, char *buf, size_t size);
// Appends "," (after the first item) and the formatted item when it fits
// with room left for "]" and NUL; otherwise leaves the list unchanged.
bool json_list_add(json_list_t *list, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));
// Appends "]" and returns the string length
size_t json_list_end(json_list_t *list);
