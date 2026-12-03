#ifndef PROCESS_LIFECYCLE_H
#define PROCESS_LIFECYCLE_H

#include "types.h"

typedef enum {
    STATE_UNUSED = 0,
    STATE_READY,
    STATE_CURRENT,
    STATE_TERMINATED
} proc_state_t;

typedef enum {
    LIFECYCLE_OK = 0,
    LIFECYCLE_ERR_BAD_PID,
    LIFECYCLE_ERR_PROTECTED,
    LIFECYCLE_ERR_ILLEGAL_STATE,
    LIFECYCLE_ERR_ALREADY_TERM
} lifecycle_result_t;

typedef struct {
    int pid;
    proc_state_t state;
    int cleanup_pending;
    uint32_t stack_base; 
} pcb_t;

#define MAX_PROCESSES 16
extern pcb_t process_table[MAX_PROCESSES];
extern int current_pid;

void lifecycle_init(void);
lifecycle_result_t lifecycle_request_transition(int pid, proc_state_t from, proc_state_t to);
lifecycle_result_t lifecycle_terminate(int pid);
void lifecycle_on_switch_away(int old_pid);

#endif