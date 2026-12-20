#include <stddef.h>
#include <stdint.h>
extern void outb(uint16_t port, uint8_t val);
extern uint8_t inb(uint16_t port);
#define E9_PORT 0xE9
void e9_putc(char c)
{
    outb(E9_PORT, (uint8_t)c);
}
void e9_write(const char *s, size_t n)
{
    for (size_t i = 0; i < n; i++)
        e9_putc(s[i]);
}
void e9_puts(const char *s)
{
    while (*s)
        e9_putc(*s++);
}
int e9_present(void)
{
    return inb(E9_PORT) == 0xE9;
}
