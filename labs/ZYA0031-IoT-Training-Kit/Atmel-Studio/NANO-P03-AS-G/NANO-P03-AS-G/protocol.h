#ifndef NANO_P03_PROTOCOL_H
#define NANO_P03_PROTOCOL_H

#include "config.h"

extern uint16_t g_streamMs;

void proto_report_state(void);
void proto_report_diag(void);
void proto_report_thresh(void);
void proto_handle_line(char *line);
void proto_poll_uart(void);

#endif /* NANO_P03_PROTOCOL_H */
