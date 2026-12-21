#pragma once

#include <stdint.h>

extern char kcmdline[256];

char *kcmdline_get(const char *param, char *restrict dst, size_t n);