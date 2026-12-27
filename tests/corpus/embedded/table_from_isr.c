// Every FreeRTOS call with a FromISR version, and the version to use.
void EXTI0_IRQHandler(void)
{
    xQueueSend(h); // RULE isr_unsafe_call // SUGGESTS Use xQueueSendFromISR() instead.
    xQueueSendToBack(h); // RULE isr_unsafe_call // SUGGESTS Use xQueueSendToBackFromISR() instead.
    xQueueSendToFront(h); // RULE isr_unsafe_call // SUGGESTS Use xQueueSendToFrontFromISR() instead.
    xQueueOverwrite(h); // RULE isr_unsafe_call // SUGGESTS Use xQueueOverwriteFromISR() instead.
    xQueueReceive(h); // RULE isr_unsafe_call // SUGGESTS Use xQueueReceiveFromISR() instead.
    xQueuePeek(h); // RULE isr_unsafe_call // SUGGESTS Use xQueuePeekFromISR() instead.
    xQueueSelectFromSet(h); // RULE isr_unsafe_call // SUGGESTS Use xQueueSelectFromSetFromISR() instead.
    uxQueueMessagesWaiting(h); // RULE isr_unsafe_call // SUGGESTS Use uxQueueMessagesWaitingFromISR() instead.
    xSemaphoreGive(h); // RULE isr_unsafe_call // SUGGESTS Use xSemaphoreGiveFromISR() instead.
    xSemaphoreTake(h); // RULE isr_unsafe_call // SUGGESTS Use xSemaphoreTakeFromISR() instead.
    uxSemaphoreGetCount(h); // RULE isr_unsafe_call // SUGGESTS Use uxSemaphoreGetCountFromISR() instead.
    xTaskNotify(h); // RULE isr_unsafe_call // SUGGESTS Use xTaskNotifyFromISR() instead.
    xTaskNotifyIndexed(h); // RULE isr_unsafe_call // SUGGESTS Use xTaskNotifyIndexedFromISR() instead.
    xTaskNotifyGive(h); // RULE isr_unsafe_call // SUGGESTS Use vTaskNotifyGiveFromISR() instead.
    xTaskNotifyGiveIndexed(h); // RULE isr_unsafe_call // SUGGESTS Use vTaskNotifyGiveIndexedFromISR() instead.
    xTaskNotifyAndQuery(h); // RULE isr_unsafe_call // SUGGESTS Use xTaskNotifyAndQueryFromISR() instead.
    xTaskNotifyAndQueryIndexed(h); // RULE isr_unsafe_call // SUGGESTS Use xTaskNotifyAndQueryIndexedFromISR() instead.
    xEventGroupSetBits(h); // RULE isr_unsafe_call // SUGGESTS Use xEventGroupSetBitsFromISR() instead.
    xEventGroupClearBits(h); // RULE isr_unsafe_call // SUGGESTS Use xEventGroupClearBitsFromISR() instead.
    xEventGroupGetBits(h); // RULE isr_unsafe_call // SUGGESTS Use xEventGroupGetBitsFromISR() instead.
    xTimerStart(h); // RULE isr_unsafe_call // SUGGESTS Use xTimerStartFromISR() instead.
    xTimerStop(h); // RULE isr_unsafe_call // SUGGESTS Use xTimerStopFromISR() instead.
    xTimerReset(h); // RULE isr_unsafe_call // SUGGESTS Use xTimerResetFromISR() instead.
    xTimerChangePeriod(h); // RULE isr_unsafe_call // SUGGESTS Use xTimerChangePeriodFromISR() instead.
    xTimerPendFunctionCall(h); // RULE isr_unsafe_call // SUGGESTS Use xTimerPendFunctionCallFromISR() instead.
    xStreamBufferSend(h); // RULE isr_unsafe_call // SUGGESTS Use xStreamBufferSendFromISR() instead.
    xStreamBufferReceive(h); // RULE isr_unsafe_call // SUGGESTS Use xStreamBufferReceiveFromISR() instead.
    xMessageBufferSend(h); // RULE isr_unsafe_call // SUGGESTS Use xMessageBufferSendFromISR() instead.
    xMessageBufferReceive(h); // RULE isr_unsafe_call // SUGGESTS Use xMessageBufferReceiveFromISR() instead.
    vTaskResume(h); // RULE isr_unsafe_call // SUGGESTS Use xTaskResumeFromISR() instead.
}
