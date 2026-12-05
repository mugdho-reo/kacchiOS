#include "process.h"
#include "serial.h"
#include "string.h"

extern uint8_t stack_bottom[];
extern uint8_t stack_top[];

/* Process table */
static pcb_t process_table[MAX_PROCESSES];
static uint32_t next_pid = 1;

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
	process_table[i].cleanup_pending = 0;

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
    p->cleanup_pending = 0;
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
static __attribute__((unused)) uint32_t allocate_pid(void)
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

/* Retrieve a PCB for lifecycle operations */
pcb_t *process_lookup_mut(uint32_t pid)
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


/* Reclaim a terminated and released process slot */
int process_reclaim(uint32_t pid)
{
    pcb_t *p;
    uint32_t i;

    /* Protect the Null Process */
    if (pid == 0)
    {
        return -1;
    }

    p = process_lookup_mut(pid);

    if (p == NULL)
    {
        return -1;
    }

    /* Only terminated processes can be reclaimed */
    if (p->state != TERMINATED)
    {
        return -1;
    }

    /* Ensure resource cleanup is complete */
    if (p->cleanup_pending != 0 ||
        p->owns_stack != 0 ||
        p->stack_base != NULL ||
        p->stack_size != 0)
    {
        return -1;
    }

    /* Reset process information */
    p->pid = 0;
    p->state = TERMINATED;
    p->entry = NULL;
    p->stack_base = NULL;
    p->stack_size = 0;
    p->owns_stack = 0;
    p->cleanup_pending = 0;

    for (i = 0; i < PROCESS_NAME_LENGTH; i++)
    {
        p->name[i] = '\0';
    }

    /* Release the table slot */
    p->occupied = 0;

    return 0;
}
