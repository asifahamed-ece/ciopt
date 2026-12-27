// A task may end in a call that this file does not show, which may never return.
static void gui(void *arg) { gui_start(arg); }
static void net(void *arg) { struct ctx *c = arg; net_init(c); net_process_events(c); }
static void mqtt(void *arg) { result = mqtt_client_thread(arg); return; }
static void either(void *arg) { if (arg) gui_start(arg); else net_process_events(arg); }
static void by_case(void *arg)
{
    switch (mode) {
        case 0: gui_start(arg); break;
        case 1: { net_process_events(arg); return; }
        default: mqtt_client_thread(arg);
    }
}
static void serve(void) { gui_start(0); }
static void by_helper(void *arg) { x++; serve(); }

// These end
static void loops(void *arg) { while (running) step(); gui_stop(arg); } // RULE task_returns
static void not_last(void *arg) { gui_start(arg); x++; } // RULE task_returns
static void not_last_helper(void *arg) { serve(); x++; } // RULE task_returns
static void one_side(void *arg) { if (arg) gui_start(arg); } // RULE task_returns
static void count(void) { x++; }
static void helper_ends(void *arg) { gui_init(); count(); } // RULE task_returns
static void no_default(void *arg) { switch (mode) { case 0: gui_start(arg); break; } } // RULE task_returns
static void start(void)
{
    xTaskCreate(gui, "t", 128, NULL, 1, NULL);
    xTaskCreate(net, "t", 128, NULL, 1, NULL);
    xTaskCreate(mqtt, "t", 128, NULL, 1, NULL);
    xTaskCreate(either, "t", 128, NULL, 1, NULL);
    xTaskCreate(by_case, "t", 128, NULL, 1, NULL);
    xTaskCreate(by_helper, "t", 128, NULL, 1, NULL);
    xTaskCreate(loops, "t", 128, NULL, 1, NULL);
    xTaskCreate(not_last, "t", 128, NULL, 1, NULL);
    xTaskCreate(not_last_helper, "t", 128, NULL, 1, NULL);
    xTaskCreate(one_side, "t", 128, NULL, 1, NULL);
    xTaskCreate(no_default, "t", 128, NULL, 1, NULL);
    xTaskCreate(helper_ends, "t", 128, NULL, 1, NULL);
}
