/* string.h for the decoder on the unit. Its memory routines are mem.S's (NEON), under names of their own: crt0.c defines memcpy,
 * memset and memmove for the rest of the app, and the linker takes one definition of each name. The decoder's explicit calls are
 * renamed here. The calls the compiler makes by itself are named memcpy and memset as well and stay with crt0.c's (see mem.S). */
#ifndef IHU_H264_STRING_H
#define IHU_H264_STRING_H
#include <stddef.h>
void *h264_memcpy(void *d, const void *s, size_t n);
void *h264_memset(void *d, int c, size_t n);
void *h264_memmove(void *d, const void *s, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
#define memcpy h264_memcpy
#define memset h264_memset
#define memmove h264_memmove
#endif
