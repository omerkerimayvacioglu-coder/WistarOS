CC = x86_64-elf-gcc
LD = x86_64-elf-ld
AS = x86_64-elf-as
OBJCOPY = x86_64-elf-objcopy
AR = x86_64-elf-ar
CPP = x86_64-elf-g++ 
CFLAGS = -ffreestanding -fno-builtin -fno-stack-protector -MMD -MP \
-Wall -Wextra -Werror=implicit-function-declaration -mno-mmx -mno-sse -mno-sse2 \
-mcmodel=kernel -mno-red-zone -I. -Iinclude

APP_CFLAGS = -ffreestanding -fno-builtin -fno-stack-protector \
             -Wall -Wextra -mno-mmx -mno-sse -mno-sse2 -I. -Iinclude -Iapps
APP_LDFLAGS = -nostdlib -static -no-pie -Wl,-e,_start
APP_ELFS = apps/file_write.elf apps/file_read.elf apps/file_manager.elf apps/notepad.elf
APP_BLOBS = apps/file_write_blob.o apps/file_read_blob.o apps/file_manager_blob.o apps/notepad_blob.o
USERSPACE_WGF_OBJECTS = userspace/wgf/wgf_user.o userspace/wgf/wgf_app.o \
	userspace/wgf/font_user.o
USERSPACE_WGF_LIBRARY = userspace/libwgf.a

LDFLAGS = -T linker.ld -nostdlib -static -no-pie


C_SOURCES = \
kernel/kernel.c \
kernel/acpi.c \
graphics/pixel.c \
graphics/cursor.c \
userspace/wgf/font.c \
lib/string.c \
memory/memory.c \
memory/vmm.c \
lib/pic.c \
lib/io.c \
lib/debug.c \
lib/driver.c \
lib/pci.c \
kernel/idt.c \
kernel/gdt.c \
driver/keyboard.c \
driver/mouse.c \
driver/storage.c \
driver/ahci.c \
driver/e1000.c \
driver/display.c \
driver/usb.c \
memory/hhdm.c \
memory/heap.c \
kernel/task.c \
kernel/process.c \
kernel/pit.c \
kernel/syscall.c \
memory/smart_alloc.c \
FileSystem/FileSystem.c \
driver/gpu/gpu.c \
driver/gpu/gpu_pci.c \
driver/gpu/virtio_gpu.c \
driver/gpu/bga.c

ASM_SOURCES = \
kernel/.asm/idt.asm \
kernel/.asm/irq.asm \
kernel/.asm/switch.asm \
kernel/.asm/syscall_entry.asm \
kernel/.asm/user_entry.asm \
kernel/.asm/entry.asm
ISO_DIR = iso
LIMINE_DIR = boot/Limine-11.x-binary/Limine-11.x-binary
LIMINE_ISO_DIR = $(ISO_DIR)/boot/limine

C_OBJECTS = $(C_SOURCES:.c=.o)
DEPFILES = $(C_OBJECTS:.o=.d)
ASM_OBJECTS = $(ASM_SOURCES:.asm=.o)

-include $(DEPFILES)


OBJECTS = $(C_OBJECTS) $(ASM_OBJECTS) $(APP_BLOBS)

.PHONY: all apps iso update-iso clean run

all: kernel.elf

apps: $(APP_ELFS)

apps/%.elf: apps/%.c apps/wistar_user.h userspace/include/wistar_user.h \
		userspace/wgf/wgf_app.h userspace/wgf/wgf.h $(USERSPACE_WGF_LIBRARY) Makefile
	$(CC) $(APP_CFLAGS) $(APP_LDFLAGS) $< $(USERSPACE_WGF_LIBRARY) -o $@

userspace/wgf/wgf_user.o: userspace/wgf/wgf.c userspace/wgf/wgf.h include/font.h
	$(CC) $(APP_CFLAGS) -c $< -o $@

userspace/wgf/wgf_app.o: userspace/wgf/wgf_app.c userspace/wgf/wgf_app.h \
                         userspace/wgf/wgf.h userspace/include/wistar_user.h
	$(CC) $(APP_CFLAGS) -c $< -o $@

userspace/wgf/font_user.o: userspace/wgf/font.c userspace/wgf/font_coverage.inc \
		include/font.h include/wgf_font.h
	$(CC) $(APP_CFLAGS) -c $< -o $@

userspace/wgf/font.o: userspace/wgf/font.c userspace/wgf/font_coverage.inc \
		include/font.h include/wgf_font.h

$(USERSPACE_WGF_LIBRARY): $(USERSPACE_WGF_OBJECTS)
	rm -f $@
	$(AR) rcs $@ $(USERSPACE_WGF_OBJECTS)

apps/%_blob.o: apps/%.elf
	$(OBJCOPY) -I binary -O elf64-x86-64 -B i386:x86-64 $< $@


%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@


%.o: %.asm
	$(AS) -c $< -o $@


kernel.elf: $(OBJECTS)
	$(LD) $(LDFLAGS) $(OBJECTS) -o kernel.elf

iso: kernel.elf
	mkdir -p $(LIMINE_ISO_DIR) $(ISO_DIR)/EFI/BOOT
	cp kernel.elf $(ISO_DIR)/boot/kernel.elf
	cp boot/limine.cfg $(LIMINE_ISO_DIR)/limine.conf
	cp $(LIMINE_DIR)/BOOTX64.EFI $(ISO_DIR)/EFI/BOOT/BOOTX64.EFI

	xorriso -as mkisofs \
	-b boot/limine/limine-bios-cd.bin \
	-no-emul-boot \
	-boot-load-size 4 \
	-boot-info-table \
	--efi-boot boot/limine/limine-uefi-cd.bin \
	-no-emul-boot \
	--protective-msdos-label \
	-o WistarOS.iso \
	$(ISO_DIR)

update-iso: apps kernel.elf
	cp kernel.elf iso/kernel.elf
	$(MAKE) iso

clean:
	rm -f $(OBJECTS) $(DEPFILES) kernel.elf WistarOS.iso apps/*.elf apps/*_blob.o \
	      $(USERSPACE_WGF_OBJECTS) $(USERSPACE_WGF_LIBRARY) \
	      graphics/gui.o graphics/gui.d graphics/wgf.o graphics/wgf.d

run: iso disk.img
	qemu-system-x86_64 -cdrom WistarOS.iso -m 512M -debugcon file:WistarOS.log -global isa-debugcon.iobase=0xe9 -device ich9-ahci,id=ahci -drive if=none,format=raw,file=disk.img,id=disk -device e1000,netdev=net0 -netdev user,id=net0 -device qemu-xhci,id=xhci -device usb-mouse,bus=xhci.0 -d int,cpu_reset -no-reboot -no-shutdown
