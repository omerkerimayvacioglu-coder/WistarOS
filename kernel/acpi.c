#include "../include/acpi.h"
#include "../include/debug.h"
#include "../include/io.h"
#include "../memory/hhdm.h"
#include <stddef.h>

#define ACPI_HEADER_SIZE 36
#define ACPI_MAX_TABLE_SIZE (1024U * 1024U)
#define ACPI_PM1_SCI_EN 0x0001
#define ACPI_PM1_SLP_TYP_MASK (7U << 10)
#define ACPI_PM1_SLP_EN (1U << 13)

static uint16_t pm1a_control_port;
static uint16_t pm1b_control_port;
static uint8_t pm1_control_length;
static uint8_t sleep_type_a;
static uint8_t sleep_type_b;
static uint32_t smi_command_port;
static uint8_t acpi_enable_command;
static uint8_t acpi_ready;

static uint8_t bytes_equal(const uint8_t *left, const char *right, uint64_t length)
{
    for (uint64_t i = 0; i < length; ++i)
        if (left[i] != (uint8_t)right[i]) return 0;
    return 1;
}

static uint16_t read_u16(const uint8_t *bytes)
{
    return (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
}

static uint32_t read_u32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
        ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static uint64_t read_u64(const uint8_t *bytes)
{
    return (uint64_t)read_u32(bytes) | ((uint64_t)read_u32(bytes + 4) << 32);
}

static const uint8_t *map_physical(uint64_t address)
{
    if (!address) return 0;
    uint64_t offset = hhdm_get_offset();
    if (offset && address >= offset) return (const uint8_t *)(uintptr_t)address;
    return (const uint8_t *)phys_to_virt((uintptr_t)address);
}

static uint8_t checksum_valid(const uint8_t *table, uint32_t length)
{
    uint8_t sum = 0;
    for (uint32_t i = 0; i < length; ++i) sum = (uint8_t)(sum + table[i]);
    return sum == 0;
}

static uint8_t table_valid(const uint8_t *table)
{
    if (!table) return 0;
    uint32_t length = read_u32(table + 4);
    return length >= ACPI_HEADER_SIZE && length <= ACPI_MAX_TABLE_SIZE &&
        checksum_valid(table, length);
}

static uint8_t aml_integer(const uint8_t **cursor, const uint8_t *end,
                           uint64_t *value)
{
    if (*cursor >= end) return 0;
    uint8_t opcode = *(*cursor)++;
    if (opcode == 0x00) { *value = 0; return 1; } /* ZeroOp */
    if (opcode == 0x01) { *value = 1; return 1; } /* OneOp */
    if (opcode == 0x0A) { /* BytePrefix */
        if ((uint64_t)(end - *cursor) < 1) return 0;
        *value = *(*cursor)++;
        return 1;
    }
    if (opcode == 0x0B) { /* WordPrefix */
        if ((uint64_t)(end - *cursor) < 2) return 0;
        *value = read_u16(*cursor);
        *cursor += 2;
        return 1;
    }
    if (opcode == 0x0C) { /* DWordPrefix */
        if ((uint64_t)(end - *cursor) < 4) return 0;
        *value = read_u32(*cursor);
        *cursor += 4;
        return 1;
    }
    if (opcode == 0x0E) { /* QWordPrefix */
        if ((uint64_t)(end - *cursor) < 8) return 0;
        *value = read_u64(*cursor);
        *cursor += 8;
        return 1;
    }
    return 0;
}

static uint8_t find_s5_types(const uint8_t *dsdt, uint32_t length,
                             uint8_t *type_a, uint8_t *type_b)
{
    const uint8_t *end = dsdt + length;
    const uint8_t *cursor = dsdt + ACPI_HEADER_SIZE;
    while ((uint64_t)(end - cursor) >= 5) {
        if (!bytes_equal(cursor, "_S5_", 4)) {
            cursor++;
            continue;
        }

        const uint8_t *name_op = cursor;
        if (cursor > dsdt + ACPI_HEADER_SIZE && cursor[-1] == 0x08) {
            name_op = cursor - 1;
        } else if (cursor > dsdt + ACPI_HEADER_SIZE + 1 &&
                   cursor[-1] == 0x5C && cursor[-2] == 0x08) {
            name_op = cursor - 2;
        } else {
            cursor++;
            continue;
        }

        const uint8_t *package = name_op + (cursor[-1] == 0x5C ? 6 : 5);
        if (package >= end || *package++ != 0x12) { cursor++; continue; }
        if (package >= end) return 0;

        const uint8_t *package_length_start = package;
        uint8_t lead = *package++;
        uint8_t following_bytes = lead >> 6;
        uint64_t package_length;
        if (following_bytes == 0) {
            package_length = lead & 0x3F;
        } else {
            if (following_bytes > 3 || (uint64_t)(end - package) < following_bytes)
                return 0;
            package_length = lead & 0x0F;
            for (uint8_t i = 0; i < following_bytes; ++i)
                package_length |= (uint64_t)package[i] << (4 + 8 * i);
            package += following_bytes;
        }
        if (package_length < (uint64_t)(package - package_length_start) ||
            package_length > (uint64_t)(end - package_length_start))
            return 0;
        const uint8_t *package_end = package_length_start + package_length;

        if (package >= package_end) return 0;
        uint64_t element_count = *package++; /* Package NumElements is raw ByteData. */
        if (element_count < 2) return 0;
        uint64_t value_a, value_b;
        if (!aml_integer(&package, package_end, &value_a) ||
            !aml_integer(&package, package_end, &value_b) ||
            value_a > 7 || value_b > 7)
            return 0;

        *type_a = (uint8_t)value_a;
        *type_b = (uint8_t)value_b;
        return 1;
    }
    return 0;
}

uint8_t acpi_init(uintptr_t rsdp_address)
{
    acpi_ready = 0;
    pm1a_control_port = 0;
    pm1b_control_port = 0;
    if (!rsdp_address) {
        debug_write("acpi: Limine did not provide an RSDP\n");
        return 0;
    }

    const uint8_t *rsdp = map_physical(rsdp_address);
    if (!rsdp || !bytes_equal(rsdp, "RSD PTR ", 8) || !checksum_valid(rsdp, 20)) {
        debug_write("acpi: invalid RSDP\n");
        return 0;
    }

    uint64_t root_address = read_u32(rsdp + 16);
    uint8_t revision = rsdp[15];
    if (revision >= 2) {
        uint32_t rsdp_length = read_u32(rsdp + 20);
        if (rsdp_length < 36 || rsdp_length > 4096 ||
            !checksum_valid(rsdp, rsdp_length)) {
            debug_write("acpi: invalid extended RSDP checksum\n");
            return 0;
        }
        uint64_t xsdt_address = read_u64(rsdp + 24);
        if (xsdt_address) root_address = xsdt_address;
    }

    const uint8_t *root = map_physical(root_address);
    if (!table_valid(root)) {
        debug_write("acpi: invalid root table\n");
        return 0;
    }
    uint32_t root_length = read_u32(root + 4);
    uint32_t entry_size = bytes_equal(root, "XSDT", 4) ? 8 :
        (bytes_equal(root, "RSDT", 4) ? 4 : 0);
    if (!entry_size || (root_length - ACPI_HEADER_SIZE) % entry_size != 0) {
        debug_write("acpi: unsupported root table\n");
        return 0;
    }

    const uint8_t *fadt = 0;
    uint32_t entry_count = (root_length - ACPI_HEADER_SIZE) / entry_size;
    if (entry_count > 256) entry_count = 256;
    for (uint32_t i = 0; i < entry_count; ++i) {
        const uint8_t *entry = root + ACPI_HEADER_SIZE + i * entry_size;
        uint64_t address = entry_size == 8 ? read_u64(entry) : read_u32(entry);
        const uint8_t *table = map_physical(address);
        if (table && bytes_equal(table, "FACP", 4) && table_valid(table)) {
            fadt = table;
            break;
        }
    }
    if (!fadt || read_u32(fadt + 4) < 90) {
        debug_write("acpi: FADT not found or too short\n");
        return 0;
    }

    uint32_t fadt_length = read_u32(fadt + 4);
    uint32_t flags = fadt_length >= 116 ? read_u32(fadt + 112) : 0;
    if (flags & (1U << 20)) {
        debug_write("acpi: HW-reduced ACPI sleep control is not supported yet\n");
        return 0;
    }

    uint32_t pm1a = read_u32(fadt + 64);
    uint32_t pm1b = read_u32(fadt + 68);
    pm1_control_length = fadt[89];
    if (pm1a == 0 || pm1a > 0xFFFE || pm1_control_length < 2) {
        debug_write("acpi: invalid PM1a control register\n");
        return 0;
    }
    pm1a_control_port = (uint16_t)pm1a;
    if (pm1b && pm1b <= 0xFFFE) pm1b_control_port = (uint16_t)pm1b;

    smi_command_port = read_u32(fadt + 48);
    acpi_enable_command = fadt[52];
    if (!(inw(pm1a_control_port) & ACPI_PM1_SCI_EN) &&
        smi_command_port && smi_command_port <= 0xFFFF && acpi_enable_command) {
        outb((uint16_t)smi_command_port, acpi_enable_command);
        for (uint32_t i = 0; i < 1000000; ++i) {
            if (inw(pm1a_control_port) & ACPI_PM1_SCI_EN) break;
        }
    }
    if (!(inw(pm1a_control_port) & ACPI_PM1_SCI_EN)) {
        debug_write("acpi: firmware did not enable ACPI mode\n");
        return 0;
    }

    uint64_t dsdt_address = read_u32(fadt + 40);
    if (fadt_length >= 148 && read_u64(fadt + 140))
        dsdt_address = read_u64(fadt + 140);
    const uint8_t *dsdt = map_physical(dsdt_address);
    if (!table_valid(dsdt) || !bytes_equal(dsdt, "DSDT", 4)) {
        debug_write("acpi: invalid DSDT\n");
        return 0;
    }
    if (!find_s5_types(dsdt, read_u32(dsdt + 4), &sleep_type_a, &sleep_type_b)) {
        debug_write("acpi: _S5_ sleep types not found\n");
        return 0;
    }

    acpi_ready = 1;
    debug_write("acpi: S5 power-off control ready\n");
    return 1;
}

uint8_t acpi_power_off(void)
{
    if (!acpi_ready || !pm1a_control_port || pm1_control_length < 2) return 0;

    uint64_t flags;
    __asm__ volatile("pushfq; popq %0" : "=r"(flags));
    __asm__ volatile("cli" ::: "memory");
    uint16_t control = inw(pm1a_control_port);
    control = (uint16_t)((control & ~(ACPI_PM1_SLP_TYP_MASK | ACPI_PM1_SLP_EN)) |
        ((uint16_t)sleep_type_a << 10) | ACPI_PM1_SLP_EN);
    outw(pm1a_control_port, control);
    if (pm1b_control_port) {
        control = inw(pm1b_control_port);
        control = (uint16_t)((control & ~(ACPI_PM1_SLP_TYP_MASK | ACPI_PM1_SLP_EN)) |
            ((uint16_t)sleep_type_b << 10) | ACPI_PM1_SLP_EN);
        outw(pm1b_control_port, control);
    }

    if (flags & (1ULL << 9)) __asm__ volatile("sti" ::: "memory");
    return 0;
}
