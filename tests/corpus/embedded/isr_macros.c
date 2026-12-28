// A macro of this file is judged by what it expands to, not by its name.
#define LOG(...) printf(__VA_ARGS__)
#define LOGF(format, ...) printf("[isr] " format "\n", ##__VA_ARGS__)
#define TRACE(...) LOG(__VA_ARGS__)
#define SEND(x) (void)xQueueSend(q, &(x), 0);
#define my_give xSemaphoreGive
#define PAUSE vTaskDelay(1)
#define ACQUIRE() osSemaphoreAcquire(s, osWaitForever)
#define ACQUIRE_IF(t) osSemaphoreAcquire(s, t)
#define TRY_ACQUIRE() osSemaphoreAcquire(s, 0)
#define STORE(x) store_byte(x)
// Nothing is known about these
#define printf(...)
#define puts(text) do { my_puts(text); } while (0)
#define HAL_Delay my_delay
#define malloc(n) pool_get(n)
#define free(p) ((p) = 0)
#define LOOP_A() LOOP_B()
#define LOOP_B() LOOP_A()
#define osDelay(n) osDelay(n)
#define BOTH(x) do { xQueueSend(q, x, 0); vTaskDelay(1); } while (0)
#define PASTE(a) vTask##a(1)

static void store_byte(char c) { vTaskDelay(1); } // RULE isr_unsafe_call: EXTI1_IRQHandler -> store_byte -> vTaskDelay
void EXTI0_IRQHandler(void)
{
    printf("a"); puts("a"); HAL_Delay(1); free(malloc(1)); LOOP_A(); osDelay(1);
    BOTH(1); PASTE(Delay); TRACE("a"); LOG("a"); LOGF("a");
}
void EXTI1_IRQHandler(void)
{
    SEND(x); // RULE isr_unsafe_call: EXTI1_IRQHandler -> SEND // SUGGESTS Use xQueueSendFromISR()
    my_give(s); // RULE isr_unsafe_call: EXTI1_IRQHandler -> my_give
    PAUSE; // RULE isr_unsafe_call: EXTI1_IRQHandler -> PAUSE
    ACQUIRE(); // RULE isr_unsafe_call
    ACQUIRE_IF(10);
    TRY_ACQUIRE();
    STORE('a');
}
