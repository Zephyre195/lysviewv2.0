/* port.h - what the decoder's files call from the C library without including the header for it. The device build includes this in
 * every file (build.py, program30). Only C declarations: arm.S includes it too, so it is hidden from the assembler. */
#ifndef __ASSEMBLER__
#ifndef IHU_H264_PORT_H
#define IHU_H264_PORT_H
#include <stdio.h>
void abort(void) __attribute__((noreturn));
#endif
#endif
