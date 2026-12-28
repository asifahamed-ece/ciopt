#include "other.h"
bool defined_twice;
void take(void) { use(&taken); }
// Registered for something that is not an interrupt
void on_event(void) { by_callback = true; }
void start(void) { register_callback(on_event); }
void ask_first(void) { if (!called_by_hardware()) return; set_asked(); }
void set_asked(void) { asked = true; }
