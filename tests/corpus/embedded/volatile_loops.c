// Loops in which the variable is read again, or that need not read it again.
#define BARRIER() __asm volatile("" ::: "memory")
#define IDLE_HINT __WFI()
#define WAIT_FOR(x) while (!(x)) { }
#define SET_LATER() (in_macro = 1)
static bool flag;
static int left, length, position, in_macro;
static bool by_address, by_pointer;
static bool *pointer = &by_pointer;

void EXTI0_IRQHandler(void)
{
    flag = true;
    left--;
    length = 4;
    position = 1;
    by_address = by_pointer = in_macro = 1;
}

void calls(void)
{
    while (!flag) { __WFI(); }
    while (!flag) __WFI();
    while (!flag) { __NOP(); }
    while (!flag) { __DMB(); }
    while (!flag) { vTaskDelay(1); }
    while (!flag) { BARRIER(); }
    while (!flag) { IDLE_HINT; }
    while (!flag) { NOP; }
    while (!flag && !expired());
    for (; !flag; poll());
    while (!READ_ONCE(flag));
    while (!*(volatile bool *)&by_address);
    WAIT_FOR(flag);
}

void assembly(void)
{
    while (!flag) __asm volatile("wfi");
    while (!flag) { asm("nop"); }
    while (!flag) { __asm__ __volatile__("" ::: "memory"); }
    while (!flag) { __ASM volatile("nop"); }
    while (!flag) { if (GPIOA->IDR) { asm("nop"); } }
}

void writes(void)
{
    while (left) left--;
    while (left > 0) { left -= 2; }
    while (!flag) { flag = GPIOA->IDR & 1; }
    while (left--);
}

// The loop ends without the interrupt, and one read may be what is meant
void copies(char *to, const char *from)
{
    for (int i = 0; i < length; i++) to[i] = from[i];
    for (int i = 0; i < length; i++);
    for (int i = 0; flag && i < 10; i++) to[i] = 0;
    while (from[position] == ' ');
    while (flag) { to[0] = 1; break; }
    while (flag) { to[0] = 1; return; }
}

void others(bool flag)
{
    while (!flag);
}
void local(void)
{
    bool flag = false;
    while (!flag);
}
void excluded(void)
{
    bool *p = &by_address;
    while (!by_address);
    while (!by_pointer);
    while (!in_macro);
    while (1) { if (flag) break; }
    if (!flag) return;
}
