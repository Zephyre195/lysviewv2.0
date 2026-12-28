/* config.h - what configure writes, for the H.264 decoder alone: no hwaccel, no error concealment, no unaligned loads, no SETEND
 * and no MOVW/MOVT relocations. The target decides the rest: NEON and ARMv5TE/ARMv6 on ARM, plain C everywhere else (the tests on a PC). */
#ifndef FFMPEG_CONFIG_H
#define FFMPEG_CONFIG_H
#define FFMPEG_CONFIGURATION "H.264 decoder only, for Lysview"
#define FFMPEG_LICENSE "LGPL version 2.1 or later"
#define CONFIG_THIS_YEAR 2026
#define EXTERN_PREFIX ""                     /* Windows CE and ELF: no underscore in front of a C name */
#define EXTERN_ASM
#define BUILDSUF ""
#define SLIBSUF ""
#define SWS_MAX_FILTER_SIZE 256
#define HAVE_FAST_UNALIGNED 0
#define HAVE_SETEND 0
#define HAVE_INLINE_ASM 1
#define HAVE_THREADS 1                       /* frame threading is in h264.c: the decoder's update_thread_context is used */
#define HAVE_PTHREADS 1                      /* for the lock around the pools; on the unit it is libc/pthread.h's */
#define HAVE_W32THREADS 0
#define HAVE_OS2THREADS 0
#define HAVE_AS_ARCH_DIRECTIVE 0
#define HAVE_FAST_64BIT 0
#define HAVE_ALIGNED_STACK 0
#define HAVE_SIMD_ALIGN_16 0
#define HAVE_SIMD_ALIGN_32 0
#define HAVE_SIMD_ALIGN_64 0
#define CONFIG_SMALL 1
#define CONFIG_SAFE_BITSTREAM_READER 1
#define CONFIG_ERROR_RESILIENCE 0
#define CONFIG_GRAY 0
#define CONFIG_PIC 1
#if defined(__thumb__)
#define CONFIG_THUMB 1
#else
#define CONFIG_THUMB 0
#endif
#if defined(__arm__)
#define ARCH_ARM 1
#define HAVE_ARMV5TE 1
#define HAVE_ARMV6 1
#define HAVE_ARMV6T2 0                       /* no MOVW/MOVT relocations: the unit's loader has only HIGHLOW */
#define HAVE_ARMV5TE_EXTERNAL 1
#define HAVE_ARMV6_EXTERNAL 1
#define HAVE_ARMV5TE_INLINE 1
#define HAVE_ARMV6_INLINE 1
#define HAVE_FAST_CLZ 1
#if defined(__ARM_NEON)
#define HAVE_NEON 1
#define HAVE_NEON_EXTERNAL 1
#define HAVE_NEON_INLINE 1
#define HAVE_INTRINSICS_NEON 1
#endif
#endif
#if ARCH_ARM && !defined(__ASSEMBLER__)
#include "cabac_arm.h"
#endif
#endif /* FFMPEG_CONFIG_H */
