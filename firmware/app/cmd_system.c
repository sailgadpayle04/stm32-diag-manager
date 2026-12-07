/* System-level commands. More (info, uptime, statistics) arrive in Module 5. */

#include "commands.h"

#include "cli.h"
#include "rcc.h"
#include "serial.h"
#include "stm32f4xx.h"
#include "version.h"

static cli_status_t system_clocks(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    cli_printf("SYSCLK %lu Hz (%s)\r\n", (unsigned long)rcc_get_sysclk(), rcc_sysclk_source_str());
    cli_printf("HCLK   %lu Hz\r\n", (unsigned long)rcc_get_hclk());
    cli_printf("PCLK1  %lu Hz\r\n", (unsigned long)rcc_get_pclk1());
    cli_printf("PCLK2  %lu Hz\r\n", (unsigned long)rcc_get_pclk2());
    return CLI_OK;
}

static cli_status_t system_version(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    cli_puts(FW_NAME " v" FW_VERSION ", built " __DATE__ " " __TIME__ "\r\n");
    return CLI_OK;
}

/* SYSRESETREQ in AIRCR: the core asks the reset controller for a system
   reset. Writes need VECTKEY; keep the PRIGROUP field. */
static void __attribute__((noreturn)) request_system_reset(void)
{
    __DSB();                        /* finish outstanding memory accesses */
    SCB->AIRCR = (0x05FAUL << SCB_AIRCR_VECTKEY_Pos)
               | (SCB->AIRCR & SCB_AIRCR_PRIGROUP_Msk)
               | SCB_AIRCR_SYSRESETREQ_Msk;
    __DSB();
    for (;;) {
        /* reset takes a few cycles to assert */
    }
}

static cli_status_t system_reset(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    cli_puts("resetting...\r\n");
    serial_flush();                 /* make sure the message leaves the pin */
    request_system_reset();
}

static const cli_cmd_t k_cmds[] = {
    { "system clocks",  "", "show the clock tree frequencies",   0U, 0U, system_clocks },
    { "system version", "", "show firmware version and build",   0U, 0U, system_version },
    { "system reset",   "", "controlled software reset",         0U, 0U, system_reset },
};

void cmd_system_register(void)
{
    (void)cli_register(k_cmds, sizeof k_cmds / sizeof k_cmds[0]);
}
