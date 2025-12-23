#include <stdio.h>
#include <stdarg.h>
#include <time.h>
#include <string.h>
#include <errno.h>
#include "../include/logger.h"

void log_message(int level, const char *format, ...) {
    if (level < LOG_LEVEL) {
        return;
    }
    
    time_t now;
    struct tm *tm_info;
    char time_str[20];
    
    time(&now);
    tm_info = localtime(&now);
    strftime(time_str, sizeof(time_str), "%Y-%m-%d %H:%M:%S", tm_info);
    
    const char *level_str;
    switch (level) {
        case LOG_LEVEL_DEBUG:
            level_str = "DEBUG";
            break;
        case LOG_LEVEL_INFO:
            level_str = "INFO";
            break;
        case LOG_LEVEL_WARN:
            level_str = "WARN";
            break;
        case LOG_LEVEL_ERROR:
            level_str = "ERROR";
            break;
        default:
            level_str = "UNKNOWN";
            break;
    }
    
    va_list args;
    va_start(args, format);
    fprintf(stderr, "[%s] %s: ", time_str, level_str);
    vfprintf(stderr, format, args);
    fprintf(stderr, "\n");
    va_end(args);
}