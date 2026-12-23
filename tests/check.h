// Minimal test helpers (no dependencies).
#ifndef CHECK_H
#define CHECK_H
#include <stdio.h>
#include <string.h>
static int g_fail, g_run;
#define CHECK(cond) do { g_run++; if (!(cond)) { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_INT(a, b) do { long _a = (long)(a), _b = (long)(b); g_run++; if (_a != _b) { g_fail++; printf("  FAIL %s:%d: %s == %ld, expected %ld\n", __FILE__, __LINE__, #a, _a, _b); } } while (0)
#define CHECK_STR(a, b) do { g_run++; if (strcmp((const char *)(a), (const char *)(b)) != 0) { g_fail++; printf("  FAIL %s:%d: %s mismatch\n", __FILE__, __LINE__, #a); } } while (0)
#define DONE(name) do { printf("%s: %d checks, %d failed\n", name, g_run, g_fail); return g_fail ? 1 : 0; } while (0)
#endif
