// Debug hooks. In a normal build every log call compiles away, but its arguments are still type-checked.
#ifndef DSTV_DBG_H
#define DSTV_DBG_H
#ifdef DSTV_DEBUG
#include "dsidbg.h"
#define keepalive() dsidbg_frame()   // the debug agent's watchdog must see the main loop alive during long waits
#else
#include <stdio.h>
#define dsidbg_log(...) do { if (0) printf(__VA_ARGS__); } while (0)
#define keepalive() ((void)0)
#endif
#endif
