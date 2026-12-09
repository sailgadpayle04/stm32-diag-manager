/* Fault diagnostics commands. */

#include "commands.h"

#include "cli.h"
#include "cli_args.h"
#include "fault.h"
#include "serial.h"

static cli_status_t fault_last(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    fault_record_t r;
    if (!fault_get_last(&r)) {
        cli_printf("no fault recorded (%lu since power-on)\r\n", (unsigned long)fault_count());
        return CLI_OK;
    }
    fault_print_report(&r, cli_puts);
    return CLI_OK;
}

static cli_status_t fault_clear_cmd(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    fault_clear();
    cli_puts("fault record cleared\r\n");
    return CLI_OK;
}

static cli_status_t fault_test(int argc, char *argv[])
{
    (void)argc;
    size_t idx;
    cli_status_t st = cli_arg_choice("type", argv[0], fault_test_names, FAULT_TEST_COUNT, &idx);
    if (st != CLI_OK) {
        return st;
    }
    cli_printf("triggering '%s' fault, the board will reset...\r\n", fault_test_names[idx]);
    serial_flush();
    fault_trigger((fault_test_t)idx);
    return cli_error(CLI_ERR_EXEC, "fault '%s' did not trap", fault_test_names[idx]);
}

static const cli_cmd_t k_cmds[] = {
    { "fault last",  "",  "decode the last recorded fault",                  0U, 0U, fault_last },
    { "fault clear", "",  "forget the recorded fault",                       0U, 0U, fault_clear_cmd },
    { "fault test",  "<div0|undef|unaligned|bus|null|hard|stack>",
                          "trigger a fault on purpose (resets the board)",   1U, 1U, fault_test },
};

void cmd_fault_register(void)
{
    (void)cli_register(k_cmds, sizeof k_cmds / sizeof k_cmds[0]);
}
