#include "process.h"
#include "serial.h"
#include "string.h"

extern uint8_t stack_bottom[];
extern uint8_t stack_top[];

/* Process table */
static pcb_t process_table[MAX_PROCESSES];
static uint32_t next_pid = 1;

#define TEST_STACK_SIZE 4096
static uint8_t test_stacks[MAX_PROCESSES - 1]
 [TEST_STACK_SIZE]
 __attribute__((aligned(16)));

/* Initialize process table */
void process_init(void)
{
    next_pid = 1;
    uint32_t i;
    uint32_t j;

    for (i = 0; i < MAX_PROCESSES; i++)
    {
        process_table[i].pid = 0;
        process_table[i].occupied = 0;
        process_table[i].state = TERMINATED;

        process_table[i].entry = NULL;
        process_table[i].stack_base = NULL;
        process_table[i].stack_size = 0;
        process_table[i].owns_stack = 0;

        for (j = 0; j < PROCESS_NAME_LENGTH; j++)
        {
            process_table[i].name[j] = '\0';
        }
    }
}

/* Count occupied processes */
uint32_t process_count(void)
{
    uint32_t i;
    uint32_t count = 0;

    for (i = 0; i < MAX_PROCESSES; i++)
    {
        if (process_table[i].occupied == 1)
        {
            count++;
        }
    }

    return count;
}

/* Register the existing Null Process */
int process_register_null(void)
{
    if (process_count() != 0)
    {
        return -1;
    }

    pcb_t *p = &process_table[0];

    p->pid = 0;
    strcpy(p->name, "Null");
    p->state = CURRENT;

    p->entry = NULL;
    p->stack_base = stack_bottom;
    p->stack_size = (uint32_t)stack_top -
                    (uint32_t)stack_bottom;

    p->owns_stack = 0;
    p->occupied = 1;

    return 0;
}

/* Print an unsigned integer */
static void print_uint(uint32_t number)
{
    char buffer[10];
    int i = 0;

    if (number == 0)
    {
        serial_putc('0');
        return;
    }

    while (number > 0)
    {
        buffer[i++] = '0' + number % 10;
        number /= 10;
    }

    while (i > 0)
    {
        serial_putc(buffer[--i]);
    }
}

/* Display process table */
void process_print_table(void)
{
    uint32_t i;

    serial_puts("\nPROCESS TABLE\n");
    serial_puts("--------------------------------\n");
    serial_puts("PID\tNAME\tSTATE\tSTACK\n");

    for (i = 0; i < MAX_PROCESSES; i++)
    {
        pcb_t *p = &process_table[i];

        if (p->occupied == 0)
        {
            continue;
        }

        print_uint(p->pid);
        serial_puts("\t");

        serial_puts(p->name);
        serial_puts("\t");

        switch (p->state)
        {
            case CURRENT:
                serial_puts("CURRENT");
                break;

            case READY:
                serial_puts("READY");
                break;

            case TERMINATED:
                serial_puts("TERMINATED");
                break;
        }

        serial_puts("\t");
        print_uint(p->stack_size);
        serial_puts("\n");
    }

    serial_puts("--------------------------------\n");
    serial_puts("Total Processes: ");
    print_uint(process_count());
    serial_puts("\n\n");
}

/* Check whether a PID is already occupied */
static int pid_in_use(uint32_t pid)
{
    uint32_t i;

    for (i = 0; i < MAX_PROCESSES; i++)
    {
        if (process_table[i].occupied &&
            process_table[i].pid == pid)
        {
            return 1;
        }
    }

    return 0;
}

/* Allocate a unique PID */
static uint32_t allocate_pid(void)
{
    uint32_t candidate;
    uint32_t attempts;

    for (attempts = 0;
         attempts <= MAX_PROCESSES;
         attempts++)
    {
        candidate = next_pid;
        next_pid++;

        if (next_pid == 0)
        {
            next_pid = 1;
        }

        if (candidate != 0 &&
            !pid_in_use(candidate))
        {
            return candidate;
        }
    }

    return 0;
}

void process_test_pid(void)
{
    uint32_t saved_pid = next_pid;
    uint32_t i;

    serial_puts("\nPID MANAGEMENT TEST\n");

    for (i = 0; i < 5; i++)
    {
        serial_puts("Allocated PID: ");
        print_uint(allocate_pid());
        serial_puts("\n");
    }

    next_pid = 0xFFFFFFFFu;

    serial_puts("Maximum PID: ");
    print_uint(allocate_pid());
    serial_puts("\n");

    serial_puts("PID after overflow: ");
    print_uint(allocate_pid());
    serial_puts("\n");

    next_pid = saved_pid;

    serial_puts("PID test completed\n\n");
}


