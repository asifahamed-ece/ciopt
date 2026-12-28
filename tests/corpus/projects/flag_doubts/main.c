// Something in another file makes each of these uncertain.
extern bool defined_twice, not_defined, taken, in_macro, renamed, by_callback;
int main(void)
{
    while (!defined_twice) { }
    while (!not_defined) { }
    while (!taken) { }
    while (!in_macro) { }
    while (!renamed) { }
    while (!by_callback) { }
    while (!asked) { }
    while (!said_volatile) { }
}
// This also runs in an interrupt
void wait_in_interrupt(void) { while (!plain) { } }
