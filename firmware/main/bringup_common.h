#pragma once

#include <stdarg.h>
#include <stdio.h>

typedef enum {
    STAGE_PASS = 0,
    STAGE_FAIL = 1,
    STAGE_SKIP = 2,
} stage_result_t;

static inline const char *stage_result_str(stage_result_t res)
{
    switch (res) {
    case STAGE_PASS: return "PASS";
    case STAGE_FAIL: return "FAIL";
    case STAGE_SKIP: return "SKIP";
    default:         return "UNKNOWN";
    }
}

static inline void bringup_print_verdict(int stage_num, const char *name,
                                         stage_result_t res,
                                         const char *detail_fmt, ...)
{
    char detail[256];
    va_list args;
    va_start(args, detail_fmt);
    vsnprintf(detail, sizeof(detail), detail_fmt, args);
    va_end(args);

    printf("[STAGE %d] %s: %s (%s)\n", stage_num, name, stage_result_str(res), detail);
    fflush(stdout);
}
