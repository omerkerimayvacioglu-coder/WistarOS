#include "mouse.h"
#include "../include/io.h"
#include "../include/debug.h"
#include "../include/usb.h"

#define MOUSE_BUFFER_SIZE 128
#define PS2_DATA_PORT 0x60
#define PS2_COMMAND_PORT 0x64
#define PS2_ACK 0xFA

/* Mouse komutları */
#define MOUSE_CMD_RESET 0xFF
#define MOUSE_CMD_RESEND 0xFE
#define MOUSE_CMD_SET_DEFAULTS 0xF6
#define MOUSE_CMD_DISABLE_REPORTING 0xF5
#define MOUSE_CMD_ENABLE_REPORTING 0xF4
#define MOUSE_CMD_SET_SAMPLE_RATE 0xF3
#define MOUSE_CMD_GET_DEVICE_ID 0xF2
#define MOUSE_CMD_SET_REMOTE_MODE 0xF0
#define MOUSE_CMD_SET_WRAP_MODE 0xEC
#define MOUSE_CMD_READ_REMOTE_MODE 0xEB
#define MOUSE_CMD_SET_STREAM_MODE 0xEA
#define MOUSE_CMD_STATUS_REQUEST 0xE9
#define MOUSE_CMD_SET_RESOLUTION 0xE8
#define MOUSE_CMD_SET_SCALING_2_1 0xE7
#define MOUSE_CMD_SET_SCALING_1_1 0xE6

/* PS/2 Controller komutları */
#define PS2_CMD_READ_BYTE 0x20
#define PS2_CMD_WRITE_BYTE 0x60
#define PS2_CMD_DISABLE_AUX 0xA7
#define PS2_CMD_ENABLE_AUX 0xA8
#define PS2_CMD_TEST_AUX 0xA9
#define PS2_CMD_SEND_TO_AUX 0xD4

static volatile uint8_t mouse_buffer[MOUSE_BUFFER_SIZE];
static volatile uint8_t buffer_head;
static volatile uint8_t buffer_tail;
static volatile uint8_t mouse_packet[5];
static volatile uint8_t packet_index;
static volatile uint8_t expected_packet_size = 3;

static int16_t mouse_x = 0;
static int16_t mouse_y = 0;
static int8_t mouse_dx = 0;
static int8_t mouse_dy = 0;
static uint8_t mouse_buttons = 0;
static uint8_t mouse_scroll_delta = 0;
static int16_t mouse_max_x = 32767;
static int16_t mouse_max_y = 32767;

/* PS/2 Controller'dan oku */
static uint8_t ps2_read_data(void)
{
    uint8_t data;
    while ((inb(PS2_COMMAND_PORT) & 0x01) == 0);
    data = inb(PS2_DATA_PORT);
    return data;
}

/* PS/2 Controller'a yaz */
static void ps2_write_command(uint8_t command)
{
    while ((inb(PS2_COMMAND_PORT) & 0x02) != 0);
    outb(PS2_COMMAND_PORT, command);
}

/* PS/2 Controller'a data yaz */
static void ps2_write_data(uint8_t data)
{
    while ((inb(PS2_COMMAND_PORT) & 0x02) != 0);
    outb(PS2_DATA_PORT, data);
}

/* PS/2 Controller configuration byte'ını oku */
static uint8_t ps2_read_config(void)
{
    ps2_write_command((unsigned char)PS2_CMD_READ_BYTE);
    return ps2_read_data();
}

static void ps2_flush_output(void)
{
    /* Discard stale keyboard/AUX bytes left by firmware before negotiation. */
    for (uint8_t i = 0; i < 32; ++i) {
        if (!(inb(PS2_COMMAND_PORT) & 0x01)) break;
        (void)inb(PS2_DATA_PORT);
    }
}

/* PS/2 Controller configuration byte'ını yaz */
static void ps2_write_config(uint8_t config)
{
    ps2_write_command((unsigned char)PS2_CMD_WRITE_BYTE);
    ps2_write_data((unsigned char)config);
}

