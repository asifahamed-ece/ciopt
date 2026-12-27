// Variables that are volatile, may be, or are not plain numbers.
typedef volatile uint8_t vu8;
struct state { int ready; };
static volatile bool a1;
static bool volatile a2;
static __IO uint32_t a3;
volatile static int a4;
static unsigned volatile int a5;
static _Atomic int a6;
static _Atomic(int) a7;
static atomic_bool a8;
static atomic_int a9;
static vu8 b1;
static sig_atomic_t b2;
static my_flag_t b3;
static struct state b4;
static uint8_t b5[4];
static uint8_t *b6;
static uint8_t *volatile b7;
static enum { IDLE, BUSY } b8;
static VOLATILE uint8_t b9;
extern volatile int c1;
int c1;
int c2;
volatile int c2;
#if FAST
static int c3;
#else
static volatile int c3;
#endif

void EXTI0_IRQHandler(void)
{
    a1 = a2 = 1; a3 = 1; a4 = 1; a5 = 1; a6 = 1; a7 = 1; a8 = 1; a9 = 1;
    b1 = 1; b2 = 1; b3 = 1; b4.ready = 1; b5[0] = 1; b6 = p; b7 = p; b8 = BUSY; b9 = 1;
    c1 = 1; c2 = 1; c3 = 1;
}

void waits(void)
{
    while (!a1); while (!a2); while (!a3); while (!a4); while (!a5);
    while (!a6); while (!a7); while (!a8); while (!a9);
    while (!b1); while (!b2); while (!b3); while (!b4.ready); while (!b5[0]);
    while (!b6); while (!b7); while (!b8); while (!b9);
    while (!c1); while (!c2); while (!c3);
}
