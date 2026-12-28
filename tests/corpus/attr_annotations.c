// EXPECT a O(1) | IAR
// EXPECT b O(1) | Teensy
// EXPECT c O(1) | ESP
// EXPECT d O(n) | ESP, bound is a variable
// PARSES
__ramfunc void a(void) { }
FASTRUN static void b(void) { }
void RTC_IRAM_ATTR c(void) { }
EXT_RAM_ATTR static int big[1000];
RTC_DATA_ATTR int boots = 0;
static RTC_NOINIT_ATTR int kept;
NOINIT_ATTR static int raw;
DMA_ATTR static char tx[64];
WORD_ALIGNED_ATTR DMA_ATTR char rx[64];
int IRAM_ATTR d(int n) { int s = boots; for (int i = 0; i < n; i++) s += tx[i]; return s; }
