#include "uniter/drivers.h"
#include "uniter/io.h"

#define COM1_PORT 0x3F8

static int g_serial_ok = 0;

int serial_init(void) {
    outb(COM1_PORT + 1, 0x00); /* Disable interrupts */
    outb(COM1_PORT + 3, 0x80); /* Enable DLAB */
    outb(COM1_PORT + 0, 0x03); /* 38400 baud divisor low */
    outb(COM1_PORT + 1, 0x00); /* divisor high */
    outb(COM1_PORT + 3, 0x03); /* 8N1 */
    outb(COM1_PORT + 2, 0xC7); /* Enable FIFO, clear, 14-byte threshold */
    outb(COM1_PORT + 4, 0x0B); /* IRQs enabled, RTS/DSR set */

    /* Loopback self-test */
    outb(COM1_PORT + 4, 0x1E);
    outb(COM1_PORT + 0, 0xAE);
    if (inb(COM1_PORT + 0) != 0xAE) {
        g_serial_ok = 0;
        return 0;
    }

    /* Normal operation */
    outb(COM1_PORT + 4, 0x0F);
    g_serial_ok = 1;
    return 1;
}

int serial_enabled(void) {
    return g_serial_ok;
}

void serial_putc(char c) {
    if (!g_serial_ok) return;
    if (c == '\n') {
        for (int i = 0; i < 100000 && !(inb(COM1_PORT + 5) & 0x20); ++i) {}
        outb(COM1_PORT, '\r');
    }
    for (int i = 0; i < 100000 && !(inb(COM1_PORT + 5) & 0x20); ++i) {}
    outb(COM1_PORT, (uint8_t)c);
}

void serial_puts(const char *s) {
    if (!s || !g_serial_ok) return;
    while (*s) serial_putc(*s++);
}

int serial_has_char(void) {
    if (!g_serial_ok) return 0;
    return (inb(COM1_PORT + 5) & 0x01) != 0;
}

char serial_getc_nonblock(void) {
    if (!serial_has_char()) return 0;
    char c = (char)inb(COM1_PORT);
    if (c == '\r') c = '\n';
    return c;
}
