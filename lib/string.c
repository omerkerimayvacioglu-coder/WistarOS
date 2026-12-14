#include "../include/string.h"

size_t strlen(const char *str)
{
    size_t i = 0;
    while (str[i] != '\0') {
        ++i;
    }
    return i;
}

char *strcpy(char *dest, const char *src)
{
    char *orig = dest;
    while ((*dest++ = *src++) != '\0');
    return orig;
}

char *strncpy(char *dest, const char *src, size_t n)
{
    size_t i;
    for (i = 0; i < n && src[i] != '\0'; i++) {
        dest[i] = src[i];
    }
    for (; i < n; i++) {
        dest[i] = '\0';
    }
    return dest;
}

void *memcpy(void *dest, const void *src, size_t n)
{
    unsigned char *dst_bytes = (unsigned char *)dest;
    const unsigned char *src_bytes = (const unsigned char *)src;
    for (size_t i = 0; i < n; ++i) {
        dst_bytes[i] = src_bytes[i];
    }
    return dest;
}

void IntToString(uint64_t number, char buffer[])
{
    int i = 0;

    if (number == 0) {
        buffer[0] = '0';
        buffer[1] = '\0';
        return;
    }

    while (number > 0) {
        int digit = number % 10;
        buffer[i++] = digit + '0';
        number /= 10;
    }

    buffer[i] = '\0';

    int start = 0;
    int end = i - 1;

    while (start < end) {
        char temp = buffer[start];
        buffer[start] = buffer[end];
        buffer[end] = temp;
        ++start;
        --end;
    }
}
void* memset(void* ptr, int value, uint64_t size)
{
    uint8_t* p = ptr;

    for(uint64_t i = 0; i < size; i++)
    {
        p[i] = (uint8_t)value;
    }

    return ptr;
}
int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }

    return (unsigned char)*a -
           (unsigned char)*b;
}
