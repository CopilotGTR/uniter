#ifndef UNITER_KSTRING_H
#define UNITER_KSTRING_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

void *kmemcpy(void *dst, const void *src, size_t n);
void *kmemset(void *dst, int c, size_t n);
void *kmemmove(void *dst, const void *src, size_t n);

size_t kstrlen(const char *s);
int kstrcmp(const char *a, const char *b);
int kstrncmp(const char *a, const char *b, size_t n);
int kstrcasecmp(const char *a, const char *b);
char *kstrcpy(char *dst, const char *src);
char *kstrncpy(char *dst, const char *src, size_t n);
char ktolower(char c);
char ktoupper(char c);
int kisspace(char c);
int kisdigit(char c);
const char *ktrim_left(const char *s);
void ktrim_right(char *s);

int kparse_i64(const char *s, int64_t *out, const char **end_ptr);
int kparse_u64_hex(const char *s, uint64_t *out);

int kvsnprintf(char *buf, size_t size, const char *fmt, va_list ap);
int ksnprintf(char *buf, size_t size, const char *fmt, ...);

/* Console output helpers (VGA + COM1 serial) */
void kputc(char c);
void kputs(const char *s);
void kprintf(const char *fmt, ...);

#endif
