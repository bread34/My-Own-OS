#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
extern void e9_putc(char c);
extern bool fbcon_ready(void);
extern void fbcon_putc(char c);
extern uint64_t irq_save(void);
extern void irq_restore(uint64_t flags);
extern void cli(void);
extern void halt_forever(void) __attribute__((noreturn));
struct sink {
    void (*put)(struct sink *s, char c);
    char *buf;      
    size_t cap;     
    size_t len;     
};
static void sink_console(struct sink *s, char c)
{
    (void)s;
    e9_putc(c);
    if (fbcon_ready())
        fbcon_putc(c);
}
static void sink_buffer(struct sink *s, char c)
{
    if (s->buf && s->len + 1 < s->cap)
        s->buf[s->len] = c;
    s->len++;
}
static void emit_pad(struct sink *s, char ch, int n)
{
    while (n-- > 0)
        s->put(s, ch);
}
static void emit_num(struct sink *s, uint64_t mag, bool neg, unsigned base, bool upper,
                     int width, bool zero, bool left)
{
    const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    char tmp[24];
    int n = 0;
    do {
        tmp[n++] = digits[mag % base];
        mag /= base;
    } while (mag != 0);
    int len = n + (neg ? 1 : 0);
    int padn = width > len ? width - len : 0;
    if (!left && !zero)
        emit_pad(s, ' ', padn);
    if (neg)
        s->put(s, '-');
    if (!left && zero)
        emit_pad(s, '0', padn);
    while (n > 0)
        s->put(s, tmp[--n]);
    if (left)
        emit_pad(s, ' ', padn);
}
static void emit_str(struct sink *s, const char *str, int width, bool left)
{
    int len = 0;
    while (str[len])
        len++;
    int padn = width > len ? width - len : 0;
    if (!left)
        emit_pad(s, ' ', padn);
    for (int i = 0; i < len; i++)
        s->put(s, str[i]);
    if (left)
        emit_pad(s, ' ', padn);
}
static void format(struct sink *s, const char *fmt, va_list ap)
{
    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            s->put(s, *fmt);
            continue;
        }
        fmt++;
        bool left = false, zero = false;
        for (;; fmt++) {
            if (*fmt == '-')
                left = true;
            else if (*fmt == '0')
                zero = true;
            else
                break;
        }
        int width = 0;
        while (*fmt >= '0' && *fmt <= '9')
            width = width * 10 + (*fmt++ - '0');
        bool is_long = false;      
        for (;; fmt++) {
            if (*fmt == 'l' || *fmt == 'z')
                is_long = true;
            else
                break;
        }
        char c = *fmt;
        if (c == '\0')
            break;
        switch (c) {
        case 'c':
            s->put(s, (char)va_arg(ap, int));
            break;
        case 's': {
            const char *str = va_arg(ap, const char *);
            emit_str(s, str ? str : "(null)", width, left);
            break;
        }
        case 'd':
        case 'i': {
            int64_t v = is_long ? (int64_t)va_arg(ap, long) : (int64_t)va_arg(ap, int);
            bool neg = v < 0;
            uint64_t mag = neg ? (uint64_t)0 - (uint64_t)v : (uint64_t)v;
            emit_num(s, mag, neg, 10, false, width, zero, left);
            break;
        }
        case 'u':
        case 'x':
        case 'X': {
            uint64_t v = is_long ? (uint64_t)va_arg(ap, unsigned long)
                                 : (uint64_t)va_arg(ap, unsigned int);
            unsigned base = (c == 'u') ? 10 : 16;
            emit_num(s, v, false, base, c == 'X', width, zero, left);
            break;
        }
        case 'p': {
            uint64_t v = (uint64_t)(uintptr_t)va_arg(ap, void *);
            s->put(s, '0');
            s->put(s, 'x');
            emit_num(s, v, false, 16, false, 16, true, false);
            break;
        }
        case '%':
            s->put(s, '%');
            break;
        default:
            s->put(s, '%');
            s->put(s, c);
            break;
        }
    }
}
int kvsnprintf(char *buf, size_t size, const char *fmt, va_list ap)
{
    struct sink s = { sink_buffer, buf, size, 0 };
    format(&s, fmt, ap);
    if (buf && size > 0)
        buf[s.len < size ? s.len : size - 1] = '\0';
    return (int)s.len;
}
int ksnprintf(char *buf, size_t size, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = kvsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return n;
}
static volatile int log_lock;
static void log_lock_acquire(void)
{
    while (__atomic_exchange_n(&log_lock, 1, __ATOMIC_ACQUIRE))
        __builtin_ia32_pause();
}
static void log_lock_release(void)
{
    __atomic_store_n(&log_lock, 0, __ATOMIC_RELEASE);
}
void kvlog(const char *fmt, va_list ap)
{
    struct sink s = { sink_console, NULL, 0, 0 };
    uint64_t flags = irq_save();
    log_lock_acquire();
    format(&s, fmt, ap);
    log_lock_release();
    irq_restore(flags);
}
void klog(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void klog(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    kvlog(fmt, ap);
    va_end(ap);
}
void kpanic(const char *fmt, ...) __attribute__((format(printf, 1, 2), noreturn));
void kpanic(const char *fmt, ...)
{
    struct sink s = { sink_console, NULL, 0, 0 };
    va_list ap;
    cli();
    log_lock = 0;
    emit_str(&s, "\n*** KERNEL PANIC: ", 0, false);
    va_start(ap, fmt);
    format(&s, fmt, ap);
    va_end(ap);
    emit_str(&s, " ***\n", 0, false);
    halt_forever();
}
