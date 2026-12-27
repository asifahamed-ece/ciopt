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
void timeouts(TickType_t wait, int n)
{
    TickType_t w = 0;
    portENTER_CRITICAL();
    xQueueSend(q, &w, w);
    xQueueSend(q, &w, wait);
    xQueueSend(q, &w, EXTERNAL_NO_WAIT);
    xQueueSend(q, &w, n ? 0 : 0);
    xQueueSend(q, &w, pdMS_TO_TICKS(wait));
    vTaskDelay(0);
    vTaskDelay(wait);
    xQueueSend(q, &w, osWaitForever); // RULE blocking_in_critical
    xQueueSend(q, &w, pdMS_TO_TICKS(10)); // RULE blocking_in_critical
    vTaskDelay(10 / portTICK_PERIOD_MS); // RULE blocking_in_critical
    vTaskDelay((TickType_t)10 / portTICK_RATE_MS); // RULE blocking_in_critical
    if (0) vTaskDelay(1);
    if (1) count++; else vTaskDelay(1);
    if (FEATURE) vTaskDelay(1);
    while (0) vTaskDelay(1);
    0 && xQueueSend(q, &w, 5);
    1 || xQueueSend(q, &w, 5);
    n && xQueueSend(q, &w, 5); // RULE blocking_in_critical
    n ? vTaskDelay(1) : (void)0; // RULE blocking_in_critical
    portEXIT_CRITICAL();
}
// A helper that ends the section through other helpers, one of them recursive
static void again(int n);
static void end_all(int n) { again(n); }
static void again(int n) { if (n) end_all(n - 1); else unlock(); }
void by_helpers(void) { taskENTER_CRITICAL(); end_all(3); vTaskDelay(1); }
void by_unlock(void) { taskENTER_CRITICAL(); board_unlock(); vTaskDelay(1); }
void by_exit(void) { taskENTER_CRITICAL(); vPortExitCritical(); vTaskDelay(1); }
void by_leave(void) { taskENTER_CRITICAL(); LeaveSection(); vTaskDelay(1); }
void by_release(void) { taskENTER_CRITICAL(); irq->Release(irq); vTaskDelay(1); }
static void busy(int n) { if (n) busy(n - 1); }
void by_other(void) { taskENTER_CRITICAL(); busy(3); vTaskDelay(1); } // RULE blocking_in_critical