const pcb_t *process_lookup(uint32_t pid)
{
    uint32_t i;

    for (i = 0; i < MAX_PROCESSES; i++)
    {
        if (process_table[i].occupied == 1 &&
            process_table[i].pid == pid)
        {
            return &process_table[i];
        }
    }

    return NULL;
}


/* Test process lookup functionality */
void process_test_lookup(void)
{
    const pcb_t *p;

    serial_puts("\nPROCESS LOOKUP TEST\n");

    p = process_lookup(0);

    if (p != NULL)
    {
        serial_puts("[PASS] PID 0 found\n");

        serial_puts("Process Name: ");
        serial_puts(p->name);
        serial_puts("\n");

        serial_puts("Stack Size: ");
        print_uint(p->stack_size);
        serial_puts("\n");
    }
    else
    {
        serial_puts("[FAIL] PID 0 not found\n");
    }

    if (process_lookup(1) == NULL)
    {
        serial_puts("[PASS] Unregistered PID rejected\n");
    }
    else
    {
        serial_puts("[FAIL] Unexpected process found\n");
    }

    if (process_lookup(999) == NULL)
    {
        serial_puts("[PASS] Unknown PID rejected\n");
    }
    else
    {
        serial_puts("[FAIL] Unknown PID accepted\n");
    }

    serial_puts("Lookup test completed\n\n");
}


/* Create a process record for independent testing */
static uint32_t process_create_mock(
    const char *name,
    void (*entry)(void))
{
    uint32_t i;
    uint32_t length = 0;
    uint32_t pid;
    pcb_t *p;

    /* Validate input */
    if (name == NULL || entry == NULL)
    {
        return 0;
    }

    while (length < PROCESS_NAME_LENGTH &&
           name[length] != '\0')
    {
        length++;
    }

    if (length == 0 ||
        length == PROCESS_NAME_LENGTH)
    {
        return 0;
    }

    /* Find an empty slot */
    for (i = 1; i < MAX_PROCESSES; i++)
    {
        if (process_table[i].occupied == 0)
        {
            break;
        }
    }

    /* Check whether the table is full */
    if (i == MAX_PROCESSES)
    {
        return 0;
    }

    /* Allocate a unique PID */
    pid = allocate_pid();

    if (pid == 0)
    {
        return 0;
    }

    /* Initialize the process */
    p = &process_table[i];

    p->pid = pid;
    strcpy(p->name, name);
    p->entry = entry;

    p->stack_base = test_stacks[i - 1];
    p->stack_size = TEST_STACK_SIZE;
    p->owns_stack = 0;

    p->state = READY;
    p->occupied = 1;

    return pid;
}

/* Temporary process entry functions */
static void task_a(void)
{
    serial_puts("Task A running\n");
}

static void task_b(void)
{
    serial_puts("Task B running\n");
}



/* Test process creation */
void process_test_creation(void)
{
    uint32_t pid_a;
    uint32_t pid_b;

    serial_puts("\nPROCESS CREATION TEST\n");

    pid_a = process_create_mock("Process_A", task_a);

    if (pid_a != 0)
    {
        serial_puts("[PASS] Process A created. PID: ");
        print_uint(pid_a);
        serial_puts("\n");
    }
    else
    {
        serial_puts("[FAIL] Process A creation\n");
    }

    pid_b = process_create_mock("Process_B", task_b);

    if (pid_b != 0)
    {
        serial_puts("[PASS] Process B created. PID: ");
        print_uint(pid_b);
        serial_puts("\n");
    }
    else
    {
        serial_puts("[FAIL] Process B creation\n");
    }

    if (pid_a != 0 && pid_b != 0 &&
        pid_a != pid_b)
    {
        serial_puts("[PASS] Unique PIDs assigned\n");
    }
    else
    {
        serial_puts("[FAIL] PID validation\n");
    }

    if (process_count() == 3)
    {
        serial_puts("[PASS] Process count correct\n");
    }
    else
    {
        serial_puts("[FAIL] Incorrect process count\n");
    }

    process_print_table();

    serial_puts("Creation test completed\n\n");
}

/* Retrieve a process using its table index */
const pcb_t *process_get_slot(uint32_t index)
{
    if (index >= MAX_PROCESSES)
    {
        return NULL;
    }

    if (process_table[index].occupied == 0)
    {
        return NULL;
    }

    return &process_table[index];
}

