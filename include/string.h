#ifndef STRING_H
#define STRING_H
#include <stddef.h>
#include <stdint.h>

size_t strlen(const char *str);
char *strcpy(char *dest, const char *src);
char *strncpy(char *dest, const char *src, size_t n);
void IntToString(uint64_t number, char buffer[]);
void *memcpy(void *dest, const void *src, size_t n);
void* memset(void* ptr, int value, uint64_t size);
int strcmp(const char *a, const char *b);
#endif