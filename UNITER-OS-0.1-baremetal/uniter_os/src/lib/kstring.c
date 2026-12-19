#include "uniter/kstring.h"
#include "uniter/drivers.h"

void *kmemcpy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; ++i) d[i] = s[i];
    return dst;
}

void *kmemset(void *dst, int c, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    for (size_t i = 0; i < n; ++i) d[i] = (uint8_t)c;
    return dst;
}

void *kmemmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d < s) {
        for (size_t i = 0; i < n; ++i) d[i] = s[i];
    } else if (d > s) {
        for (size_t i = n; i > 0; --i) d[i - 1] = s[i - 1];
    }
    return dst;
}

size_t kstrlen(const char *s) {
    size_t n = 0;
    while (s && s[n]) ++n;
    return n;
}

int kstrcmp(const char *a, const char *b) {
    while (*a && *a == *b) {
        ++a; ++b;
    }
    return (unsigned char)*a - (unsigned char)*b;
}

int kstrncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        if (a[i] != b[i] || a[i] == '\0') {
            return (unsigned char)a[i] - (unsigned char)b[i];
        }
    }
    return 0;
}

char ktolower(char c) {
    if (c >= 'A' && c <= 'Z') return (char)(c + ('a' - 'A'));
    return c;
}

char ktoupper(char c) {
    if (c >= 'a' && c <= 'z') return (char)(c - ('a' - 'A'));
    return c;
}

int kstrcasecmp(const char *a, const char *b) {
    while (*a && ktolower(*a) == ktolower(*b)) {
        ++a; ++b;
    }
    return (unsigned char)ktolower(*a) - (unsigned char)ktolower(*b);
}

char *kstrcpy(char *dst, const char *src) {
    char *p = dst;
    while ((*p++ = *src++) != '\0') {}
    return dst;
}

char *kstrncpy(char *dst, const char *src, size_t n) {
    size_t i = 0;
    for (; i < n && src[i] != '\0'; ++i) dst[i] = src[i];
    for (; i < n; ++i) dst[i] = '\0';
    return dst;
}

int kisspace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

int kisdigit(char c) {
    return c >= '0' && c <= '9';
}

const char *ktrim_left(const char *s) {
    while (s && *s && kisspace(*s)) ++s;
    return s;
}

void ktrim_right(char *s) {
    size_t len = kstrlen(s);
    while (len > 0 && kisspace(s[len - 1])) {
        s[--len] = '\0';
    }
}

int kparse_i64(const char *s, int64_t *out, const char **end_ptr) {
    const char *p = ktrim_left(s);
    int neg = 0;
    if (*p == '-') { neg = 1; ++p; }
    else if (*p == '+') { ++p; }

    if (!kisdigit(*p)) return 0;

    uint64_t acc = 0;
    while (kisdigit(*p)) {
        uint64_t d = (uint64_t)(*p - '0');
        if (acc > (9223372036854775807ULL - d) / 10ULL) {
            if (!neg || acc > (9223372036854775808ULL - d) / 10ULL) {
                return -1; /* overflow */
            }
        }
        acc = acc * 10ULL + d;
        ++p;
    }

    if (out) *out = neg ? -(int64_t)acc : (int64_t)acc;
    if (end_ptr) *end_ptr = p;
    return 1;
}

