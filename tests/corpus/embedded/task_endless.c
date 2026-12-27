// Task functions that never come back.
static void loops(void *arg) { init(); for (;;) { switch (x) { default: break; } } }
static void loops_true(void *arg) { while (pdTRUE) { if (x) continue; } }
static void loops_do(void *arg) { do { x++; } while (1); }
static void deletes(void *arg) { work(); vTaskDelete(NULL); }
static void deletes_early(void *arg)
{
    if (!arg) { vTaskDelete(NULL); return; }
    while (1) { if (stop) { vTaskDelete(self); break; } }
}
static void breaks_then_deletes(void *arg) { while (1) { if (stop) break; } vTaskDelete(NULL); }
static void again(void *arg)
{
again:
    x++;
    goto again;
}
static void forever(void);
static void finish(void) { cleanup(); vTaskDelete(NULL); }
static void by_helper(void *arg) { if (arg) forever(); finish(); }
static void forever(void) { for (;;) x++; }
static void recursive(void *arg) { x++; recursive(arg); }
static void macro(void *arg) { x++; TASK_EXIT(); }
static void elsewhere(void *arg) { app_main_loop(); }
static void configured(void *arg)
{
#if ONCE
    vTaskDelete(NULL);
#else
    for (;;) x++;
#endif
}
static void one_branch(void *arg)
{
#if RTOS
    vTaskDelete(NULL);
#endif
}
static void waits(void *arg) { while (xQueueReceive(q, &x, portMAX_DELAY) == pdTRUE) x++; }
static void waits_cmsis(void *arg) { while (osMessageQueueGet(q, &x, 0, osWaitForever) == osOK) x++; }
static void constant(void *arg) { bool run = true; while (run) x++; }
static void restarts(void *arg) { work(); esp_restart(); }
void start(void)
{
    xTaskCreate(loops, "a", 128, NULL, 1, NULL);
    xTaskCreate(loops_true, "a", 128, NULL, 1, NULL);
    xTaskCreate(loops_do, "a", 128, NULL, 1, NULL);
    xTaskCreate(deletes, "a", 128, NULL, 1, NULL);
    xTaskCreate(deletes_early, "a", 128, NULL, 1, NULL);
    xTaskCreate(breaks_then_deletes, "a", 128, NULL, 1, NULL);
    xTaskCreate(again, "a", 128, NULL, 1, NULL);
    xTaskCreate(by_helper, "a", 128, NULL, 1, NULL);
    xTaskCreate(recursive, "a", 128, NULL, 1, NULL);
    xTaskCreate(macro, "a", 128, NULL, 1, NULL);
    xTaskCreate(elsewhere, "a", 128, NULL, 1, NULL);
    xTaskCreate(configured, "a", 128, NULL, 1, NULL);
    xTaskCreate(one_branch, "a", 128, NULL, 1, NULL);
    xTaskCreate(waits, "a", 128, NULL, 1, NULL);
    xTaskCreate(waits_cmsis, "a", 128, NULL, 1, NULL);
    xTaskCreate(constant, "a", 128, NULL, 1, NULL);
    xTaskCreate(restarts, "a", 128, NULL, 1, NULL);
    xTaskCreate(external, "a", 128, NULL, 1, NULL);
}
