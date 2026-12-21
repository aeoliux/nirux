#include <stdio.h>
#include <string.h>
#include <cmdline.h>

char kcmdline[256];

char *kcmdline_get(const char *param, char *restrict dst, size_t n) {
    char copy[256];
    memcpy(copy, kcmdline, 256);

    char *current = copy, *next = NULL;
    while ((next = strtkc(current, ' '))) {
        char *key = current;
        char *val = strtkc(current, '=');

        if (val && !strcmp(key, param)) {
            strncpy(dst, val, n);
            return dst;
        }

        current = next;
    }

    return NULL;
}