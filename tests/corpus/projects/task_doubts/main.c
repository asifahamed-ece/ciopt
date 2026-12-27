// Nobody knows which function is started.
void app_main(void)
{
    xTaskCreate(twice, "a", 2048, NULL, 1, NULL);
    xTaskCreate(hidden, "b", 2048, NULL, 1, NULL);
    xTaskCreate(maybe_macro, "c", 2048, NULL, 1, NULL);
    xTaskCreate(table_task, "d", 2048, NULL, 1, NULL);
}
void (*table_task)(void *);
