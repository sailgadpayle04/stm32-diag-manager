#ifndef COMMANDS_H
#define COMMANDS_H

/* Each command module owns a table and registers it with the CLI. */

#include <stdint.h>

void cmd_board_register(void);
void cmd_system_register(void);
void cmd_serial_register(void);
void cmd_debug_register(void);

/* Artificial main loop load set by "debug loopdelay" (overrun demos). */
uint32_t cmd_debug_loop_delay_ms(void);

#endif /* COMMANDS_H */
