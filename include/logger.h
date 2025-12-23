#ifndef LOGGER_H
#define LOGGER_H

// 日志级别定义
#define LOG_LEVEL_DEBUG 0
#define LOG_LEVEL_INFO 1
#define LOG_LEVEL_WARN 2
#define LOG_LEVEL_ERROR 3

// 默认日志级别
#ifndef LOG_LEVEL
#define LOG_LEVEL LOG_LEVEL_INFO
#endif

// 日志函数声明
void log_message(int level, const char *format, ...);

// 错误处理宏
#define CHECK_ERROR(expr, msg) \
    do { \
        if (!(expr)) { \
            log_message(LOG_LEVEL_ERROR, "%s failed at line %d: %s (errno: %d, %s)", \
                       msg, __LINE__, #expr, errno, strerror(errno)); \
            return -1; \
        } \
    } while (0)

#endif // LOGGER_H