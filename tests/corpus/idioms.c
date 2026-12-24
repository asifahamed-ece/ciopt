// EXPECT clear O(n) | after a C++ guard
// EXPECT boot O(1) | Linux and CMSIS annotations
// EXPECT c_only O(n) | the #else half of a C++ block
// PARSES
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { __IO unsigned SR; __I unsigned DR; } Port;
static void clear(int *a, int n) { for (int i = 0; i < n; i++) a[i] = 0; }
static int __init boot(void) { return 0; }
#if defined(__cplusplus)
class Unused { int x; };
#else
int c_only(int n) { int s = 0; while (n--) s++; return s; }
#endif
#ifdef __cplusplus
}
#endif
