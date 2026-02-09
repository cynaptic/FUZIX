/*
 * Minimal libc functions for kernel use
 */

#include <kernel.h>

void *memcpy(void *d, const void *s, size_t sz)
{
	unsigned char *dp = d;
	const unsigned char *sp = s;
	while (sz--)
		*dp++ = *sp++;
	return d;
}

void *memset(void *d, int c, size_t sz)
{
	unsigned char *p = d;
	while (sz--)
		*p++ = c;
	return d;
}

size_t strlen(const char *p)
{
	const char *e = p;
	while (*e++)
		;
	return e - p - 1;
}

int memcmp(const void *a, const void *b, size_t n)
{
	const uint8_t *ap = a;
	const uint8_t *bp = b;
	while (n--) {
		if (*ap < *bp)
			return -1;
		if (*ap != *bp)
			return 1;
		ap++;
		bp++;
	}
	return 0;
}

char *strcpy(char *d, const char *s)
{
	char *r = d;
	while ((*d++ = *s++))
		;
	return r;
}

char *strncpy(char *d, const char *s, size_t n)
{
	char *r = d;
	while (n && (*d++ = *s++))
		n--;
	while (n--)
		*d++ = 0;
	return r;
}

int strcmp(const char *a, const char *b)
{
	while (*a && *a == *b) {
		a++;
		b++;
	}
	return *(unsigned char *)a - *(unsigned char *)b;
}

int strncmp(const char *a, const char *b, size_t n)
{
	while (n && *a && *a == *b) {
		a++;
		b++;
		n--;
	}
	if (n == 0)
		return 0;
	return *(unsigned char *)a - *(unsigned char *)b;
}
