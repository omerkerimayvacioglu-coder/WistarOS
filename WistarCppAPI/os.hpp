#pragma once
#include "syscall_raw.hpp"

namespace Wistar {

struct Event {
    enum class Type : uint8_t { None = 0, Mouse = 1, Key = 2 };
    Type type;
    int16_t mouse_x;
    int16_t mouse_y;
    uint8_t mouse_buttons;
    char key_char;
};

struct GuiResolution {
    uint64_t width;
    uint64_t height;
    uint64_t pitch;
};

/* Süreç (Process) ve Görev Yönetimi */
class Process {
public:
    static void Exit(int code = 0) {
        Syscall(SyscallNum::Exit, static_cast<uint64_t>(code));
    }

    static uint64_t GetPid() {
        return static_cast<uint64_t>(Syscall(SyscallNum::GetPid));
    }

    static void Yield() {
        Syscall(SyscallNum::Yield);
    }

    static void Sleep(uint64_t milliseconds) {
        Syscall(SyscallNum::Sleep, milliseconds);
    }
};

/* Konsol I/O İşlemleri */
class Console {
public:
    static int64_t Print(const char* str, uint64_t length) {
        return Syscall(SyscallNum::Write, 1, reinterpret_cast<uint64_t>(str), length);
    }

    static char ReadChar() {
        char ch = 0;
        int64_t res = Syscall(SyscallNum::Read, 0, reinterpret_cast<uint64_t>(&ch), 1);
        return (res > 0) ? ch : '\0';
    }
};

/* POSIX-like file API backed by WistarOS syscalls.  This is intentionally
 * small, but it is a real descriptor API rather than a placeholder wrapper. */
class File {
public:
    static int Open(const char* path, uint32_t flags = 0x01) {
        return static_cast<int>(Syscall(SyscallNum::Open,
                                        reinterpret_cast<uint64_t>(path), flags));
    }
    static int64_t Read(int fd, void* data, uint64_t size) {
        return Syscall(SyscallNum::Read, static_cast<uint64_t>(fd),
                       reinterpret_cast<uint64_t>(data), size);
    }
    static int64_t Write(int fd, const void* data, uint64_t size) {
        return Syscall(SyscallNum::Write, static_cast<uint64_t>(fd),
                       reinterpret_cast<uint64_t>(data), size);
    }
    static int64_t Seek(int fd, int64_t offset, int whence = 0) {
        return Syscall(SyscallNum::Lseek, static_cast<uint64_t>(fd),
                       static_cast<uint64_t>(offset), static_cast<uint64_t>(whence));
    }
    static bool Close(int fd) {
        return Syscall(SyscallNum::Close, static_cast<uint64_t>(fd)) == 0;
    }
};

class Program {
public:
    static int Open(const char* name) {
        /* Callers pass names such as "Program/editor". */
        return File::Open(name, 0x01);
    }
};

/* Grafik Arabirimi (GUI) İşlemleri */
class GUI {
public:
    static GuiResolution GetInfo() {
        GuiResolution res{0, 0, 0};
        Syscall(SyscallNum::GuiInfo, 
                reinterpret_cast<uint64_t>(&res.width),
                reinterpret_cast<uint64_t>(&res.height),
                reinterpret_cast<uint64_t>(&res.pitch));
        return res;
    }

    static bool Flush(const void* backbuffer, uint64_t size) {
        return Syscall(SyscallNum::GuiFlush, 
                       reinterpret_cast<uint64_t>(backbuffer), 
                       size) == 0;
    }

    static bool PollEvent(Event& out_event) {
        return Syscall(SyscallNum::PollEvent, reinterpret_cast<uint64_t>(&out_event)) > 0;
    }
};

/* Zamanlayıcı (Timer) */
class Time {
public:
    static uint64_t GetMilliseconds() {
        return static_cast<uint64_t>(Syscall(SyscallNum::GetTime));
    }
};

} // namespace Wistar
