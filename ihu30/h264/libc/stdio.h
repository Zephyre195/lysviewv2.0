/* stdio.h - the formatting the decoder's headers declare. Nothing on the device prints: the decoder's messages are dropped. */
#ifndef IHU_H264_STDIO_H
#define IHU_H264_STDIO_H
#include <stddef.h>
#include <stdarg.h>
int snprintf(char *s, size_t n, const char *fmt, ...);
int vsnprintf(char *s, size_t n, const char *fmt, va_list ap);
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#endif
