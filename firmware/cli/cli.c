#include "cli.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    const cli_cmd_t *cmds;
    size_t           count;
} cli_table_t;

static cli_table_t  s_tables[CLI_MAX_TABLES];
static size_t       s_num_tables;
static cli_output_t s_out;
static char         s_line[CLI_LINE_MAX + 1U];     /* tokenised in place */

/* ------------------------------------------------------------------------ */
/* Output                                                                   */
/* ------------------------------------------------------------------------ */

static void out_raw(const char *s, size_t len)
{
    if (s_out != NULL) {
        s_out(s, len);
    }
}

void cli_puts(const char *s)
{
    out_raw(s, strlen(s));
}

static void out_vprintf(const char *fmt, va_list ap)
{
    char buf[192];
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    if (n < 0) {
        return;
    }
    if ((size_t)n >= sizeof buf) {
        n = (int)(sizeof buf - 1U);
    }
    out_raw(buf, (size_t)n);
}

void cli_printf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    out_vprintf(fmt, ap);
    va_end(ap);
}

cli_status_t cli_error(cli_status_t code, const char *fmt, ...)
{
    va_list ap;
    cli_printf("ERR %d: ", (int)code);
    va_start(ap, fmt);
    out_vprintf(fmt, ap);
    va_end(ap);
    cli_puts("\r\n");
    return code;
}

/* ------------------------------------------------------------------------ */
/* Tokenizer                                                                */
/* ------------------------------------------------------------------------ */

static bool is_space(char c)
{
    return c == ' ' || c == '\t';
}

int cli_tokenize(char *buf, char *argv[], int max_args)
{
    int argc = 0;
    char *rd = buf;

    for (;;) {
        while (is_space(*rd)) {
            rd++;
        }
        if (*rd == '\0') {
            return argc;
        }
        if (argc >= max_args) {
            return CLI_TOK_ERR_TOO_MANY;
        }

        /* Copy the token onto itself, dropping quotes and escapes. The
           write pointer never overtakes the read pointer, so this is safe
           in place. */
        char *wr = rd;
        argv[argc++] = wr;

        if (*rd == '"') {
            rd++;
            for (;;) {
                if (*rd == '\0') {
                    return CLI_TOK_ERR_QUOTE;
                }
                if (*rd == '"') {
                    rd++;
                    break;
                }
                if (*rd == '\\' && (rd[1] == '"' || rd[1] == '\\')) {
                    rd++;
                }
                *wr++ = *rd++;
            }
        }
        /* Unquoted characters (or ones following a closing quote, as in
           "ab"cd -> abcd) run up to the next separator. */
        while (*rd != '\0' && !is_space(*rd)) {
            *wr++ = *rd++;
        }

        bool end = (*rd == '\0');
        *wr = '\0';
        if (end) {
            return argc;
        }
        rd++;   /* skip the separator (it may have been overwritten by wr) */
    }
}

/* ------------------------------------------------------------------------ */
/* Lookup                                                                   */
/* ------------------------------------------------------------------------ */

static char lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

/* Compare one word of a command name (ends at ' ' or '\0') with a token. */
static bool word_eq(const char *word, const char *tok)
{
    while (*word != '\0' && *word != ' ') {
        if (lower(*word) != lower(*tok)) {
            return false;
        }
        word++;
        tok++;
    }
    return *tok == '\0';
}

static const char *next_word(const char *w)
{
    while (*w != '\0' && *w != ' ') {
        w++;
    }
    while (*w == ' ') {
        w++;
    }
    return w;
}

/* Number of words in name if all of them match argv[0..], else 0. */
static int match_words(const char *name, int argc, char *argv[])
{
    int i = 0;
    for (const char *w = name; *w != '\0'; w = next_word(w)) {
        if (i >= argc || !word_eq(w, argv[i])) {
            return 0;
        }
        i++;
    }
    return i;
}

static bool is_group(const char *tok)
{
    for (size_t t = 0; t < s_num_tables; t++) {
        for (size_t i = 0; i < s_tables[t].count; i++) {
            const char *name = s_tables[t].cmds[i].name;
            if (word_eq(name, tok) && *next_word(name) != '\0') {
                return true;
            }
        }
    }
    return false;
}

static void list_subcommands(const char *group)
{
    cli_printf("  subcommands of '%s':", group);
    for (size_t t = 0; t < s_num_tables; t++) {
        for (size_t i = 0; i < s_tables[t].count; i++) {
            const char *name = s_tables[t].cmds[i].name;
            if (word_eq(name, group) && *next_word(name) != '\0') {
                cli_printf(" %s", next_word(name));
            }
        }
    }
    cli_puts("\r\n");
}

/* ------------------------------------------------------------------------ */
/* Dispatcher                                                               */
/* ------------------------------------------------------------------------ */

