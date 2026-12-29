/* Lysview Dual D01 - validate the two interleaved NV12 planes before copying.
 * GPL-2.0. All offsets are in bytes. The target has 32-bit unsigned ints. */
#pragma once
static int frame_bounds(unsigned stride, unsigned rows, unsigned x, unsigned y,
                        unsigned w, unsigned h, unsigned offset, unsigned filled, unsigned room)
{
    if (!w || !h || !stride || !rows || ((x|y|w|h) & 1u)) return 0;
    if (x > stride || w > stride-x || y > rows || h > rows-y) return 0;
    if (offset > room || filled > room-offset || !filled) return 0;
    /* Bound each product before multiplication, including the cropped UV origin. */
    if (rows > filled/stride) return 0;
    unsigned tail = filled - rows*stride;
    if (tail < x+w) return 0;
    return (y+h)/2-1 <= (tail-x-w)/stride;
}
