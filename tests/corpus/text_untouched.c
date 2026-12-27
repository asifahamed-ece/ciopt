// Annotations in comments, strings and macros are text.
// EXPECT f O(n) | n is a parameter
// EXPECT g O(1) | the macro is still a constant
// PARSES
#define LONG_MACRO(x) \
    __IO int x; \
    ISR(x, y) { "
#define SIZE 8 /* __irq " */
/* ISR(A_vect, ISR_NOBLOCK) { " and don't */
int f(int n) { int s = 0; for (int i = 0; i < n; i++) s += "__IO // /* \" __irq"[0]; return s; }
int g(void) { int s = 0; for (int i = 0; i < SIZE; i++) s += '"'; return s; } // __IO \
   ISR(B_vect, x) {
