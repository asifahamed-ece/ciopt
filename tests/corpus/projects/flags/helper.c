#include "flags.h"
bool by_helper;
static bool own;
void note_event(void) { by_helper = true; own = true; }
// main() calls this too, so it is not only an interrupt that writes the flag
void set_both(void) { both_flag = true; }
// The writer is reached from another file, the flag stays in this one
void wait_own(void)
{
    while (!own) { }                    // RULE missing_volatile
}
