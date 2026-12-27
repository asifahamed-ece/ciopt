// The loops wait here; interrupts in other files write the flags.
#include "flags.h"
bool rx_done;
static bool local_flag;
extern int ticks;
int main(void)
{
    while (!rx_done) { }                // RULE missing_volatile
    while (in_header == 0);             // RULE missing_volatile
    while (ticks < 100 && !stop) ;      // RULE missing_volatile
    while (!by_helper) { }              // RULE missing_volatile
    while (!good_flag) { }
    while (!local_flag) { }
    while (!task_flag) { }
    while (!both_flag) { }
    while (!struct_flag) { }
    while (!rx_done) { vTaskDelay(1); }
    for (;;) { set_both(); }
}
