#include "cli_args.h"

#include <string.h>

/* Parse without range check. Written by hand instead of strtoul() so that
   "", "12abc", "-5" and values above 2^32-1 are all rejected explicitly
   (strtoul accepts a sign and saturates silently). */
static bool parse_u32_raw(const char *s, uint32_t *out)
{
    uint32_t base = 10U;
    uint32_t value = 0U;

    if (s == NULL || *s == '\0') {
        return false;
    }
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        base = 16U;
        s += 2;
        if (*s == '\0') {
            return false;
        }
    }

    for (; *s != '\0'; s++) {
        uint32_t digit;
        char c = *s;
        if (c >= '0' && c <= '9') {
            digit = (uint32_t)(c - '0');
        } else if (base == 16U && c >= 'a' && c <= 'f') {
            digit = (uint32_t)(c - 'a' + 10);
        } else if (base == 16U && c >= 'A' && c <= 'F') {
            digit = (uint32_t)(c - 'A' + 10);
        } else {
            return false;
        }
        /* value * base + digit must not exceed UINT32_MAX */
        if (value > (UINT32_MAX - digit) / base) {
            return false;
        }
        value = value * base + digit;
    }

    *out = value;
    return true;
}

bool cli_parse_u32(const char *s, uint32_t min, uint32_t max, uint32_t *out)
{
    uint32_t v;
    if (!parse_u32_raw(s, &v) || v < min || v > max) {
        return false;
    }
    *out = v;
    return true;
}

static bool str_ieq(const char *a, const char *b)
{
    for (; *a != '\0' && *b != '\0'; a++, b++) {
        char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a - 'A' + 'a') : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b - 'A' + 'a') : *b;
        if (ca != cb) {
            return false;
        }
    }
    return *a == *b;
}

bool cli_parse_choice(const char *s, const char *const choices[], size_t n, size_t *idx)
{
    for (size_t i = 0; i < n; i++) {
        if (str_ieq(s, choices[i])) {
            *idx = i;
            return true;
        }
    }
    return false;
}

cli_status_t cli_arg_u32(const char *name, const char *s,
                         uint32_t min, uint32_t max, uint32_t *out)
{
    uint32_t v;
    if (!parse_u32_raw(s, &v)) {
        return cli_error(CLI_ERR_ARG, "%s: '%s' is not a valid number", name, s);
    }
    if (v < min || v > max) {
        return cli_error(CLI_ERR_ARG, "%s must be %lu..%lu, got %lu", name,
                         (unsigned long)min, (unsigned long)max, (unsigned long)v);
    }
    *out = v;
    return CLI_OK;
}

cli_status_t cli_arg_choice(const char *name, const char *s,
                            const char *const choices[], size_t n, size_t *idx)
{
    if (cli_parse_choice(s, choices, n, idx)) {
        return CLI_OK;
    }

    char list[64];
    size_t pos = 0U;
    list[0] = '\0';
    for (size_t i = 0; i < n; i++) {
        size_t len = strlen(choices[i]);
        if (pos + len + 2U >= sizeof list) {
            break;
        }
        if (i > 0U) {
            list[pos++] = '|';
        }
        memcpy(&list[pos], choices[i], len);
        pos += len;
        list[pos] = '\0';
    }
    return cli_error(CLI_ERR_ARG, "%s: invalid value '%s' (expected %s)", name, s, list);
}
