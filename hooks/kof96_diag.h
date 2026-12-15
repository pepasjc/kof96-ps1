/* Breadcrumbs for the real-hardware freeze diagnostic (tools/build.py --diag, kof96_diag.c).
 * BC(id, arg): id high nibble = hook, low nibble = step inside it. No-op in release builds. */
#ifndef KOF96_DIAG_H
#define KOF96_DIAG_H
#include <stdint.h>
#ifdef KOF96_DIAG
extern volatile uint32_t g_bc, g_bc_arg;
extern void diag_install(void);
#define BC(id, arg) do { g_bc = (id); g_bc_arg = (uint32_t)(arg); } while (0)
#else
#define BC(id, arg) do { } while (0)
#endif
#endif
