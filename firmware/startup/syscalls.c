/*
 * Minimal newlib system call stubs.
 *
 * There is no file system. These exist so newlib links cleanly; the stdio
 * functions we actually use (vsnprintf) never reach them. _sbrk is the only
 * real one: it grows the heap from 'end' (after .bss) and refuses to cross
 * into the region reserved for the main stack.
 */

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>

extern uint8_t end;              /* start of heap, from linker script */
extern uint8_t _estack;          /* top of RAM */
extern uint8_t _Min_Stack_Size;  /* linker symbol: its *address* is the value */

/* Prototypes keep -Wmissing-prototypes quiet; newlib calls these by name. */
void *_sbrk(ptrdiff_t incr);
int   _close(int fd);
int   _fstat(int fd, struct stat *st);
int   _isatty(int fd);
int   _lseek(int fd, int offset, int whence);
int   _read(int fd, char *buf, int len);
int   _write(int fd, const char *buf, int len);

static uint8_t *s_heap_end;

void *_sbrk(ptrdiff_t incr)
{
    const uint8_t *limit = &_estack - (uint32_t)&_Min_Stack_Size;

    if (s_heap_end == NULL) {
        s_heap_end = &end;
    }

    if (s_heap_end + incr > limit) {
        errno = ENOMEM;
        return (void *)-1;
    }

    uint8_t *prev = s_heap_end;
    s_heap_end += incr;
    return prev;
}

int _close(int fd)
{
    (void)fd;
    errno = EBADF;
    return -1;
}

int _fstat(int fd, struct stat *st)
{
    (void)fd;
    st->st_mode = S_IFCHR;      /* behave like a character device */
    return 0;
}

int _isatty(int fd)
{
    (void)fd;
    return 1;
}

int _lseek(int fd, int offset, int whence)
{
    (void)fd;
    (void)offset;
    (void)whence;
    return 0;
}

int _read(int fd, char *buf, int len)
{
    (void)fd;
    (void)buf;
    (void)len;
    errno = ENOSYS;
    return -1;
}

int _write(int fd, const char *buf, int len)
{
    (void)fd;
    (void)buf;
    (void)len;
    errno = ENOSYS;
    return -1;
}
