/**
 * @file    tiny_snprintf.h
 * @brief   极简 snprintf 声明；源码中通过 #define snprintf Tiny_Snprintf 使用。
 */
#ifndef TINY_SNPRINTF_H
#define TINY_SNPRINTF_H

#include <stddef.h>

int Tiny_Snprintf(char *buffer, size_t size, const char *format, ...);

#endif /* TINY_SNPRINTF_H */
