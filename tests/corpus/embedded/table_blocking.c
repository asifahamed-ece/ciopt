// Every call that can wait in a critical section, with a wait and without.
void waits(void)
{
    taskENTER_CRITICAL();
    vTaskDelay(5); // RULE blocking_in_critical
    vTaskDelay(0);
    osDelay(5); // RULE blocking_in_critical
    osDelay(0);
    ulTaskNotifyTake(x, 5); // RULE blocking_in_critical
    ulTaskNotifyTake(5, 0);
    ulTaskNotifyTakeIndexed(x, x, 5); // RULE blocking_in_critical
    ulTaskNotifyTakeIndexed(5, 5, 0);
    xTaskNotifyWait(x, x, x, 5); // RULE blocking_in_critical
    xTaskNotifyWait(5, 5, 5, 0);
    xTaskNotifyWaitIndexed(x, x, x, x, 5); // RULE blocking_in_critical
    xTaskNotifyWaitIndexed(5, 5, 5, 5, 0);
    xEventGroupWaitBits(x, x, x, x, 5); // RULE blocking_in_critical
    xEventGroupWaitBits(5, 5, 5, 5, 0);
    xEventGroupSync(x, x, x, 5); // RULE blocking_in_critical
    xEventGroupSync(5, 5, 5, 0);
    xQueueSend(x, x, 5); // RULE blocking_in_critical
    xQueueSend(5, 5, 0);
    xQueueSendToBack(x, x, 5); // RULE blocking_in_critical
    xQueueSendToBack(5, 5, 0);
    xQueueSendToFront(x, x, 5); // RULE blocking_in_critical
    xQueueSendToFront(5, 5, 0);
    xQueueReceive(x, x, 5); // RULE blocking_in_critical
    xQueueReceive(5, 5, 0);
    xQueuePeek(x, x, 5); // RULE blocking_in_critical
    xQueuePeek(5, 5, 0);
    xQueueSelectFromSet(x, 5); // RULE blocking_in_critical
    xQueueSelectFromSet(5, 0);
    xSemaphoreTake(x, 5); // RULE blocking_in_critical
    xSemaphoreTake(5, 0);
    xSemaphoreTakeRecursive(x, 5); // RULE blocking_in_critical
    xSemaphoreTakeRecursive(5, 0);
    xTimerStart(x, 5); // RULE blocking_in_critical
    xTimerStart(5, 0);
    xStreamBufferSend(x, x, x, 5); // RULE blocking_in_critical
    xStreamBufferSend(5, 5, 5, 0);
    xStreamBufferReceive(x, x, x, 5); // RULE blocking_in_critical
    xStreamBufferReceive(5, 5, 5, 0);
    xMessageBufferSend(x, x, x, 5); // RULE blocking_in_critical
    xMessageBufferSend(5, 5, 5, 0);
    xMessageBufferReceive(x, x, x, 5); // RULE blocking_in_critical
    xMessageBufferReceive(5, 5, 5, 0);
    osSemaphoreAcquire(x, 5); // RULE blocking_in_critical
    osSemaphoreAcquire(5, 0);
    osMutexAcquire(x, 5); // RULE blocking_in_critical
    osMutexAcquire(5, 0);
    osMessageQueuePut(x, x, x, 5); // RULE blocking_in_critical
    osMessageQueuePut(5, 5, 5, 0);
    osMessageQueueGet(x, x, x, 5); // RULE blocking_in_critical
    osMessageQueueGet(5, 5, 5, 0);
    osEventFlagsWait(x, x, x, 5); // RULE blocking_in_critical
    osEventFlagsWait(5, 5, 5, 0);
    osThreadFlagsWait(x, x, 5); // RULE blocking_in_critical
    osThreadFlagsWait(5, 5, 0);
    vTaskDelayUntil(x, y); // RULE blocking_in_critical
    xTaskDelayUntil(x, y); // RULE blocking_in_critical
    osDelayUntil(x, y); // RULE blocking_in_critical
    taskEXIT_CRITICAL();
}
