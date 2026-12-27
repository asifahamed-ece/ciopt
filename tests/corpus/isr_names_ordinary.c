// The names of interrupt notations used for something else.
// EXPECT __irq O(n) | a function called __irq
// EXPECT f O(n) | a call and variables
// EXPECT ISR O(n) | a function called ISR
// EXPECT product O(n) | a call in a product
// EXPECT FASTRUN O(n) | a function called FASTRUN
// EXPECT state O(n) | an enumerator called NOINIT_ATTR
// PARSES
void __irq(int n) { for (int i = 0; i < n; i++) ; }
int __interrupt(int n) { int s = 0; for (int i = 0; i < n; i++) s++; return s; }
int f(int __interrupt, int SIGNAL)
{
    int s = 0;
    for (int i = 0; i < __interrupt; i++) s += SIGNAL;
    __irq(4);
    return s ? __interrupt : SIGNAL;
}
void ISR(int n) { for (int i = 0; i < n; i++) ; }
int product(int n) { return __interrupt(n) * abs(1); }
static void FASTRUN(int n) { for (int i = 0; i < n; i++) ; }
enum mode { SLOW, NOINIT_ATTR };
int state(enum mode m, int n)
{
    switch (m) {
        case SLOW: return 0;
        case NOINIT_ATTR: for (int i = 0; i < n; i++) m++; return m;
    }
    return 1;
}
