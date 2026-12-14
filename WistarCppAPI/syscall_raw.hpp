#pragma once
#include <stdint.h>

/* System call numbers matching kernel syscall.h */
enum class SyscallNum : uint64_t {
    Exit = 0,
    Read = 1,
    Write = 2,
    Open = 3,
    Close = 4,
    Stat = 5,
    Fstat = 6,
    Lseek = 7,
    Mmap = 8,
    Munmap = 9,
    Brk = 10,
    Ioctl = 11,
    GetPid = 20,
    Fork = 21,
    Exec = 22,
    Wait = 23,
    Kill = 24,
    Yield = 25,
    Sleep = 26,
    GetTime = 30,
    GuiFlush = 50,
    PollEvent = 51,
    GuiInfo = 52
};

/* Raw syscall wrapper for x86_64 */
inline int64_t Syscall(SyscallNum num, uint64_t arg1 = 0, uint64_t arg2 = 0, 
                       uint64_t arg3 = 0, uint64_t arg4 = 0, uint64_t arg5 = 0) {
    int64_t result;
    __asm__ volatile (
        "mov %1, %%rax\n"
        "mov %2, %%rdi\n"
        "mov %3, %%rsi\n"
        "mov %4, %%rdx\n"
        "mov %5, %%r10\n"
        "mov %6, %%r8\n"
        "syscall\n"
        "mov %%rax, %0\n"
        : "=r"(result)
        : "r"(static_cast<uint64_t>(num)), "r"(arg1), "r"(arg2), "r"(arg3), "r"(arg4), "r"(arg5)
        : "%rax", "%rdi", "%rsi", "%rdx", "%r10", "%r8", "rcx", "r11", "memory"
    );
    return result;
}
