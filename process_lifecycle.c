#include "process_lifecycle.h"
#include "serial.h"
#include "src/memory.h" // For pmm_free_frame()

// Module B owns current PID tracking
static uint32_t current_pid = 0;
static int current_valid = 0;

// WORKAROUND: Since Member A hasn't added cleanup_pending to the PCB yet,
// we track it here using a bitmask (supports up to 32 processes).
static uint32_t pending_cleanup_mask = 0;

void lifecycle_init(void) {
    // Do NOT clear the registry. A already registered Null as PID 0.
    const pcb_t *null_pcb = process_lookup(0);
    if (null_pcb != NULL && null_pcb->occupied && null_pcb->state == CURRENT) {
        current_pid = 0;
        current_valid = 1;
        serial_puts("[Lifecycle] Initialized. Null (PID 0) is CURRENT.\n");
    } else {
        serial_puts("[Lifecycle] ERROR: Null process not CURRENT at init!\n");
        current_valid = 0;
    }
}

lifecycle_result_t lifecycle_request_transition(uint32_t pid, process_state_t from, process_state_t to) {
    const pcb_t *pcb = process_lookup(pid);
    if (pcb == NULL || !pcb->occupied) {
        return LIFECYCLE_ERR_BAD_PID;
    }
    if (pid == 0 && to == TERMINATED) {
        return LIFECYCLE_ERR_PROTECTED; // Null is protected
    }
    if (pcb->state == TERMINATED) {
        return LIFECYCLE_ERR_ILLEGAL_STATE; // Cannot revive terminated
    }
    if (pcb->state != from) {
        return LIFECYCLE_ERR_ILLEGAL_STATE; // State mismatch
    }

    // Validate allowed transitions
    if (from == READY && to == CURRENT) { /* Scheduler dispatch */ }
    else if (from == CURRENT && to == READY) { /* Yield/preempt */ }
    else if (from == CURRENT && to == TERMINATED) { /* Exit */ }
    else if (from == READY && to == TERMINATED) { /* Cancel */ }
    else {
        return LIFECYCLE_ERR_ILLEGAL_STATE;
    }

    // Cast away const to update state (safe in single-CPU cooperative setup)
    ((pcb_t *)pcb)->state = to;

    // Update current tracking
    if (to == CURRENT) {
        current_pid = pid;
        current_valid = 1;
    } else if (from == CURRENT && to != CURRENT) {
        current_valid = 0;
    }

    return LIFECYCLE_OK;
}

lifecycle_result_t lifecycle_terminate(uint32_t pid) {
    if (pid == 0) return LIFECYCLE_ERR_PROTECTED;

    const pcb_t *pcb = process_lookup(pid);
    if (pcb == NULL || !pcb->occupied) {
        return LIFECYCLE_ERR_BAD_PID;
    }
    if (pcb->state == TERMINATED) {
        return LIFECYCLE_ERR_ALREADY_TERM;
    }

    pcb_t *mut_pcb = (pcb_t *)pcb;

    if (pcb->state == READY) {
        // Safe to terminate immediately (not running)
        mut_pcb->state = TERMINATED;
        pending_cleanup_mask |= (1U << (pid % 32)); // Mark pending
        serial_puts("[Lifecycle] READY task marked TERMINATED. Safe to cleanup.\n");
        lifecycle_on_switch_away(pid); // Immediate cleanup is safe
        return LIFECYCLE_OK;
    }

    if (pcb->state == CURRENT) {
        // Mark terminated, but do NOT free the stack yet!
        mut_pcb->state = TERMINATED;
        pending_cleanup_mask |= (1U << (pid % 32)); // Mark pending
        serial_puts("[Lifecycle] CURRENT task marked TERMINATED. Requesting switch...\n");
        current_valid = 0; 
        return LIFECYCLE_OK;
    }

    return LIFECYCLE_ERR_ILLEGAL_STATE;
}

void lifecycle_on_switch_away(uint32_t old_pid) {
    const pcb_t *pcb = process_lookup(old_pid);
    
    // Reject invalid calls safely
    if (pcb == NULL || !pcb->occupied || pcb->state != TERMINATED) {
        return; 
    }

    // Check if cleanup is actually pending
    if (!(pending_cleanup_mask & (1U << (old_pid % 32)))) {
        return; // Already cleaned up (prevents double-free)
    }

    // Free the stack using the Memory Manager
    if (pcb->owns_stack && pcb->stack_base != NULL) {
        pmm_free_frame(pcb->stack_base);
        serial_puts("[Lifecycle] Freed stack frame for terminated task.\n");
        
        // Clear the stack metadata
        ((pcb_t *)pcb)->stack_base = NULL;
        ((pcb_t *)pcb)->owns_stack = 0;
    }

    // Clear the pending flag
    pending_cleanup_mask &= ~(1U << (old_pid % 32));
    serial_puts("[Lifecycle] Cleanup complete.\n");
}