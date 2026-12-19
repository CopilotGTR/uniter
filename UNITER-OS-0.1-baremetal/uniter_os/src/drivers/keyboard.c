#include "uniter/drivers.h"
#include "uniter/arch.h"
#include "uniter/io.h"
#include "uniter/kstring.h"

#define KBD_BUF_SIZE 128
#define HISTORY_SIZE 8
#define HISTORY_LEN  128

static volatile char g_kbd_buf[KBD_BUF_SIZE];
static volatile size_t g_head = 0;
static volatile size_t g_tail = 0;

static int g_shift = 0;
static int g_ctrl = 0;
static int g_caps = 0;

static char g_history[HISTORY_SIZE][HISTORY_LEN];
static size_t g_history_count = 0;

static const char scancode_normal[128] = {
    0,  27, '1','2','3','4','5','6','7','8','9','0','-','=','\b',
    '\t','q','w','e','r','t','y','u','i','o','p','[',']','\n',
    0,   'a','s','d','f','g','h','j','k','l',';','\'','`',
    0,  '\\','z','x','c','v','b','n','m',',','.','/', 0,
    '*', 0, ' ', 0,
    0,0,0,0,0,0,0,0,0,0, /* F1-F10 */
    0,0,0,0,0,'-',0,0,0,'+',0,0,0,0,0,0,0,0,0,0,0
};

static const char scancode_shift[128] = {
    0,  27, '!','@','#','$','%','^','&','*','(',')','_','+','\b',
    '\t','Q','W','E','R','T','Y','U','I','O','P','{','}','\n',
    0,   'A','S','D','F','G','H','J','K','L',':','"','~',
    0,   '|','Z','X','C','V','B','N','M','<','>','?', 0,
    '*', 0, ' ', 0,
    0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,'-',0,0,0,'+',0,0,0,0,0,0,0,0,0,0,0
};

static void kbd_push(char c) {
    size_t next = (g_head + 1) % KBD_BUF_SIZE;
    if (next != g_tail) {
        g_kbd_buf[g_head] = c;
        g_head = next;
    }
}

static void kbd_irq(interrupt_frame_t *frame) {
    (void)frame;
    uint8_t sc = inb(0x60);

    if (sc == 0x2A || sc == 0x36) { g_shift = 1; return; }
    if (sc == 0xAA || sc == 0xB6) { g_shift = 0; return; }
    if (sc == 0x1D) { g_ctrl = 1; return; }
    if (sc == 0x9D) { g_ctrl = 0; return; }
    if (sc == 0x3A) { g_caps = !g_caps; return; }

    /* Ignore key releases and extended prefixes */
    if (sc & 0x80) return;
    if (sc == 0xE0) return;

    char ch = g_shift ? scancode_shift[sc] : scancode_normal[sc];
    if (ch == 0) return;

    if (g_caps && ch >= 'a' && ch <= 'z') ch = (char)(ch - ('a' - 'A'));
    else if (g_caps && ch >= 'A' && ch <= 'Z') ch = (char)(ch + ('a' - 'A'));

    if (g_ctrl && (ch == 'l' || ch == 'L')) {
        kbd_push(0x0C); /* Ctrl+L clear screen */
        return;
    }

    kbd_push(ch);
}

void keyboard_init(void) {
    g_head = 0;
    g_tail = 0;
    g_shift = 0;
    g_ctrl = 0;
    g_caps = 0;
    irq_register(1, kbd_irq);
    /* Drain any stale byte in PS/2 output buffer */
    for (int i = 0; i < 16 && (inb(0x64) & 0x01); ++i) {
        (void)inb(0x60);
    }
}

void keyboard_irq_handler(void) {
    kbd_irq(0);
}

int keyboard_has_char(void) {
    return g_head != g_tail;
}

char keyboard_getc_nonblock(void) {
    if (g_head == g_tail) return 0;
    char c = g_kbd_buf[g_tail];
    g_tail = (g_tail + 1) % KBD_BUF_SIZE;
    return c;
}

static void history_add(const char *line) {
    if (!line || line[0] == '\0') return;
    if (g_history_count > 0 && kstrcmp(g_history[0], line) == 0) return;
    size_t limit = (g_history_count < HISTORY_SIZE) ? g_history_count : (HISTORY_SIZE - 1);
    for (size_t i = limit; i > 0; --i) {
        kstrncpy(g_history[i], g_history[i - 1], HISTORY_LEN - 1);
        g_history[i][HISTORY_LEN - 1] = '\0';
    }
    kstrncpy(g_history[0], line, HISTORY_LEN - 1);
    g_history[0][HISTORY_LEN - 1] = '\0';
    if (g_history_count < HISTORY_SIZE) g_history_count++;
}

int read_line_interactive(char *buf, size_t max_len) {
    if (!buf || max_len < 2) return 0;
    size_t len = 0;
    buf[0] = '\0';

    for (;;) {
        char c = 0;
        if (keyboard_has_char()) {
            c = keyboard_getc_nonblock();
        } else if (serial_has_char()) {
            c = serial_getc_nonblock();
        } else {
            cpu_hlt();
            continue;
        }

        if (c == 0x0C) { /* Ctrl+L */
            vga_clear();
            buf[len] = '\0';
            kputs("D:> ");
            kputs(buf);
            continue;
        }

        if (c == '\n') {
            kputc('\n');
            buf[len] = '\0';
            history_add(buf);
            return 1;
        }

        if (c == '\b' || c == 0x7F) {
            if (len > 0) {
                len--;
                buf[len] = '\0';
                kputs("\b \b");
            }
            continue;
        }

        if (c >= 32 && c <= 126 && len + 1 < max_len) {
            buf[len++] = c;
            buf[len] = '\0';
            kputc(c);
        }
    }
}