/* Mouse'a komut gönder */
static uint8_t mouse_send_command(uint8_t command)
{
    ps2_write_command((unsigned char)PS2_CMD_SEND_TO_AUX);
    ps2_write_data((unsigned char)command);
    
    uint8_t response = ps2_read_data();
    if (response != PS2_ACK) {
        debug_write("mouse: command 0x");
        debug_write_hex8(command);
        debug_write(" failed, response=0x");
        debug_write_hex8(response);
        debug_write("\n");
        return 0;
    }
    
    return 1;
}

/* Mouse'u başlat */
/* Mouse'u başlat */
static uint8_t mouse_driver_init(void)
{
    debug_write("mouse: initializing PS/2 mouse driver\n");
    
    buffer_head = 0;
    buffer_tail = 0;
    packet_index = 0;
    mouse_x = 0;
    mouse_y = 0;
    mouse_dx = 0;
    mouse_dy = 0;
    mouse_buttons = 0;
    mouse_scroll_delta = 0;
    expected_packet_size = 3;
    
    /* Struct üyelerini sıfırla */
    mouse_driver.x = 0;
    mouse_driver.y = 0;
    mouse_driver.dx = 0;
    mouse_driver.dy = 0;
    mouse_driver.buttons = 0;
    mouse_driver.scroll_delta = 0;
    mouse_driver.packet_size = 3;
    
    /* 1. Negotiation sırasında AUX'u durdur ve eski çıktıyı temizle. */
    ps2_write_command((unsigned char)PS2_CMD_DISABLE_AUX);
    ps2_flush_output();

    /* 2. PS/2 Kontrolcü Konfigürasyon Baytını Ayarla (KRİTİK ADIM) */
    uint8_t status = ps2_read_config();
    status |= (1 << 0);  // Bit 0: IRQ1 (Klavye) AKTİF
    status |= (1 << 1);  // Bit 1: IRQ12 (Fare) AKTİF
    status &= ~(1 << 5); // Bit 5: Mouse Clock Disable bayrağını temizle (Clock Açık)
    ps2_write_config(status);
    ps2_write_command((unsigned char)PS2_CMD_ENABLE_AUX);
    
    /* 3. Mouse Reset */
    if (!mouse_send_command(MOUSE_CMD_RESET)) {
        debug_write("mouse: reset command failed\n");
        return 0;
    }
    
    /* BAT test sonucunu ve device ID'yi oku */
    uint8_t bat_result = ps2_read_data();
    uint8_t device_id = ps2_read_data();
    
    debug_write("mouse: BAT result=0x");
    debug_write_hex8(bat_result);
    debug_write(", device ID=0x");
    debug_write_hex8(device_id);
    debug_write("\n");
    
    if (bat_result != 0xAA) {
        debug_write("mouse: BAT test failed\n");
        return 0;
    }
    
    /* 4. Varsayılan ayarları yükle */
    if (!mouse_send_command(MOUSE_CMD_SET_DEFAULTS)) {
        debug_write("mouse: set defaults failed\n");
        return 0;
    }
    
    /* 5. Sample rate ayarla (100 Hz) - DÜZELTİLDİ: Parametre de AUX'a gönderilmeli */
    if (!mouse_send_command(MOUSE_CMD_SET_SAMPLE_RATE)) {
        debug_write("mouse: set sample rate command failed\n");
        return 0;
    }
    /* Parametreyi de mouse_send_command veya ps2_write_command(0xD4) ile atıyoruz */
    ps2_write_command((unsigned char)PS2_CMD_SEND_TO_AUX);
    ps2_write_data((unsigned char)100);
    ps2_read_data(); /* ACK */
    
    /* 6. Açıkça stream mode'a geç; bazı sanal cihazlar reset sonrası remote
     * mode'u koruyabiliyor ve bu durumda yalnızca ilk paketi yollar. */
    if (!mouse_send_command(MOUSE_CMD_SET_STREAM_MODE)) {
        debug_write("mouse: set stream mode failed\n");
        return 0;
    }

    /* 7. Reporting'i (Kesme Üretimini) etkinleştir */
    if (!mouse_send_command(MOUSE_CMD_ENABLE_REPORTING)) {
        debug_write("mouse: enable reporting failed\n");
        return 0;
    }
    
    debug_write("mouse: PS/2 mouse initialized successfully\n");
    return 1;
}

