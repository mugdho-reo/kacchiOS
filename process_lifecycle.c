#include "process_lifecycle.h"
#include "serial.h"

pcb_t process_table[MAX_PROCESSES];
int current_pid = -1;

void lifecycle_init(void) {
    for (int i = 0; i < MAX_PROCESSES; i++) {
        process_table[i].state = STATE_UNUSED;
        process_table[i].pid = -1;
    }
    process_table[0].pid = 0;
    process_table[0].state = STATE_CURRENT;
    current_pid = 0;
    serial_puts("[Lifecycle] Boot: Null Process (PID 0) is CURRENT\n");
}

lifecycle_result_t lifecycle_request_transition(int pid, proc_state_t from, proc_state_t to) {
    if (pid < 0 || pid >= MAX_PROCESSES) return LIFECYCLE_ERR_BAD_PID;
    if (process_table[pid].state == STATE_UNUSED) return LIFECYCLE_ERR_BAD_PID;
    if (pid == 0 && to == STATE_TERMINATED) return LIFECYCLE_ERR_PROTECTED;

    if (process_table[pid].state == STATE_TERMINATED) return LIFECYCLE_ERR_ILLEGAL_STATE;
    if (process_table[pid].state != from) return LIFECYCLE_ERR_ILLEGAL_STATE;

    if (from == STATE_READY && to == STATE_CURRENT) { }
    else if (from == STATE_CURRENT && to == STATE_READY) { }
    else if (from == STATE_CURRENT && to == STATE_TERMINATED) { }
    else if (from == STATE_READY && to == STATE_TERMINATED) { }
    else { return LIFECYCLE_ERR_ILLEGAL_STATE; }

    process_table[pid].state = to;
    return LIFECYCLE_OK;
}

lifecycle_result_t lifecycle_terminate(int pid) {
    if (pid == 0) return LIFECYCLE_ERR_PROTECTED;
    if (pid < 0 || pid >= MAX_PROCESSES || process_table[pid].state == STATE_UNUSED) 
        return LIFECYCLE_ERR_BAD_PID;
    if (process_table[pid].state == STATE_TERMINATED) 
        return LIFECYCLE_ERR_ALREADY_TERM;

    if (process_table[pid].state == STATE_READY) {
        process_table[pid].state = STATE_TERMINATED;
        process_table[pid].cleanup_pending = 1;
        serial_puts("[Lifecycle] READY task marked TERMINATED. Safe to cleanup.\n");
        lifecycle_on_switch_away(pid);
        return LIFECYCLE_OK;
    }

    if (process_table[pid].state == STATE_CURRENT) {
        process_table[pid].state = STATE_TERMINATED;
        process_table[pid].cleanup_pending = 1;
        serial_puts("[Lifecycle] CURRENT task marked TERMINATED. Must switch away before cleanup!\n");
        return LIFECYCLE_OK; 
    }
    return LIFECYCLE_ERR_ILLEGAL_STATE;
}

void lifecycle_on_switch_away(int old_pid) {
    if (process_table[old_pid].cleanup_pending) {
        serial_puts("[Lifecycle] Post-switch safe context reached. Freeing stack & reclaiming slot...\n");
        process_table[old_pid].cleanup_pending = 0;
        process_table[old_pid].state = STATE_UNUSED; 
        serial_puts("[Lifecycle] Slot reclaimed.\n");
    }
}