#ifndef PROCESS_H
#define PROCESS_H

#include "types.h"

#define MAX_PROCESSES 16
#define PROCESS_NAME_LENGTH 32

typedef enum {
    CURRENT,
    READY,
    TERMINATED
} process_state_t;

typedef struct {
    uint32_t pid;
    char name[PROCESS_NAME_LENGTH];
    uint8_t occupied;
    process_state_t state;

    void (*entry)(void);

    void *stack_base;
    size_t stack_size;
    uint8_t owns_stack;

} pcb_t;

void process_init(void);
uint32_t process_count(void);\

int process_register_null(void);
void process_print_table(void);
void process_test_pid(void);
const pcb_t *process_lookup(uint32_t pid);
void process_test_lookup(void);
void process_test_creation(void);
const pcb_t *process_get_slot(uint32_t index);
uint32_t process_count_state(process_state_t state);
int process_print_info(uint32_t pid);
void process_test_utilities(void);
void process_test_faliures(void);
void process_test_final(void);

#endif