/* Mouse IRQ handler - Düzeltilmiş Senkronizasyon */
static void mouse_process_byte(uint8_t data)
{
    /* A packet always starts with bit 3 set.  Resynchronise instead of
     * permanently waiting on a corrupt three-byte frame. */
    if (packet_index == 0 && (data & 0x08) == 0) return;
    if (packet_index == 0 && (data & 0xC0) != 0) return; /* overflow */
    mouse_packet[packet_index++] = data;
    if (packet_index >= expected_packet_size) {
        mouse_handle_packet((uint8_t *)mouse_packet);
        packet_index = 0;
    }
}

static void mouse_driver_irq(void)
{
    /* IRQ12 itself is the AUX source.  Do not re-check status bit 5 here:
     * on some i8042/QEMU combinations that bit can clear between the IRQ and
     * this read. Leaving 0x60 unread fills the controller buffer and causes
     * exactly the symptom "one packet, then the mouse stops". */
    mouse_process_byte(inb(PS2_DATA_PORT));
}

/* Mouse driver yapısı */
struct wistar_mouse_driver mouse_driver = {
    .base = {
        .name = "mouse",
        .os_name = "WistarOS",
        .type = WISTAR_DRIVER_MOUSE,
        .state = WISTAR_DRIVER_STATE_UNINITIALIZED,
        .version = {1, 0, 0, "Initial PS/2 mouse driver"},
        .irq = 12,
        .vendor_id = 0,
        .device_id = 0,
        .init = mouse_driver_init,
        .deinit = 0,
        .irq_handler = mouse_driver_irq,
        .ioctl = 0
    },
    .x = 0,
    .y = 0,
    .dx = 0,
    .dy = 0,
    .buttons = 0,
    .scroll_delta = 0,
    .packet_size = 3
};

/* Mouse paketini işle */
void mouse_handle_packet(uint8_t *packet)
{
    if (!packet) {
        return;
    }
    
    /* İlk byte'ın bit 3'ü her zaman 1 olmalı */
    if ((packet[0] & 0x08) == 0) {
        return;
    }
    
    /* X delta - 9-bit signed */
    int16_t dx = packet[1];
    if (packet[0] & 0x10) {
        dx |= 0xFF00;
    }
    
    /* Y delta - 9-bit signed (y direction inverted) */
    int16_t dy = packet[2];
    if (packet[0] & 0x20) {
        dy |= 0xFF00;
    }
    dy = -dy; /* Y eksenini ters çevir */
    
    /* Buton durumları */
    uint8_t buttons = 0;
    if (packet[0] & 0x01) buttons |= MOUSE_BUTTON_LEFT;
    if (packet[0] & 0x02) buttons |= MOUSE_BUTTON_RIGHT;
    if (packet[0] & 0x04) buttons |= MOUSE_BUTTON_MIDDLE;
    
    /* Scroll wheel (4-byte packet için) */
    int8_t scroll = 0;
    if (expected_packet_size >= 4) {
        scroll = (int8_t)packet[3];
    }
    
    /* Clamp before publishing the state so GUI never receives an invalid
     * coordinate and can safely use it for framebuffer indexing. */
    int32_t next_x = (int32_t)mouse_x + dx;
    int32_t next_y = (int32_t)mouse_y + dy;
    if (next_x < 0) next_x = 0;
    if (next_y < 0) next_y = 0;
    if (next_x > mouse_max_x) next_x = mouse_max_x;
    if (next_y > mouse_max_y) next_y = mouse_max_y;
    mouse_x = (int16_t)next_x;
    mouse_y = (int16_t)next_y;

    /* Driver durumunu güncelle */
    mouse_dx = dx;
    mouse_dy = dy;
    mouse_buttons = buttons;
    mouse_scroll_delta = scroll;
    
    /* Struct üyelerini güncelle */
    mouse_driver.x = mouse_x;
    mouse_driver.y = mouse_y;
    mouse_driver.dx = dx;
    mouse_driver.dy = dy;
    mouse_driver.buttons = buttons;
    mouse_driver.scroll_delta = scroll;
    
    /* This is a hot IRQ path. Serial logging on every packet stalls pointer
     * updates and can make the controller overrun its packet stream. */
}

