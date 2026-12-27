void prepare(void) { value = 0; }
void serve(void) { serve_inner(); }
static void serve_inner(void) { for (;;) vTaskDelay(1); }
