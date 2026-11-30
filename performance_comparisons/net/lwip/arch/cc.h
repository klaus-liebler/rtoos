/* SPDX-License-Identifier: MIT
 * lwIP compiler/platform glue of the comparison: GCC, little endian, no printf. */
#ifndef LWIP_ARCH_CC_H
#define LWIP_ARCH_CC_H

#include <stdint.h>
#include <stdlib.h>

#define LWIP_PLATFORM_DIAG(x)   do {} while (0)
#ifdef __cplusplus
extern "C"
#endif
void perfcmp_lwip_assert(const char* msg);
#define LWIP_PLATFORM_ASSERT(x) perfcmp_lwip_assert(x)
#define LWIP_NO_STDINT_H        0
#define LWIP_NO_INTTYPES_H      1
#define X8_F  "02x"
#define U16_F "u"
#define S16_F "d"
#define X16_F "x"
#define U32_F "lu"
#define S32_F "ld"
#define X32_F "lx"
#define SZT_F "u"
#define LWIP_ERRNO_STDINCLUDE   1

#endif
