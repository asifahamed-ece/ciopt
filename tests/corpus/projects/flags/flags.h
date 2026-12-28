#ifndef FLAGS_H
#define FLAGS_H
#ifdef __cplusplus
extern "C" {
#endif
extern bool rx_done;
extern int in_header;
extern bool by_helper;
extern volatile bool good_flag;
extern bool task_flag, both_flag;
#ifdef __cplusplus
}
#endif
#endif