/* Paket boyutunu ayarla */
void mouse_set_packet_size(uint8_t size)
{
    if (size >= 3 && size <= 5) {
        expected_packet_size = size;
        mouse_driver.packet_size = size;
        debug_write("mouse: packet size set to ");
        debug_write_hex8(size);
        debug_write("\n");
    }
}

void mouse_set_screen_size(uint16_t width, uint16_t height)
{
    mouse_max_x = width > 0 ? (int16_t)(width - 1) : 0;
    mouse_max_y = height > 0 ? (int16_t)(height - 1) : 0;
    if (mouse_x > mouse_max_x) mouse_x = mouse_max_x;
    if (mouse_y > mouse_max_y) mouse_y = mouse_max_y;
}

void mouse_set_position(int16_t x, int16_t y)
{
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > mouse_max_x) x = mouse_max_x;
    if (y > mouse_max_y) y = mouse_max_y;
    mouse_x = x;
    mouse_y = y;
    mouse_driver.x = x;
    mouse_driver.y = y;
}

void mouse_poll(void)
{
    /* Drain a bounded number of bytes so a broken device cannot stall the
     * kernel loop.  Status bit 0 means output full, bit 5 identifies AUX. */
    for (uint8_t i = 0; i < 8; ++i) {
        uint8_t status = inb(PS2_COMMAND_PORT);
        if (!(status & 0x01) || !(status & 0x20)) break;
        mouse_process_byte(inb(PS2_DATA_PORT));
    }
}

/* Mouse pozisyonunu oku */
uint8_t mouse_get_position(int16_t *x, int16_t *y)
{
    if (!x || !y) {
        return 0;
    }
    
    /* Önce USB mouse pozisyonunu dene */
    if (usb_mouse_get_position(x, y)) {
        return 1;
    }
    
    /* USB mouse yoksa PS/2 mouse pozisyonunu kullan */
    *x = mouse_x;
    *y = mouse_y;
    return 1;
}

/* Mouse delta'yı oku */
uint8_t mouse_get_delta(int8_t *dx, int8_t *dy)
{
    if (!dx || !dy) {
        return 0;
    }
    
    /* Önce USB mouse delta'yı dene */
    if (usb_mouse_get_delta(dx, dy)) {
        return 1;
    }
    
    /* USB mouse yoksa PS/2 mouse delta'yı kullan */
    *dx = mouse_dx;
    *dy = mouse_dy;
    
    /* Delta'yı sıfırla */
    mouse_dx = 0;
    mouse_dy = 0;
    
    return 1;
}

/* Buton durumunu oku */
uint8_t mouse_get_buttons(void)
{
    /* PS/2 mouse buttons */
    uint8_t ps2_buttons = mouse_buttons;
    
    /* USB mouse buttons varsa, onları da birleştir */
    uint8_t usb_buttons = usb_mouse_get_buttons();
    
    /* Her iki kaynaktan da buton durumlarını birleştir */
    return ps2_buttons | usb_buttons;
}

/* Scroll delta'yı oku */
uint8_t mouse_get_scroll_delta(void)
{
    uint8_t scroll = mouse_scroll_delta;
    mouse_scroll_delta = 0;
    return scroll;
}
