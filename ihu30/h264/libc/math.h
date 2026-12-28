/* math.h for the freestanding build: no C library's maths. libavutil/libm.h gives the functions that the decoder needs (the ones it does not
 * have are its own static fallbacks, as HAVE_* are 0 in config.h) and calls these, so these are declared here. None is defined: a call that
 * is left in fails at link, and the decoder should make none. */
#ifndef IHU_H264_MATH_H
#define IHU_H264_MATH_H
double fabs(double x);
double floor(double x);
double ceil(double x);
double sqrt(double x);
double pow(double x, double y);
double exp(double x);
double log(double x);
double log10(double x);
double sin(double x);
double cos(double x);
double atan(double x);
double atan2(double y, double x);
double ldexp(double x, int e);
#endif
