/* kernel.c - Main kernel with null process */
#include "process.h"
#include "types.h"
#include "serial.h"
#include "string.h"
#include "process_lifecycle.h"

#define MAX_INPUT 128

void kmain(void) {
    char input[MAX_INPUT];
    int pos = 0;
    
    /* Initialize hardware */
    serial_init();
    
    /* Print welcome message */
    serial_puts("\n");
    serial_puts("========================================\n");
    serial_puts("    kacchiOS - Minimal Baremetal OS\n");
    serial_puts("========================================\n");
    serial_puts("Hello from kacchiOS!\n");
    serial_puts("Running null process...\n\n");
    
    process_init();

    if (process_register_null() == 0)
        {
        serial_puts("[OK] Null Process registered\n");
        }
    else
        {
        serial_puts("[ERROR] Registration failed\n");
        }

    process_print_table();
    /* --- MODULE B TEST FIXTURE START --- */
    serial_puts("\n--- RUNNING MODULE B TESTS ---\n");
    lifecycle_init();
    
    // Simulate A creating a new process (PID 1) in READY state
    process_table[1].pid = 1;
    process_table[1].state = STATE_READY;
    serial_puts("Mock created Worker PID 1 in READY state.\n");

    // B-T2: Mock Dispatch (READY -> CURRENT)
    serial_puts("\nTest 1: Scheduler dispatches PID 1\n");
    if (lifecycle_request_transition(1, STATE_READY, STATE_CURRENT) == LIFECYCLE_OK) {
        process_table[0].state = STATE_READY; // Null yields
        current_pid = 1;
        serial_puts("Success: PID 1 is now CURRENT, Null is READY.\n");
    }

    // B-T4: Invalid target / illegal transition
    serial_puts("\nTest 2: Try illegal transition (CURRENT -> READY -> TERMINATED -> READY)\n");
    lifecycle_terminate(1); // Terminate PID 1
    if (lifecycle_request_transition(1, STATE_TERMINATED, STATE_READY) != LIFECYCLE_OK) {
        serial_puts("Success: Correctly rejected TERMINATED -> READY.\n");
    }

    // B-T9: Protect Null
    serial_puts("\nTest 3: Try terminating Null Process (PID 0)\n");
    if (lifecycle_terminate(0) == LIFECYCLE_ERR_PROTECTED) {
        serial_puts("Success: Correctly protected Null Process.\n");
    }

    // B-T3: Exit CURRENT safely
    serial_puts("\nTest 4: Simulate CURRENT task exiting (Deferred Cleanup)\n");
    process_table[2].pid = 2;
    process_table[2].state = STATE_CURRENT; // Pretend PID 2 is running
    current_pid = 2;
    
    lifecycle_terminate(2); 
    serial_puts("(Scheduler switching back to Null...)\n");
    process_table[0].state = STATE_CURRENT; // Switch back to Null
    current_pid = 0;
    
    // Fake Scheduler calls B to cleanup PID 2
    lifecycle_on_switch_away(2); 
    
    serial_puts("--- MODULE B TESTS COMPLETE ---\n\n");
    // --- MODULE B TEST FIXTURE END ---

    /* Main loop - the "null process" */
    while (1) {
        serial_puts("kacchiOS> ");
        pos = 0;
        
        /* Read input line */
        while (1) {
            char c = serial_getc();
            
            /* Handle Enter key */
            if (c == '\r' || c == '\n') {
                input[pos] = '\0';
                serial_puts("\n");
                break;
            }
            /* Handle Backspace */
            else if ((c == '\b' || c == 0x7F) && pos > 0) {
                pos--;
                serial_puts("\b \b");  /* Erase character on screen */
            }
            /* Handle normal characters */
            else if (c >= 32 && c < 127 && pos < MAX_INPUT - 1) {
                input[pos++] = c;
                serial_putc(c);  /* Echo character */
            }
        }
        
        /* Echo back the input */
        if (pos > 0) {
            serial_puts("You typed: ");
            serial_puts(input);
            serial_puts("\n");
        }
    }
    
    /* Should never reach here */
    for (;;) {
        __asm__ volatile ("hlt");
    }
}
