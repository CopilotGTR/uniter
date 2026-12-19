#include "uniter/drivers.h"
#include "uniter/io.h"

#define VGA_MEM   ((volatile uint16_t *)0xB8000)
#define VGA_COLS  80
#define VGA_ROWS  25

static size_t g_row = 0;
static size_t g_col = 0;
static uint8_t g_color = (VGA_BLACK << 4) | VGA_LIGHT_GREY;

static void vga_update_cursor(void) {
    uint16_t pos = (uint16_t)(g_row * VGA_COLS + g_col);
    outb(0x3D4, 0x0F);
    outb(0x3D5, (uint8_t)(pos & 0xFF));
    outb(0x3D4, 0x0E);
    outb(0x3D5, (uint8_t)((pos >> 8) & 0xFF));
}

static void vga_scroll(void) {
    if (g_row < VGA_ROWS) return;
    uint16_t blank = (uint16_t)(' ' | ((uint16_t)g_color << 8));
    for (size_t r = 1; r < VGA_ROWS; ++r) {
        for (size_t c = 0; c < VGA_COLS; ++c) {
            VGA_MEM[(r - 1) * VGA_COLS + c] = VGA_MEM[r * VGA_COLS + c];
        }
    }
    for (size_t c = 0; c < VGA_COLS; ++c) {
        VGA_MEM[(VGA_ROWS - 1) * VGA_COLS + c] = blank;
    }
    g_row = VGA_ROWS - 1;
}

void vga_init(void) {
    /* Enable hardware cursor (scanlines 13..15) */
    outb(0x3D4, 0x0A);
    outb(0x3D5, (uint8_t)((inb(0x3D5) & 0xC0) | 13));
    outb(0x3D4, 0x0B);
    outb(0x3D5, (uint8_t)((inb(0x3D5) & 0xE0) | 15));
    g_color = (VGA_BLACK << 4) | VGA_LIGHT_GREY;
    vga_clear();
}

void vga_set_color(uint8_t fg, uint8_t bg) {
    g_color = (uint8_t)(((bg & 0x0F) << 4) | (fg & 0x0F));
}

uint8_t vga_get_color(void) {
    return g_color;
}

void vga_clear(void) {
    uint16_t blank = (uint16_t)(' ' | ((uint16_t)g_color << 8));
    for (size_t i = 0; i < VGA_COLS * VGA_ROWS; ++i) {
        VGA_MEM[i] = blank;
    }
    g_row = 0;
    g_col = 0;
    vga_update_cursor();
}

void vga_putc(char c) {
    if (c == '\r') {
        g_col = 0;
    } else if (c == '\n') {
        g_col = 0;
        g_row++;
        vga_scroll();
    } else if (c == '\b') {
        if (g_col > 0) {
            g_col--;
            VGA_MEM[g_row * VGA_COLS + g_col] = (uint16_t)(' ' | ((uint16_t)g_color << 8));
        }
    } else if (c == '\t') {
        size_t next = (g_col + 4) & ~3UL;
        if (next >= VGA_COLS) {
            g_col = 0;
            g_row++;
            vga_scroll();
        } else {
            while (g_col < next) {
                VGA_MEM[g_row * VGA_COLS + g_col] = (uint16_t)(' ' | ((uint16_t)g_color << 8));
                g_col++;
            }
        }
    } else {
        VGA_MEM[g_row * VGA_COLS + g_col] = (uint16_t)((unsigned char)c | ((uint16_t)g_color << 8));
        g_col++;
        if (g_col >= VGA_COLS) {
            g_col = 0;
            g_row++;
            vga_scroll();
        }
    }
    vga_update_cursor();
}

void vga_puts(const char *s) {
    if (!s) return;
    while (*s) vga_putc(*s++);
}
