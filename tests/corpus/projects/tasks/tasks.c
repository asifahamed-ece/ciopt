void blink_task(void *arg)
{
    for (int i = 0; i < 10; i++) vTaskDelay(100);
}   // RULE task_returns
void sensor_task(void *arg)
{
    if (!sensor_init()) return;     // RULE task_returns
    for (;;) vTaskDelay(10);
}
void good_task(void *arg) { for (;;) vTaskDelay(10); }
void deleted_task(void *arg) { value = 1; vTaskDelete(NULL); }
void calls_forever(void *arg)
{
    prepare();
    serve();
    value = 2;
}
static void local_helper(void) { serve(); }
void helper_forever(void *arg)
{
    local_helper();
    value = 3;
}
// serve() is only called on one of the ways
void early_exit(void *arg)
{
    if (value) serve();
    value = 4;
}   // RULE task_returns
void not_a_task(void *arg) { value = 5; }
