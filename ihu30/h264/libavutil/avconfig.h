/* avconfig.h - what configure writes: a little-endian machine, and no unaligned loads (the unit's Cortex-A9 traps on them here) */
#ifndef AVUTIL_AVCONFIG_H
#define AVUTIL_AVCONFIG_H
#define AV_HAVE_BIGENDIAN 0
#define AV_HAVE_FAST_UNALIGNED 0
#endif /* AVUTIL_AVCONFIG_H */
