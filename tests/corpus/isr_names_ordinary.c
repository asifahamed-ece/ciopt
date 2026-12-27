// The names of interrupt notations used for something else.
// EXPECT __irq O(n) | a function called __irq
// EXPECT f O(n) | a call and variables
// EXPECT ISR O(n) | a function called ISR
// PARSES
void __irq(int n) { for (int i = 0; i < n; i++) ; }
void __interrupt(int n);
int f(int __interrupt, int SIGNAL)
{
    int s = 0;
    for (int i = 0; i < __interrupt; i++) s += SIGNAL;
    __irq(4);
    return s ? __interrupt : SIGNAL;
}
void ISR(int n) { for (int i = 0; i < n; i++) ; }