cli_status_t cli_execute(const char *line)
{
    char *argv[CLI_MAX_ARGS];

    if (strlen(line) > CLI_LINE_MAX) {
        return cli_error(CLI_ERR_PARSE, "line too long (max %u chars)", (unsigned)CLI_LINE_MAX);
    }
    strcpy(s_line, line);

    int argc = cli_tokenize(s_line, argv, (int)CLI_MAX_ARGS);
    if (argc == CLI_TOK_ERR_QUOTE) {
        return cli_error(CLI_ERR_PARSE, "unterminated quote");
    }
    if (argc == CLI_TOK_ERR_TOO_MANY) {
        return cli_error(CLI_ERR_PARSE, "too many arguments (max %u words)", (unsigned)CLI_MAX_ARGS);
    }
    if (argc == 0) {
        return CLI_OK;
    }

    /* Longest match wins, so "serial mode" beats a hypothetical "serial". */
    const cli_cmd_t *best = NULL;
    int best_words = 0;
    for (size_t t = 0; t < s_num_tables; t++) {
        for (size_t i = 0; i < s_tables[t].count; i++) {
            int w = match_words(s_tables[t].cmds[i].name, argc, argv);
            if (w > best_words) {
                best = &s_tables[t].cmds[i];
                best_words = w;
            }
        }
    }

    if (best == NULL) {
        if (is_group(argv[0])) {
            cli_status_t st = (argc == 1)
                ? cli_error(CLI_ERR_UNKNOWN, "'%s' needs a subcommand", argv[0])
                : cli_error(CLI_ERR_UNKNOWN, "unknown subcommand '%s' for '%s'", argv[1], argv[0]);
            list_subcommands(argv[0]);
            return st;
        }
        return cli_error(CLI_ERR_UNKNOWN, "unknown command '%s' (type 'help')", argv[0]);
    }

    int nargs = argc - best_words;
    if (nargs < best->min_args ||
        (best->max_args != CLI_ARGS_ANY && nargs > best->max_args)) {
        return cli_error(CLI_ERR_ARGC, "%s arguments. usage: %s %s",
                         nargs < best->min_args ? "missing" : "too many",
                         best->name, best->usage);
    }

    return best->handler(nargs, &argv[best_words]);
}

/* ------------------------------------------------------------------------ */
/* Built-in: help                                                           */
/* ------------------------------------------------------------------------ */

#define HELP_COL 30U

static void print_cmd_line(const cli_cmd_t *c)
{
    char syn[64];
    int n = snprintf(syn, sizeof syn, "%s %s", c->name, c->usage);
    if (n < 0) {
        return;
    }
    cli_printf("  %-*s %s\r\n", (int)HELP_COL, syn, c->help);
}

/* True if all words in argv prefix-match the start of name. */
static bool name_has_prefix(const char *name, int argc, char *argv[])
{
    const char *w = name;
    for (int i = 0; i < argc; i++) {
        if (*w == '\0' || !word_eq(w, argv[i])) {
            return false;
        }
        w = next_word(w);
    }
    return true;
}

static cli_status_t cmd_help(int argc, char *argv[])
{
    unsigned shown = 0U;

    for (size_t t = 0; t < s_num_tables; t++) {
        for (size_t i = 0; i < s_tables[t].count; i++) {
            const cli_cmd_t *c = &s_tables[t].cmds[i];
            if (argc == 0 || name_has_prefix(c->name, argc, argv)) {
                print_cmd_line(c);
                shown++;
            }
        }
    }

    if (shown == 0U) {
        return cli_error(CLI_ERR_UNKNOWN, "no command matches '%s'", argv[0]);
    }
    if (argc == 0) {
        cli_puts("  <...> required, [...] optional. Errors are reported as 'ERR <code>: <text>'.\r\n");
    }
    return CLI_OK;
}

static const cli_cmd_t k_builtin[] = {
    { "help", "[command]", "list commands, or the ones starting with [command]",
      0U, CLI_ARGS_ANY, cmd_help },
};

/* ------------------------------------------------------------------------ */
/* Setup                                                                    */
/* ------------------------------------------------------------------------ */

void cli_init(cli_output_t out)
{
    s_out = out;
    s_num_tables = 0U;
    (void)cli_register(k_builtin, sizeof k_builtin / sizeof k_builtin[0]);
}

cli_output_t cli_set_output(cli_output_t out)
{
    cli_output_t prev = s_out;
    s_out = out;
    return prev;
}

bool cli_register(const cli_cmd_t *table, size_t count)
{
    if (s_num_tables >= CLI_MAX_TABLES || table == NULL || count == 0U) {
        return false;
    }
    s_tables[s_num_tables].cmds = table;
    s_tables[s_num_tables].count = count;
    s_num_tables++;
    return true;
}