/* Count processes in a particular state */
uint32_t process_count_state(process_state_t state)
{
    uint32_t i;
    uint32_t count = 0;

    for (i = 0; i < MAX_PROCESSES; i++)
    {
        if (process_table[i].occupied == 1 &&
            process_table[i].state == state)
        {
            count++;
        }
    }

    return count;
}

/* Display information about a specific process */
int process_print_info(uint32_t pid)
{
    const pcb_t *p = process_lookup(pid);

    if (p == NULL)
    {
        serial_puts("Process not found\n");
        return -1;
    }

    serial_puts("\nPROCESS INFORMATION\n");

    serial_puts("PID: ");
    print_uint(p->pid);
    serial_puts("\n");

    serial_puts("Name: ");
    serial_puts(p->name);
    serial_puts("\n");

    serial_puts("State: ");

    switch (p->state)
    {
        case CURRENT:
            serial_puts("CURRENT");
            break;

        case READY:
            serial_puts("READY");
            break;

        case TERMINATED:
            serial_puts("TERMINATED");
            break;
    }

    serial_puts("\nStack Size: ");
    print_uint(p->stack_size);
    serial_puts(" bytes\n");

    return 0;
}

/* Test process utility functions */
void process_test_utilities(void)
{
    const pcb_t *p;

    serial_puts("\nPROCESS UTILITY TEST\n");

    p = process_get_slot(0);

    if (p != NULL && p->pid == 0)
    {
        serial_puts("[PASS] Slot lookup\n");
    }
    else
    {
        serial_puts("[FAIL] Slot lookup\n");
    }

    if (process_get_slot(3) == NULL)
    {
        serial_puts("[PASS] Empty slot rejected\n");
    }
    else
    {
        serial_puts("[FAIL] Empty slot validation\n");
    }

    if (process_get_slot(MAX_PROCESSES) == NULL)
    {
        serial_puts("[PASS] Invalid index rejected\n");
    }
    else
    {
        serial_puts("[FAIL] Index validation\n");
    }

    serial_puts("CURRENT processes: ");
    print_uint(process_count_state(CURRENT));

    serial_puts("\nREADY processes: ");
    print_uint(process_count_state(READY));

    serial_puts("\nTERMINATED processes: ");
    print_uint(process_count_state(TERMINATED));

    serial_puts("\n");

    if (process_count_state(CURRENT) == 1 &&
        process_count_state(READY) == 2 &&
        process_count_state(TERMINATED) == 0)
    {
        serial_puts("[PASS] State counting\n");
    }
    else
    {
        serial_puts("[FAIL] State counting\n");
    }

    if (process_print_info(1) == 0)
    {
        serial_puts("[PASS] Process information\n");
    }
    else
    {
        serial_puts("[FAIL] Process information\n");
    }

    if (process_print_info(999) == -1)
    {
        serial_puts("[PASS] Invalid PID rejected\n");
    }
    else
    {
        serial_puts("[FAIL] Invalid PID accepted\n");
    }

    serial_puts("Utility test completed\n\n");
}
/* Display a test result */
static void check_result(int passed, const char *message)
{
    if (passed)
    {
        serial_puts("[PASS] ");
    }
    else
    {
        serial_puts("[FAIL] ");
    }

    serial_puts(message);
    serial_puts("\n");
}

