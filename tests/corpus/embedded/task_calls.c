// Every call that may not come back, seen where it matters: inside an if, and
// between ordinary statements.
static void nested0(void *arg) { if (x) { vTaskDelete(self); y++; return; } for (;;) x++; }
static void nested1(void *arg) { if (x) { osThreadExit(); y++; return; } for (;;) x++; }
static void nested2(void *arg) { if (x) { osThreadTerminate(x); y++; return; } for (;;) x++; }
static void nested3(void *arg) { if (x) { pthread_exit(0); y++; return; } for (;;) x++; }
static void nested4(void *arg) { if (x) { exit(0); y++; return; } for (;;) x++; }
static void nested5(void *arg) { if (x) { _exit(0); y++; return; } for (;;) x++; }
static void nested6(void *arg) { if (x) { _Exit(0); y++; return; } for (;;) x++; }
static void nested7(void *arg) { if (x) { abort(); y++; return; } for (;;) x++; }
static void nested8(void *arg) { if (x) { quick_exit(0); y++; return; } for (;;) x++; }
static void nested9(void *arg) { if (x) { longjmp(b, 1); y++; return; } for (;;) x++; }
static void nested10(void *arg) { if (x) { NVIC_SystemReset(); y++; return; } for (;;) x++; }
static void nested11(void *arg) { if (x) { HAL_NVIC_SystemReset(); y++; return; } for (;;) x++; }
static void nested12(void *arg) { if (x) { Error_Handler(); y++; return; } for (;;) x++; }
static void nested13(void *arg) { if (x) { esp_restart(); y++; return; } for (;;) x++; }
static void nested14(void *arg) { if (x) { esp_system_abort(x); y++; return; } for (;;) x++; }
static void nested15(void *arg) { if (x) { esp_deep_sleep(1); y++; return; } for (;;) x++; }
static void nested16(void *arg) { if (x) { esp_deep_sleep_start(); y++; return; } for (;;) x++; }
static void nested17(void *arg) { if (x) { __builtin_unreachable(); y++; return; } for (;;) x++; }
static void nested18(void *arg) { if (x) { vTaskSuspend(NULL); y++; return; } for (;;) x++; }
static void nested19(void *arg) { if (x) { configASSERT(0); y++; return; } for (;;) x++; }
static void nested20(void *arg) { if (x) { assert(0); y++; return; } for (;;) x++; }
static void nested21(void *arg) { if (x) { assert(pdFALSE); y++; return; } for (;;) x++; }
static void nested22(void *arg) { if (x) { ops->run(arg); return; } for (;;) x++; }
static void nested23(void *arg) { if (x) { TASK_END(); return; } for (;;) x++; }
static void nested24(void *arg) { if (x) { app_loop(); return; } for (;;) x++; }
static void nested25(void *arg) { if (x) { spin_forever(); return; } for (;;) x++; }
static void nested26(void *arg) { if (x) { app_exit(); return; } for (;;) x++; }
static void nested27(void *arg) { if (x) { do_restart(); return; } for (;;) x++; }
static void nested28(void *arg) { if (x) { do_reboot(); return; } for (;;) x++; }
static void nested29(void *arg) { if (x) { do_panic(); return; } for (;;) x++; }
static void nested30(void *arg) { if (x) { do_abort(); return; } for (;;) x++; }
static void nested31(void *arg) { if (x) { lv_run(); return; } for (;;) x++; }
static void nested32(void *arg) { if (x) { app_main(); return; } for (;;) x++; }
static void (*hook)(void *);
static void helper(void) { x++; ops->run(x); x++; }
static void top0(void *arg) { x++; TASK_END(); x++; }
static void top1(void *arg) { x++; ops->run(arg); x++; }
static void top2(void *arg) { x++; ret = ops->run(arg); x++; }
static void top3(void *arg) { x++; (void)app_loop(); x++; }
static void top4(void *arg) { void (*callback)(void *) = get(); x++; callback(arg); x++; }
static void top5(void *arg) { x++; int r = hook(arg); x++; }
static void top6(void *arg) { x++; __builtin_unreachable(); x++; }
static void top7(void *arg) { x++; helper(); x++; }

// These come back
static void back0(void *arg) { configASSERT(x); x++; } // RULE task_returns
static void back1(void *arg) { assert(x); x++; } // RULE task_returns
static void back2(void *arg) { vTaskSuspend(other); x++; } // RULE task_returns
static void back3(void *arg) { ESP_LOGI(TAG, "x"); x++; } // RULE task_returns
static void back4(void *arg) { ESP_EARLY_LOGI(TAG, "x"); x++; } // RULE task_returns
static void back5(void *arg) { ESP_DRAM_LOGI(TAG, "x"); x++; } // RULE task_returns
static void back6(void *arg) { ESP_ERROR_CHECK(work()); x++; } // RULE task_returns
static void back7(void *arg) { UNUSED(arg); x++; } // RULE task_returns
static void back8(void *arg) { __HAL_TIM_ENABLE(&t); x++; } // RULE task_returns
static void back9(void *arg) { taskEXIT_CRITICAL(); x++; } // RULE task_returns
static void back10(void *arg) { if (x) ops->run(arg); x++; } // RULE task_returns
static void back11(void *arg) { if (x) TASK_END(); x++; } // RULE task_returns
void start(void)
{
    xTaskCreate(nested0, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested1, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested2, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested3, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested4, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested5, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested6, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested7, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested8, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested9, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested10, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested11, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested12, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested13, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested14, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested15, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested16, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested17, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested18, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested19, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested20, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested21, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested22, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested23, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested24, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested25, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested26, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested27, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested28, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested29, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested30, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested31, "t", 128, NULL, 1, NULL);
    xTaskCreate(nested32, "t", 128, NULL, 1, NULL);
    xTaskCreate(top0, "t", 128, NULL, 1, NULL);
    xTaskCreate(top1, "t", 128, NULL, 1, NULL);
    xTaskCreate(top2, "t", 128, NULL, 1, NULL);
    xTaskCreate(top3, "t", 128, NULL, 1, NULL);
    xTaskCreate(top4, "t", 128, NULL, 1, NULL);
    xTaskCreate(top5, "t", 128, NULL, 1, NULL);
    xTaskCreate(top6, "t", 128, NULL, 1, NULL);
    xTaskCreate(top7, "t", 128, NULL, 1, NULL);
    xTaskCreate(back0, "t", 128, NULL, 1, NULL);
    xTaskCreate(back1, "t", 128, NULL, 1, NULL);
    xTaskCreate(back2, "t", 128, NULL, 1, NULL);
    xTaskCreate(back3, "t", 128, NULL, 1, NULL);
    xTaskCreate(back4, "t", 128, NULL, 1, NULL);
    xTaskCreate(back5, "t", 128, NULL, 1, NULL);
    xTaskCreate(back6, "t", 128, NULL, 1, NULL);
    xTaskCreate(back7, "t", 128, NULL, 1, NULL);
    xTaskCreate(back8, "t", 128, NULL, 1, NULL);
    xTaskCreate(back9, "t", 128, NULL, 1, NULL);
    xTaskCreate(back10, "t", 128, NULL, 1, NULL);
    xTaskCreate(back11, "t", 128, NULL, 1, NULL);
}
