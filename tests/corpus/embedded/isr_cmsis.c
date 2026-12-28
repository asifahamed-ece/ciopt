// CMSIS-RTOS2 allows some calls with a timeout of 0.
#define TIMEOUT 10
#define NO_WAIT 0U
#define PAUSE pdMS_TO_TICKS(5)
void TIM3_IRQHandler(void)
{
    osDelay(1); // RULE isr_unsafe_call
    osThreadYield(); // RULE isr_unsafe_call
    osTimerStart(t, 10); // RULE isr_unsafe_call
    osThreadFlagsWait(1, 0, 0); // RULE isr_unsafe_call
    osSemaphoreAcquire(s, osWaitForever); // RULE isr_unsafe_call
    osMessageQueueGet(q, &m, NULL, TIMEOUT); // RULE isr_unsafe_call
    osMessageQueuePut(q, &m, 0, portMAX_DELAY); // RULE isr_unsafe_call
    osMessageQueuePut(q, &m, 0, 0U);
    osMessageQueuePut(q, &m, 0, NO_WAIT);
    osMessageQueuePut(q, &m, 0, PAUSE); // RULE isr_unsafe_call
    osMessageQueuePut(q, &m, 0, timeout);
    osSemaphoreAcquire(s, (uint32_t)0);
    osThreadFlagsSet(t, 1);
    osSemaphoreRelease(s);
}