/* Test process creation failure handling */
void process_test_faliures(void)
{
    uint32_t saved_pid = next_pid;
    uint32_t saved_count = process_count();
    uint32_t pid;
    uint32_t i;
    uint32_t j;

    serial_puts("\nPROCESS FAILURE HANDLING TEST\n");

    /* Verify the expected test environment */
    if (saved_count != 3 ||
        process_get_slot(0) == NULL ||
        process_get_slot(1) == NULL ||
        process_get_slot(2) == NULL)
    {
        serial_puts("[FAIL] Unexpected test environment\n");
        return;
    }

    /* Test invalid inputs */
    check_result(
        process_create_mock(NULL, task_a) == 0,
        "NULL name rejected"
    );

    check_result(
        process_create_mock("", task_a) == 0,
        "Empty name rejected"
    );

    check_result(
        process_create_mock(
            "12345678901234567890123456789012",
            task_a) == 0,
        "Long name rejected"
    );

    check_result(
        process_create_mock("Invalid", NULL) == 0,
        "NULL entry rejected"
    );

    check_result(
        process_count() == saved_count &&
        next_pid == saved_pid,
        "Invalid requests preserved table and PID counter"
    );

    /* Force a PID collision */
    next_pid = 1;

    pid = process_create_mock(
        "1234567890123456789012345678901",
        task_a
    );

    check_result(
        pid != 0,
        "Maximum valid name accepted"
    );

    check_result(
        pid == 3,
        "PID collision avoided"
    );

    /* Fill all remaining process slots */
    while (process_count() < MAX_PROCESSES)
    {
        if (process_create_mock("Test", task_a) == 0)
        {
            break;
        }
    }

    check_result(
        process_count() == MAX_PROCESSES,
        "Maximum table capacity reached"
    );

    serial_puts("Occupied slots: ");
    print_uint(process_count());
    serial_puts("\n");

    /* Attempt to exceed maximum capacity */
    check_result(
        process_count() == MAX_PROCESSES &&
        process_create_mock("Overflow", task_a) == 0,
        "Full table rejected new process"
    );

    check_result(
        process_count() == MAX_PROCESSES &&
        process_lookup(0) != NULL &&
        process_lookup(1) != NULL &&
        process_lookup(2) != NULL,
        "Existing process records preserved"
    );

    /* Remove temporary test records */
    for (i = 3; i < MAX_PROCESSES; i++)
    {
        process_table[i].occupied = 0;
        process_table[i].pid = 0;
        process_table[i].state = TERMINATED;
        process_table[i].entry = NULL;
        process_table[i].stack_base = NULL;
        process_table[i].stack_size = 0;
        process_table[i].owns_stack = 0;

        for (j = 0; j < PROCESS_NAME_LENGTH; j++)
        {
            process_table[i].name[j] = '\0';
        }
    }

    next_pid = saved_pid;

    check_result(
        process_count() == saved_count,
        "Original process count restored"
    );

    process_print_table();

    serial_puts("Failure handling test completed\n\n");
}


/* Final independent verification */
void process_test_final(void)
{
    const pcb_t *p0 = process_lookup(0);
    const pcb_t *p1 = process_lookup(1);
    const pcb_t *p2 = process_lookup(2);

    uint32_t saved_pid = next_pid;
    uint32_t max_pid;
    uint32_t wrapped_pid;
    uint32_t start_a;
    uint32_t start_b;
    uint32_t end_a;
    uint32_t end_b;
    uint32_t i;
    int slots_empty = 1;

    serial_puts("\nFINAL PROCESS MANAGER TEST\n");

    if (p0 == NULL || p1 == NULL || p2 == NULL)
    {
        serial_puts("[FAIL] Required processes missing\n");
        return;
    }

    /* Verify Null Process */
    check_result(
        p0->state == CURRENT &&
        p0->owns_stack == 0 &&
        p0->stack_size == 16384,
        "Null Process integrity"
    );

    /* Verify process names */
    check_result(
        strcmp(p1->name, "Process_A") == 0 &&
        strcmp(p2->name, "Process_B") == 0,
        "Process names preserved"
    );

    /* Verify entry functions */
    check_result(
        p1->entry == task_a &&
        p2->entry == task_b,
        "Entry functions preserved"
    );

    /* Verify stack memory */
    check_result(
        p1->stack_base != NULL &&
        p2->stack_base != NULL &&
        p1->stack_size == TEST_STACK_SIZE &&
        p2->stack_size == TEST_STACK_SIZE,
        "Stack metadata valid"
    );

    start_a = (uint32_t)p1->stack_base;
    start_b = (uint32_t)p2->stack_base;

    end_a = start_a + p1->stack_size;
    end_b = start_b + p2->stack_size;

    check_result(
        end_a <= start_b || end_b <= start_a,
        "Process stacks do not overlap"
    );

    check_result(
        start_a % 16 == 0 &&
        start_b % 16 == 0,
        "Stack alignment correct"
    );

    /* Verify process states */
    check_result(
        process_count_state(CURRENT) == 1 &&
        process_count_state(READY) == 2 &&
        process_count_state(TERMINATED) == 0,
        "Process states consistent"
    );

    /* Verify PID overflow with occupied PIDs */
    next_pid = 0xFFFFFFFFu;

    max_pid = allocate_pid();
    wrapped_pid = allocate_pid();

    check_result(
        max_pid == 0xFFFFFFFFu &&
        wrapped_pid == 3,
        "PID overflow avoids occupied PIDs"
    );

    next_pid = saved_pid;

    /* Verify remaining slots */
    for (i = 3; i < MAX_PROCESSES; i++)
    {
        if (process_get_slot(i) != NULL)
        {
            slots_empty = 0;
            break;
        }
    }

    check_result(
        slots_empty,
        "Unused slots correctly maintained"
    );

    check_result(
        process_count() == 3,
        "Final process count correct"
    );

    serial_puts("\nFinal verification completed\n");

    process_print_table();
}