int kparse_u64_hex(const char *s, uint64_t *out) {
    const char *p = ktrim_left(s);
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    if (*p == '\0') return 0;

    uint64_t acc = 0;
    int digits = 0;
    while (*p) {
        char c = *p;
        uint64_t v;
        if (c >= '0' && c <= '9') v = (uint64_t)(c - '0');
        else if (c >= 'a' && c <= 'f') v = (uint64_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v = (uint64_t)(c - 'A' + 10);
        else break;
        acc = (acc << 4) | v;
        ++digits;
        ++p;
    }
    if (digits == 0) return 0;
    if (out) *out = acc;
    return 1;
}

static void put_ch(char *buf, size_t size, size_t *pos, char c) {
    if (*pos + 1 < size) {
        buf[*pos] = c;
    }
    (*pos)++;
}

static void put_str(char *buf, size_t size, size_t *pos, const char *s) {
    if (!s) s = "(null)";
    while (*s) put_ch(buf, size, pos, *s++);
}

static void put_uint(char *buf, size_t size, size_t *pos, uint64_t val,
                     unsigned base, int upper, int width, char pad) {
    const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    char tmp[32];
    int len = 0;
    if (val == 0) {
        tmp[len++] = '0';
    } else {
        while (val > 0) {
            tmp[len++] = digits[val % base];
            val /= base;
        }
    }
    while (len < width) {
        tmp[len++] = pad;
    }
    while (len > 0) {
        put_ch(buf, size, pos, tmp[--len]);
    }
}

int kvsnprintf(char *buf, size_t size, const char *fmt, va_list ap) {
    size_t pos = 0;
    for (const char *p = fmt; *p; ++p) {
        if (*p != '%') {
            put_ch(buf, size, &pos, *p);
            continue;
        }
        ++p;
        char pad = ' ';
        int width = 0;
        if (*p == '0') {
            pad = '0';
            ++p;
        }
        while (kisdigit(*p)) {
            width = width * 10 + (*p - '0');
            ++p;
        }
        int is_long = 0;
        while (*p == 'l') {
            is_long++;
            ++p;
        }
        switch (*p) {
            case 's':
                put_str(buf, size, &pos, va_arg(ap, const char *));
                break;
            case 'c':
                put_ch(buf, size, &pos, (char)va_arg(ap, int));
                break;
            case 'd':
            case 'i': {
                int64_t v = (is_long >= 1) ? va_arg(ap, int64_t) : (int64_t)va_arg(ap, int);
                if (v < 0) {
                    put_ch(buf, size, &pos, '-');
                    put_uint(buf, size, &pos, (uint64_t)(-(v + 1)) + 1ULL, 10, 0, width > 0 ? width - 1 : 0, pad);
                } else {
                    put_uint(buf, size, &pos, (uint64_t)v, 10, 0, width, pad);
                }
                break;
            }
            case 'u': {
                uint64_t v = (is_long >= 1) ? va_arg(ap, uint64_t) : (uint64_t)va_arg(ap, unsigned int);
                put_uint(buf, size, &pos, v, 10, 0, width, pad);
                break;
            }
            case 'x': {
                uint64_t v = (is_long >= 1) ? va_arg(ap, uint64_t) : (uint64_t)va_arg(ap, unsigned int);
                put_uint(buf, size, &pos, v, 16, 0, width, pad);
                break;
            }
            case 'X': {
                uint64_t v = (is_long >= 1) ? va_arg(ap, uint64_t) : (uint64_t)va_arg(ap, unsigned int);
                put_uint(buf, size, &pos, v, 16, 1, width, pad);
                break;
            }
            case 'p': {
                uint64_t v = (uint64_t)(uintptr_t)va_arg(ap, void *);
                put_str(buf, size, &pos, "0x");
                put_uint(buf, size, &pos, v, 16, 0, 16, '0');
                break;
            }
            case '%':
                put_ch(buf, size, &pos, '%');
                break;
            default:
                put_ch(buf, size, &pos, '%');
                put_ch(buf, size, &pos, *p);
                break;
        }
    }
    if (size > 0) {
        buf[(pos < size) ? pos : (size - 1)] = '\0';
    }
    return (int)pos;
}

int ksnprintf(char *buf, size_t size, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = kvsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return n;
}

void kputc(char c) {
    vga_putc(c);
    serial_putc(c);
}

void kputs(const char *s) {
    if (!s) return;
    while (*s) kputc(*s++);
}

void kprintf(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    kvsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    kputs(buf);
}
