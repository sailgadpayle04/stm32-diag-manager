#ifndef CLI_ARGS_H
#define CLI_ARGS_H

/*
 * Argument validation for command handlers.
 *
 * The cli_parse_* functions only answer "valid or not". The cli_arg_*
 * wrappers also print a standard ERR line naming the argument, so a handler
 * can simply do:
 *
 *     uint32_t ms;
 *     cli_status_t st = cli_arg_u32("period_ms", argv[0], 50, 5000, &ms);
 *     if (st != CLI_OK) return st;
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cli.h"

/* Decimal or 0x-prefixed hex. Whole string must be a number, no sign, no
   overflow, and min <= value <= max. */
bool cli_parse_u32(const char *s, uint32_t min, uint32_t max, uint32_t *out);

/* Case-insensitive match against a list of keywords. */
bool cli_parse_choice(const char *s, const char *const choices[], size_t n, size_t *idx);

cli_status_t cli_arg_u32(const char *name, const char *s,
                         uint32_t min, uint32_t max, uint32_t *out);
cli_status_t cli_arg_choice(const char *name, const char *s,
                            const char *const choices[], size_t n, size_t *idx);

#endif /* CLI_ARGS_H */
