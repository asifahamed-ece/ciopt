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
    xSemaphoreTakeRecursive(any, 0); // RULE isr_mutex // SUGGESTS binary semaphore
    xSemaphoreGive(lock); // RULE isr_mutex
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

// Handles kept in a struct
static struct device dev, other;
void init_members(struct device *d, struct device *ctx)
{
    dev.lock = xSemaphoreCreateMutexStatic(&buffer);
    d->guard = xSemaphoreCreateRecursiveMutexStatic(&buffer);
    ctx->mixed = xSemaphoreCreateMutex();
    dev.mixed = xSemaphoreCreateBinary();
    dev.shared = xSemaphoreCreateMutex();
    replace(&dev.shared);
}
void EXTI2_IRQHandler(void)
{
    struct device *d = get_device(), *ctx = d;
    xSemaphoreGiveFromISR(dev.lock, NULL); // RULE isr_mutex: EXTI2_IRQHandler -> xSemaphoreGiveFromISR
    xSemaphoreGiveFromISR(d->guard, NULL); // RULE isr_mutex
    xSemaphoreGiveFromISR(ctx->mixed, NULL);
    xSemaphoreGiveFromISR(dev.shared, NULL);
    xSemaphoreGiveFromISR(other.lock, NULL);
    xSemaphoreGiveFromISR(locks[0], NULL);
}
