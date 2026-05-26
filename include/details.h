#pragma once
#include <cstdio>
#include <cstdlib> //给自身发送abort信号

namespace net {
#define LOG_DEBUG(fmt, ...) \
    printf("[%s:%d][DEBUG] " fmt "\n", __FILE__, __LINE__, ##__VA_ARGS__)
#define LOG_ERROR(fmt, ...) \
    printf("[%s:%d][ERROR] " fmt "\n", __FILE__, __LINE__, ##__VA_ARGS__)
#define LOG_FATAL(fmt, ...) \
    do { \
        printf("[%s:%d][FATAL] " fmt "\n", __FILE__, __LINE__, ##__VA_ARGS__); \
        abort(); \
    } while(0)
}