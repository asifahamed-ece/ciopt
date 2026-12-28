// Critical sections written with macros of this file.
#define LOCK() taskENTER_CRITICAL()
#define UNLOCK() taskEXIT_CRITICAL()
#define LOCK_MUX(m) do { count++; portENTER_CRITICAL(m); } while (0)
#define DONE(m) do { portEXIT_CRITICAL(m); count--; } while (0)
#define FINISH DONE(&mux)
#define ENTER_NOW taskENTER_CRITICAL()
#define ATOMIC(x) do { taskENTER_CRITICAL(); x; taskEXIT_CRITICAL(); } while (0)
#define WAIT() vTaskDelay(10)
#define COUNT(x) ((x)++)
#define ENDING(x) finish_section(x)
#define taskEXIT_ALL() reset_all()
static void finish_section(int n) { UNLOCK(); }
void plain(void)
{
    LOCK();
    vTaskDelay(1); // RULE blocking_in_critical
    COUNT(x);
    WAIT(); // RULE blocking_in_critical
    UNLOCK();
    vTaskDelay(1);
}
void with_argument(void)
{
    LOCK_MUX(&mux);
    vTaskDelay(1); // RULE blocking_in_critical
    DONE(&mux);
    vTaskDelay(1);
}
void without_parentheses(void)
{
    ENTER_NOW;
    vTaskDelay(1); // RULE blocking_in_critical
    FINISH;
    vTaskDelay(1);
}
void both(void) { ATOMIC(x++); vTaskDelay(1); }
void by_function(void) { LOCK(); ENDING(1); vTaskDelay(1); }
void by_name(void) { LOCK(); taskEXIT_ALL(); vTaskDelay(1); }
