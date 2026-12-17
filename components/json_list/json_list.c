#include "json_list.h"
#include <stdarg.h>
#include <stdio.h>

void json_list_begin(json_list_t *list, char *buf, size_t size)
{
    list->buf = buf;
    list->size = size;
    list->len = 1;
    list->count = 0;
    buf[0] = '[';
    buf[1] = '\0';
}

bool json_list_add(json_list_t *list, const char *fmt, ...)
{
    size_t pos = list->len;
    // One byte stays free for the closing "]"; vsnprintf reserves the NUL.
    size_t limit = list->size - pos - 1;

    if (list->count > 0) {
        if (limit < 2) {
            return false;
        }
        list->buf[pos++] = ',';
        limit--;
    }

    va_list args;
    va_start(args, fmt);
    int written = vsnprintf(list->buf + pos, limit, fmt, args);
    va_end(args);

    if (written < 0 || (size_t)written >= limit) {
        list->buf[list->len] = '\0';
        return false;
    }
    list->len = pos + (size_t)written;
    list->count++;
    return true;
}

size_t json_list_end(json_list_t *list)
{
    list->buf[list->len++] = ']';
    list->buf[list->len] = '\0';
    return list->len;
}
