bool defined_twice, taken, in_macro, renamed, by_callback, asked, plain;
bool said_volatile;
void EXTI0_IRQHandler(void)
{
    defined_twice = true;
    not_defined = true;
    taken = true;
    in_macro = true;
    renamed = true;
    said_volatile = true;
    plain = true;
    on_event();
    ask_first();
    wait_in_interrupt();
}
