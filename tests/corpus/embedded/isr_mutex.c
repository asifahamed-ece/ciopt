// A mutex belongs to a task.
static SemaphoreHandle_t lock = NULL, bus, both, passed, binary;
void init(void)
{
    lock = xSemaphoreCreateMutex();
    if ((bus = xSemaphoreCreateRecursiveMutex()) == NULL) return;
    both = xSemaphoreCreateMutex();
    both = xSemaphoreCreateBinary();
    passed = xSemaphoreCreateMutex();
    replace(&passed);
    binary = xSemaphoreCreateBinary();
}
void EXTI0_IRQHandler(void)
{
    xSemaphoreTake(lock, 0); // RULE isr_mutex: EXTI0_IRQHandler -> xSemaphoreTake
    xSemaphoreGiveFromISR(lock, NULL); // RULE isr_mutex
    xSemaphoreTakeFromISR(bus, NULL); // RULE isr_mutex
    xSemaphoreGiveRecursive(any); // RULE isr_mutex
    osMutexAcquire(m, 0); // RULE isr_mutex
    osMutexRelease(m); // RULE isr_mutex
    xSemaphoreGive(binary); // RULE isr_unsafe_call
    xSemaphoreGiveFromISR(binary, NULL);
    xSemaphoreGiveFromISR(both, NULL);
    xSemaphoreGiveFromISR(passed, NULL);
    xSemaphoreGiveFromISR(unknown, NULL);
}
static void give(SemaphoreHandle_t lock) { xSemaphoreGiveFromISR(lock, NULL); }
void EXTI1_IRQHandler(void) { give(binary); }
void task(void *arg) { for (;;) { xSemaphoreTake(lock, portMAX_DELAY); xSemaphoreGive(lock); } }
