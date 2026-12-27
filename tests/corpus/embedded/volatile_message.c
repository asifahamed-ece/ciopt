// ciopt-ignore works, and a file without handlers has no findings.
static int ready, quiet;
void USART1_IRQHandler(void) { ready = quiet = 1; }
void wait_ready(void)
{
    while (!ready);     // RULE missing_volatile // SUGGESTS does not make longer updates such as x++ atomic
    while (!quiet);     // ciopt-ignore: missing_volatile
}
