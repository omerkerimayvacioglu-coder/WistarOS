.intel_syntax noprefix
.section .text

# -------------------------------------------------------------
# 1. IDT Yükleyici (idt_load)
# RDI = IDTR yapısının adresi (&idtr)
# -------------------------------------------------------------
.global idt_load
.type idt_load, @function
idt_load:
    lidt [rdi]
    ret

# -------------------------------------------------------------
# 2. Makro Tanımlamaları (Exceptions)
# -------------------------------------------------------------

# CPU'nun hata kodu (Error Code) İTMEDİĞİ istisnalar için
.macro ISR_NOERRCODE num
.global isr\num
.type isr\num, @function
isr\num:
    push 0                  # Sahte (Dummy) Error Code
    push \num               # Vector Numarası
    jmp exception_common
.endm

# CPU'nun otomatik hata kodu PUSH ETTİĞİ istisnalar için (#PF, #GP vs.)
.macro ISR_ERRCODE num
.global isr\num
.type isr\num, @function
isr\num:
    push \num               # Vector Numarası
    jmp exception_common
.endm

# -------------------------------------------------------------
# 3. CPU İstisna Stub'ları (0 - 19)
# -------------------------------------------------------------
ISR_NOERRCODE 0         # #DE - Divide Error
ISR_NOERRCODE 1         # Debug
ISR_NOERRCODE 2         # NMI
ISR_NOERRCODE 3         # Breakpoint
ISR_NOERRCODE 4         # Overflow
ISR_NOERRCODE 5         # BOUND Range Exceeded
ISR_NOERRCODE 6         # #UD - Invalid Opcode
ISR_NOERRCODE 7         # Device Not Available
ISR_ERRCODE   8         # #DF - Double Fault
ISR_ERRCODE   10        # Invalid TSS
ISR_ERRCODE   11        # Segment Not Present
ISR_ERRCODE   12        # Stack-Segment Fault
ISR_ERRCODE   13        # #GP - General Protection Fault
ISR_ERRCODE   14        # #PF - Page Fault
ISR_NOERRCODE 16        # x87 FPU Error
ISR_ERRCODE   17        # Alignment Check
ISR_NOERRCODE 18        # Machine Check
ISR_NOERRCODE 19        # SIMD Exception

# -------------------------------------------------------------
# 4. Ortak İstisna İşleme Bloğu (exception_common)
# -------------------------------------------------------------
.type exception_common, @function
exception_common:
    # Tüm genel amaçlı yazmaçları koru
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    # C ABI için RSP'yi rbp'ye kopyalayıp 16-byte hizada tutuyoruz
    mov rbp, rsp
    and rsp, -16
    cld

    # RBP Çerçevesindeki Ofsetler:
    # [rbp + 0..112]  -> Saklanan Yazmaçlar
    # [rbp + 120]     -> Vector No
    # [rbp + 128]     -> Error Code
    # [rbp + 136]     -> RIP

    mov rdi, [rbp + 120]    # Arg 1 (RDI): Vector
    mov rsi, [rbp + 128]    # Arg 2 (RSI): Error Code
    mov rdx, [rbp + 136]    # Arg 3 (RDX): RIP

    cmp rdi, 14             # Vector == 14 (#PF - Page Fault) kontrolü
    je .call_pf

    call generic_exception_handler_c
    jmp .restore

.call_pf:
    # page_fault_handler_c(uint64_t error_code, uint64_t rip)
    mov rdi, [rbp + 128]    # Arg 1: Error Code
    mov rsi, [rbp + 136]    # Arg 2: RIP
    call page_fault_handler_c

.restore:
    mov rsp, rbp            # Stack hizasını eski haline getir

    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax

    add rsp, 16             # Vector ve Error Code alanlarını temizle
    iretq
    