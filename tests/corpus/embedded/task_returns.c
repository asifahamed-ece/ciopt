// Task functions whose end can be reached.
static void falls_off(void *arg)
{
    vTaskDelay(1);
} // RULE task_returns
static void returns_early(void *arg)
{
    if (!arg) return; // RULE task_returns
    for (;;) vTaskDelay(1);
}
static void returns_from_loop(void *arg)
{
    while (1) {
        if (stop) {
            return; // RULE task_returns
        }
    }
}
static void breaks(void *arg)
{
    while (1) { switch (x) { case 1: break; } if (stop) break; }
    vQueueDelete(q);
} // RULE task_returns
static void condition(void *arg)
{
    while (running) vTaskDelay(1);
} // RULE task_returns
static void jumps(void *arg)
{
    for (;;) { if (stop) goto out; }
out:
    ESP_LOGI(TAG, "done");
} // RULE task_returns
static void helper_returns(void *arg)
{
    init();
} // RULE task_returns
static void init(void) { x = 1; }
static void not_a_task(void *arg) { x = 1; }
void start(void)
{
    xTaskCreate(falls_off, "a", 128, NULL, 1, NULL);
    xTaskCreateStatic(&returns_early, "b", 128, NULL, 1, stack, &tcb);
    xTaskCreatePinnedToCore((TaskFunction_t)returns_from_loop, "c", 128, NULL, 1, NULL, 0);
    xTaskCreateStaticPinnedToCore(breaks, "d", 128, NULL, 1, stack, &tcb, 0);
    xTaskCreate(condition, "e", 128, NULL, 1, NULL);
    xTaskCreate(jumps, "f", 128, NULL, 1, NULL);
    xTaskCreate(helper_returns, "g", 128, not_a_task, 1, NULL);
}
void make(TaskFunction_t not_a_task) { xTaskCreate(not_a_task, "h", 128, NULL, 1, NULL); }
