#include "flags.h"
int in_header;
int ticks = 0;
volatile bool good_flag;
bool task_flag;
bool both_flag;
void EXTI0_IRQHandler(void)
{
    rx_done = true;
    in_header++;
    good_flag = true;
    local_flag = true;
    note_event();
    set_both();
}
void SysTick_Handler(void) { ticks++; }
void not_an_interrupt(void) { task_flag = true; }
