bool called_by_hardware(void) { return __get_IPSR() != 0; }
int depth(void) { return level; }
