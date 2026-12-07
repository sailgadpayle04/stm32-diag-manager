# Module 4: Command-line interface

Goal: replace the `strcmp` chain in `main.c` with a proper command engine
(tokenizer, table-driven dispatcher, argument validation, consistent
errors), so later modules can add commands without touching the engine.

Files: `cli/cli.c`, `cli/cli_args.c`, `app/cmd_*.c`, `app/led_ctrl.c`,
`app/console.c` (history), `app/selftest.c`

## 1. Processing pipeline

```
 serial RX ring
      |
 console_poll_line()      line editing, CR/LF, backspace, Ctrl-C,
      |                   arrow-key history (escape-sequence state machine)
      v
 cli_execute(line)
   1. copy to private buffer (max 96 chars)       -> ERR 5 line too long
   2. cli_tokenize() -> argv[]                    -> ERR 5 unterminated quote / too many words
   3. longest-match lookup over all tables        -> ERR 1 unknown command / subcommand
   4. argument count check (min/max per command)  -> ERR 2 + usage
   5. handler(argc, argv)  (only its own args)    -> ERR 3 bad value, ERR 4 failed
```

## 2. Command tables

Each module owns a `const` table and registers it at start-up:

```c
static const cli_cmd_t k_cmds[] = {
    /* name           usage           help                         min max handler   */
    { "serial mode",  "<poll|irq|dma>", "switch serial transport",  1,  1,  serial_mode },
    ...
};
void cmd_serial_register(void) { cli_register(k_cmds, ARRAY_SIZE(k_cmds)); }
```

- Tables are `const`, so they sit in flash and cost no RAM. The registry
  only stores a pointer and a count per table (8 tables max).
- **Multi-word names** create groups (`led on`, `led blink`). The lookup
  takes the entry that matches the most words, so a handler never sees its
  own command words.
- Matching is **case-insensitive** (`LED STATUS` works). Prefixes are not
  accepted (`ser stat` fails), because that is safer for a control
  interface.
- Typing just a group name (`led`), or a group with a bad subcommand,
  lists the valid subcommands instead of printing a bare "unknown".

## 3. Tokenizer

`cli_tokenize()` splits the buffer **in place**. It writes `'\0'`
terminators into the buffer and stores pointers in `argv[]`, so it needs
no allocation and no extra copy.

| Input | Tokens |
|---|---|
| `  led   blink\t200  ` | `led` `blink` `200` |
| `debug echo "a b" c` | `debug` `echo` `a b` `c` |
| `x "q\"t" "\\"` | `x` `q"t` `\` |
| `"ab"cd` | `abcd` |
| `echo "oops` | error: unterminated quote |

Quoted strings can contain spaces, with `\"` and `\\` as escapes. Removing
quotes and escapes makes the token shorter, so the write pointer never
passes the read pointer, and the copy can safely happen in the same buffer.

## 4. Argument validation (`cli/cli_args.c`)

| Helper | Accepts | Rejects |
|---|---|---|
| `cli_parse_u32(s, min, max)` | `42`, `0x1F`, `0XfF`, `4294967295` | `""`, `0x`, `12a`, `-5`, `4294967296` (overflow), out of range |
| `cli_parse_choice(s, list)` | exact keyword, any case | prefixes, unknown words |

`strtoul()` isn't used because it accepts a leading sign and whitespace,
stops quietly at the first bad character, and saturates on overflow
instead of failing. The hand-written parser checks
`value > (UINT32_MAX - digit) / base` before every multiply.

The `cli_arg_*` wrappers print the standard error line, so a handler stays
short:

```c
uint32_t period;
cli_status_t st = cli_arg_u32("period_ms", argv[0], 50, 5000, &period);
if (st != CLI_OK) return st;
```

## 5. Error format

Every failure is exactly one line, `ERR <code>: <message>`, which the
Python monitor (Module 7) can detect reliably:

| Code | Meaning | Example |
|---|---|---|
| 1 | unknown command / subcommand | `ERR 1: unknown subcommand 'sparkle' for 'led'` |
| 2 | wrong number of arguments | `ERR 2: too many arguments. usage: led blink [period_ms]` |
| 3 | invalid argument value | `ERR 3: period_ms must be 50..5000, got 10` |
| 4 | execution failed | `ERR 4: selftest failed` |
| 5 | parse error | `ERR 5: unterminated quote` |

## 6. Console history

The last 8 lines can be recalled with ↑/↓. Terminals send arrow keys as
escape sequences (`ESC [ A` / `ESC [ B`, or `ESC O A` on some). A
three-state machine handles them:

```
IDLE --0x1B--> GOT_ESC --'[' or 'O'--> GOT_CSI --'A'--> history older
  ^               |                        |  --'B'--> history newer
  |  other char   |                        |  digits/';' stay (ESC [ 1 ; 5 A)
  +---------------+------------------------+  any other final byte: ignored
```

Without it, pressing an arrow key would insert `[A` into the line. Empty
lines and repeats of the previous line aren't stored.

## 7. Command set (v0.4.0)

```
help [command]                 led on | off | toggle | status
led blink [period_ms]          button
system clocks | version | reset
serial status | mode <poll|irq|dma> | reset
debug loopdelay [ms] | txtest <bytes> | selftest | echo [args...]
```

`system reset` sends its reply, waits for it to leave the pin
(`serial_flush`), then writes `SCB->AIRCR = VECTKEY | PRIGROUP |
SYSRESETREQ`. After reboot the banner reports "software" as the reset cause.

Module 3's command names moved into groups: `serial` became `serial status`,
and `loopdelay` / `txtest` / `selftest` became `debug …`.

## 8. Verification (on the board)

- [x] `debug selftest`: 100/100 checks pass (58 ring buffer + 42 CLI:
      tokenizer, number/choice parsing, dispatcher error codes via a
      captured output sink)
- [x] Every error code triggered by hand with the expected text (see test log)
- [x] `led blink 0x12C` → 300 ms (hex accepted)
- [x] ↑ ↑ Enter re-runs the command from two lines back; ←/→ are swallowed
- [x] `system reset` → banner shows reset cause "software"
- [x] Module 3 stress test still passes (irq/dma 6/6, poll loses data)

## 9. Exercises

1. Add tab completion: on TAB, complete the current word if exactly one
   command name matches, otherwise list the candidates.
2. Add a `repeat <n> <command...>` command that re-runs another command
   through `cli_execute()`. What goes wrong with the shared `s_line` buffer,
   and how do you fix it?
3. Make a handler measure its own run time with SysTick and print it when a
   `-t` flag is given. Where should that flag be parsed: in the engine or in
   the handler?
4. Why are the command tables `const`? Check in the map file which section
   `k_cmds` ends up in, with and without `const`.
5. Change `CLI_MAX_ARGS` to 4 and find which existing command can no longer
   be used with all its arguments.
