// Which of two definitions is built is not known.
static int ready, sent;
#if USE_DMA
void DMA1_Stream0_IRQHandler(void) { ready = 1; }
#else
void DMA1_Stream0_IRQHandler(void) { clear(); }
#endif
void USART1_IRQHandler(void) { sent = 1; }
#if USE_DMA
void wait_sent(void) { while (!sent); }
#else
void wait_sent(void) { sent = 1; }
#endif
void wait_ready(void) { while (!ready); }
