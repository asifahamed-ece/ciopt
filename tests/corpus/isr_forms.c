// Interrupt handlers in the notations of the common compilers.
// EXPECT TIMER1_COMPA_vect O(1) | plain AVR handler
// EXPECT TIMER2_OVF_vect O(1) | the options are not part of the name
// EXPECT USART_RX_vect O(1) | several options over several lines
// EXPECT INT0_vect O(1) | old AVR spelling
// EXPECT uart_isr O(n) | attribute before the name
// EXPECT dma_isr O(1) | attribute first
// EXPECT fiq_isr O(1) | attribute after the parameters
// EXPECT adc_isr O(1) | __irq
// EXPECT port_isr O(1) | __interrupt
// EXPECT pic_isr O(1) | __interrupt()
// EXPECT pic_high_isr O(1) | __interrupt(priority)
// EXPECT barrier O(1) | CMSIS spelling of asm
// PARSES
volatile int ticks;
int len;
ISR(TIMER1_COMPA_vect) { ticks++; }
ISR(TIMER2_OVF_vect, ISR_NOBLOCK) { ticks++; }
ISR(USART_RX_vect, /* let others in */ ISR_NOBLOCK,
    ISR_NAKED)
{
    ticks++;
}
SIGNAL(INT0_vect) { ticks++; }
void __attribute__((interrupt)) uart_isr(void) { for (int i = 0; i < len; i++) ticks++; }
__attribute__((used, interrupt("IRQ"))) void dma_isr(void) { ticks++; }
void fiq_isr(void) __attribute__((interrupt("FIQ")));
void fiq_isr(void) { ticks++; }
__irq void adc_isr(void) { ticks++; }
__interrupt void port_isr(void) { ticks++; }
void __interrupt() pic_isr(void) { ticks++; }
void __interrupt(high_priority) pic_high_isr(void) { ticks++; }
void barrier(void) { __ASM volatile ("dsb 0xF" ::: "memory"); __ASM("nop"); }
