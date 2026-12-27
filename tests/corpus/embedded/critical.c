// Waiting between taskENTER_CRITICAL and taskEXIT_CRITICAL.
#define NO_WAIT 0
#define WAIT 100
void direct(void)
{
    vTaskDelay(1);
    taskENTER_CRITICAL();
    vTaskDelay(1); // RULE blocking_in_critical
    if (x) { xQueueSend(q, &x, WAIT); } // RULE blocking_in_critical
    while (xQueueReceive(q, &x, portMAX_DELAY)) x++; // RULE blocking_in_critical
    xQueueSend(q, &x, 0);
    xQueueSend(q, &x, NO_WAIT);
    xSemaphoreTake(s, (TickType_t)0);
    xSemaphoreTake(s, pdMS_TO_TICKS(0));
    xSemaphoreGive(s);
    HAL_Delay(1);
    taskEXIT_CRITICAL();
    vTaskDelay(1);
}
void esp(void)
{
    portENTER_CRITICAL(&mux);
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY); // RULE blocking_in_critical
    portEXIT_CRITICAL(&mux);
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
}
void nested_exit(void)
{
    taskENTER_CRITICAL();
    if (x) { taskEXIT_CRITICAL(); vTaskDelay(1); return; }
    else { vTaskDelay(1); } // RULE blocking_in_critical
    vTaskDelay(1);
    taskEXIT_CRITICAL();
}
void loop_exit(void)
{
    taskENTER_CRITICAL();
    while (!ready) { taskEXIT_CRITICAL(); vTaskDelay(1); taskENTER_CRITICAL(); }
    taskEXIT_CRITICAL();
}
void each_pass(void)
{
    for (;;) { taskENTER_CRITICAL(); x++; taskEXIT_CRITICAL(); vTaskDelay(1); }
}
static void unlock(void) { taskEXIT_CRITICAL(); }
void by_helper(void) { taskENTER_CRITICAL(); x++; unlock(); vTaskDelay(1); }
void conditional(void) { if (x) { taskENTER_CRITICAL(); x++; } vTaskDelay(1); }
void branches(void)
{
#ifdef ESP_PLATFORM
    taskENTER_CRITICAL(&mux);
#else
    taskENTER_CRITICAL();
#endif
    x++;
#ifdef ESP_PLATFORM
    taskEXIT_CRITICAL(&mux);
#else
    taskEXIT_CRITICAL();
#endif
    vTaskDelay(1);
}
void jump(void)
{
    if (x) goto out;
    taskENTER_CRITICAL();
    x++;
out:
    vTaskDelay(1);
}
