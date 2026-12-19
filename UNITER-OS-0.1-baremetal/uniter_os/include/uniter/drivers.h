#ifndef UNITER_DRIVERS_H
#define UNITER_DRIVERS_H

#include <stddef.h>
#include <stdint.h>

/* VGA colors */
enum {
    VGA_BLACK         = 0,
    VGA_BLUE          = 1,
    VGA_GREEN         = 2,
    VGA_CYAN          = 3,
    VGA_RED           = 4,
    VGA_MAGENTA       = 5,
    VGA_BROWN         = 6,
    VGA_LIGHT_GREY    = 7,
    VGA_DARK_GREY     = 8,
    VGA_LIGHT_BLUE    = 9,
    VGA_LIGHT_GREEN   = 10,
    VGA_LIGHT_CYAN    = 11,
    VGA_LIGHT_RED     = 12,
    VGA_LIGHT_MAGENTA = 13,
    VGA_YELLOW        = 14,
    VGA_WHITE         = 15
};

/* VGA text mode (0xB8000, 80x25) */
void vga_init(void);
void vga_clear(void);
void vga_set_color(uint8_t fg, uint8_t bg);
uint8_t vga_get_color(void);
void vga_putc(char c);
void vga_puts(const char *s);

/* COM1 UART serial driver (0x3F8) */
int serial_init(void);
int serial_enabled(void);
void serial_putc(char c);
void serial_puts(const char *s);
int serial_has_char(void);
char serial_getc_nonblock(void);

/* PS/2 keyboard driver (IRQ1, port 0x60) */
void keyboard_init(void);
void keyboard_irq_handler(void);
int keyboard_has_char(void);
char keyboard_getc_nonblock(void);
int read_line_interactive(char *buf, size_t max_len);

/* CMOS Real-Time Clock (0x70/0x71) */
typedef struct {
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
} rtc_time_t;

uint8_t rtc_convert_hour_12_to_24(uint8_t hour_val, int is_pm);
void rtc_read(rtc_time_t *out);

/* PCI configuration space scanner (0xCF8/0xCFC) */
typedef struct {
    uint8_t bus;
    uint8_t slot;
    uint8_t func;
    uint16_t vendor_id;
    uint16_t device_id;
    uint8_t class_code;
    uint8_t subclass;
    uint8_t prog_if;
} pci_device_t;

size_t pci_scan(pci_device_t *out, size_t max_devices);
const char *pci_class_name(uint8_t class_code);

#endif
