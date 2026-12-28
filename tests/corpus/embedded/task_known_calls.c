// Calls that are known to come back, each as the last one of a task.
static void t0(void *arg) { printf(arg); } // RULE task_returns
static void t1(void *arg) { fprintf(arg); } // RULE task_returns
static void t2(void *arg) { puts(arg); } // RULE task_returns
static void t3(void *arg) { putchar(arg); } // RULE task_returns
static void t4(void *arg) { fflush(arg); } // RULE task_returns
static void t5(void *arg) { free(arg); } // RULE task_returns
static void t6(void *arg) { memset(arg); } // RULE task_returns
static void t7(void *arg) { memcpy(arg); } // RULE task_returns
static void t8(void *arg) { vPortFree(arg); } // RULE task_returns
static void t9(void *arg) { ESP_LOGI(arg); } // RULE task_returns
static void t10(void *arg) { ESP_EARLY_LOGI(arg); } // RULE task_returns
static void t11(void *arg) { ESP_DRAM_LOGI(arg); } // RULE task_returns
static void t12(void *arg) { ESP_ERROR_CHECK(arg); } // RULE task_returns
static void t13(void *arg) { UNUSED(arg); } // RULE task_returns
static void t14(void *arg) { HAL_GPIO_TogglePin(arg); } // RULE task_returns
static void t15(void *arg) { __HAL_TIM_ENABLE(arg); } // RULE task_returns
static void t16(void *arg) { gpio_set_level(arg); } // RULE task_returns
static void t17(void *arg) { xQueueSend(arg); } // RULE task_returns
static void t18(void *arg) { vQueueDelete(arg); } // RULE task_returns
static void t19(void *arg) { xSemaphoreGive(arg); } // RULE task_returns
static void t20(void *arg) { vSemaphoreDelete(arg); } // RULE task_returns
static void t21(void *arg) { xTaskCreate(arg); } // RULE task_returns
static void t22(void *arg) { xTaskNotifyGive(arg); } // RULE task_returns
static void t23(void *arg) { xTaskResumeAll(arg); } // RULE task_returns
static void t24(void *arg) { vTaskDelay(arg); } // RULE task_returns
static void t25(void *arg) { vTaskDelayUntil(arg); } // RULE task_returns
static void t26(void *arg) { vTaskResume(arg); } // RULE task_returns
static void t27(void *arg) { xEventGroupSetBits(arg); } // RULE task_returns
static void t28(void *arg) { vEventGroupDelete(arg); } // RULE task_returns
static void t29(void *arg) { xStreamBufferSend(arg); } // RULE task_returns
static void t30(void *arg) { vStreamBufferDelete(arg); } // RULE task_returns
static void t31(void *arg) { xMessageBufferSend(arg); } // RULE task_returns
static void t32(void *arg) { vMessageBufferDelete(arg); } // RULE task_returns
static void t33(void *arg) { xTimerStart(arg); } // RULE task_returns
static void t34(void *arg) { osDelay(arg); } // RULE task_returns
static void t35(void *arg) { osMessageQueuePut(arg); } // RULE task_returns
static void t36(void *arg) { osSemaphoreRelease(arg); } // RULE task_returns
static void t37(void *arg) { osMutexRelease(arg); } // RULE task_returns
static void t38(void *arg) { osEventFlagsSet(arg); } // RULE task_returns
static void t39(void *arg) { osThreadFlagsSet(arg); } // RULE task_returns
static void t40(void *arg) { taskENTER_CRITICAL(arg); } // RULE task_returns
static void t41(void *arg) { taskEXIT_CRITICAL(arg); } // RULE task_returns
static void t42(void *arg) { portENTER_CRITICAL(arg); } // RULE task_returns
static void t43(void *arg) { portEXIT_CRITICAL(arg); } // RULE task_returns
void start(void)
{
    xTaskCreate(t0, "t", 128, NULL, 1, NULL);
    xTaskCreate(t1, "t", 128, NULL, 1, NULL);
    xTaskCreate(t2, "t", 128, NULL, 1, NULL);
    xTaskCreate(t3, "t", 128, NULL, 1, NULL);
    xTaskCreate(t4, "t", 128, NULL, 1, NULL);
    xTaskCreate(t5, "t", 128, NULL, 1, NULL);
    xTaskCreate(t6, "t", 128, NULL, 1, NULL);
    xTaskCreate(t7, "t", 128, NULL, 1, NULL);
    xTaskCreate(t8, "t", 128, NULL, 1, NULL);
    xTaskCreate(t9, "t", 128, NULL, 1, NULL);
    xTaskCreate(t10, "t", 128, NULL, 1, NULL);
    xTaskCreate(t11, "t", 128, NULL, 1, NULL);
    xTaskCreate(t12, "t", 128, NULL, 1, NULL);
    xTaskCreate(t13, "t", 128, NULL, 1, NULL);
    xTaskCreate(t14, "t", 128, NULL, 1, NULL);
    xTaskCreate(t15, "t", 128, NULL, 1, NULL);
    xTaskCreate(t16, "t", 128, NULL, 1, NULL);
    xTaskCreate(t17, "t", 128, NULL, 1, NULL);
    xTaskCreate(t18, "t", 128, NULL, 1, NULL);
    xTaskCreate(t19, "t", 128, NULL, 1, NULL);
    xTaskCreate(t20, "t", 128, NULL, 1, NULL);
    xTaskCreate(t21, "t", 128, NULL, 1, NULL);
    xTaskCreate(t22, "t", 128, NULL, 1, NULL);
    xTaskCreate(t23, "t", 128, NULL, 1, NULL);
    xTaskCreate(t24, "t", 128, NULL, 1, NULL);
    xTaskCreate(t25, "t", 128, NULL, 1, NULL);
    xTaskCreate(t26, "t", 128, NULL, 1, NULL);
    xTaskCreate(t27, "t", 128, NULL, 1, NULL);
    xTaskCreate(t28, "t", 128, NULL, 1, NULL);
    xTaskCreate(t29, "t", 128, NULL, 1, NULL);
    xTaskCreate(t30, "t", 128, NULL, 1, NULL);
    xTaskCreate(t31, "t", 128, NULL, 1, NULL);
    xTaskCreate(t32, "t", 128, NULL, 1, NULL);
    xTaskCreate(t33, "t", 128, NULL, 1, NULL);
    xTaskCreate(t34, "t", 128, NULL, 1, NULL);
    xTaskCreate(t35, "t", 128, NULL, 1, NULL);
    xTaskCreate(t36, "t", 128, NULL, 1, NULL);
    xTaskCreate(t37, "t", 128, NULL, 1, NULL);
    xTaskCreate(t38, "t", 128, NULL, 1, NULL);
    xTaskCreate(t39, "t", 128, NULL, 1, NULL);
    xTaskCreate(t40, "t", 128, NULL, 1, NULL);
    xTaskCreate(t41, "t", 128, NULL, 1, NULL);
    xTaskCreate(t42, "t", 128, NULL, 1, NULL);
    xTaskCreate(t43, "t", 128, NULL, 1, NULL);
}
