.intel_syntax noprefix
.global _start
.extern kernel_main

.section .text
_start:
    /* 1. EFER MSR (0xC0000080) oku */
    mov ecx, 0xC0000080
    rdmsr

    /* 2. Bit 11'i (NXE - No-Execute Enable) aktif et (0x800) */
    or eax, 2048

    /* 3. MSR'ye geri yaz */
    wrmsr

    /* 4. Artık NXE aktif! Güvenle C ortamına geçebiliriz */
    call kernel_main

.Lhalt:
    cli
    hlt
    jmp .Lhalt