// Tasks are started here and written in other files.
void app_main(void)
{
    xTaskCreate(blink_task, "blink", 2048, NULL, 1, NULL);
    xTaskCreatePinnedToCore((TaskFunction_t)&sensor_task, "s", 2048, NULL, 1, NULL, 0);
    xTaskCreate(good_task, "good", 2048, NULL, 1, NULL);
    xTaskCreate(deleted_task, "deleted", 2048, NULL, 1, NULL);
    xTaskCreate(calls_forever, "forever", 2048, NULL, 1, NULL);
    xTaskCreate(helper_forever, "helper", 2048, NULL, 1, NULL);
    xTaskCreate(own_task, "own", 2048, NULL, 1, NULL);
    xTaskCreate(own_forever, "own2", 2048, NULL, 1, NULL);
    xTaskCreate(early_exit, "early", 2048, NULL, 1, NULL);
}
static void own_task(void *arg)
{
    prepare();
    value = 1;
}   // RULE task_returns
// serve() is in another file and never comes back
static void own_forever(void *arg)
{
    serve();
    value = 1;
}
