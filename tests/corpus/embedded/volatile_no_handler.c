static int ready;
static void on_soft_timer(void *arg) { ready = 1; }
void IRAM_ATTR fast(void) { ready = 1; }
void wait_ready(void) { while (!ready); }
