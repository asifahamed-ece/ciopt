// Plain variables that an interrupt writes and a loop waits for.
static bool done;
static uint8_t state = 0;
static unsigned long ticks;
static int pending = 1, other;
static BaseType_t woken;
static uint32_t countdown;
static float level;
static uint16_t received;
uint8_t global;
extern uint8_t elsewhere;
extern bool twice;
bool twice;

static void note_byte(void) { received++; }

void EXTI0_IRQHandler(void)
{
    done = true;
    state = (uint8_t)2;
    ticks += 1;
    pending = 0;
    woken = pdTRUE;
    if (countdown) --countdown;
    level = 1.0f;
    note_byte();
    global = elsewhere = twice = 1;
}

void wait_empty(void)
{
    done = false;
    while (!done);                                          // RULE missing_volatile
    while (!done) { }                                       // RULE missing_volatile
    while (!done) { ; }                                     // RULE missing_volatile
    while (!done) continue;                                 // RULE missing_volatile
    for (; !done; ) { }                                     // RULE missing_volatile
    do { } while (!done);                                   // RULE missing_volatile
    // The body does not touch the variable
    while (state != 2) { GPIOA->ODR ^= 1; }                 // RULE missing_volatile
    while (ticks < 100) other++;                            // RULE missing_volatile
    while (pending == 1 && USART1->CR1);                    // RULE missing_volatile
    while (woken == pdFALSE);                               // RULE missing_volatile
    while (countdown);                                      // RULE missing_volatile
    while (level < 0.5f);                                   // RULE missing_volatile
    while ((received & 0xff) != 4);                         // RULE missing_volatile
    // Other files may use these, but not while the loop runs
    while (!global);                                        // RULE missing_volatile
    while (!elsewhere);                                     // RULE missing_volatile
    while (!twice);                                         // RULE missing_volatile
}

// A limit does not help: the wait always lasts until the limit
void wait_limited(void)
{
    int n = 0;
    while (!done) { if (++n > 1000) break; }                // RULE missing_volatile
    for (n = 0; !done && n < 1000; n++);                    // RULE missing_volatile
    while (1) {
        while (!done);                                      // RULE missing_volatile
        done = false;
        work();
    }
}
