#ifndef PROCESS_LIFECYCLE_H
#define PROCESS_LIFECYCLE_H

#include "process.h" // This imports pcb_t and process_state_t!

typedef enum {
    LIFECYCLE_OK = 0,
    LIFECYCLE_ERR_BAD_PID,
    LIFECYCLE_ERR_PROTECTED,
    LIFECYCLE_ERR_ILLEGAL_STATE,
    LIFECYCLE_ERR_ALREADY_TERM
} lifecycle_result_t;

void lifecycle_init(void);
lifecycle_result_t lifecycle_request_transition(uint32_t pid, process_state_t from, process_state_t to);
lifecycle_result_t lifecycle_terminate(uint32_t pid);
void lifecycle_on_switch_away(uint32_t old_pid);

#endif