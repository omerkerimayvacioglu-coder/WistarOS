#ifndef DRIVER_H
#define DRIVER_H

#include <stdint.h>

/*
 * WistarOS Driver Framework
 * Sistematik kernel driver yönetimi için tip tanımlamaları
 */

/* Driver tipleri */
enum wistar_driver_type {
    WISTAR_DRIVER_UNKNOWN = 0,
    WISTAR_DRIVER_KEYBOARD,
    WISTAR_DRIVER_MOUSE,
    WISTAR_DRIVER_STORAGE,
    WISTAR_DRIVER_NETWORK,
    WISTAR_DRIVER_DISPLAY,
    WISTAR_DRIVER_AUDIO,
    WISTAR_DRIVER_USB,
    WISTAR_DRIVER_MAX
};

/* Driver durumları */
enum wistar_driver_state {
    WISTAR_DRIVER_STATE_UNINITIALIZED = 0,
    WISTAR_DRIVER_STATE_INITIALIZING,
    WISTAR_DRIVER_STATE_RUNNING,
    WISTAR_DRIVER_STATE_PAUSED,
    WISTAR_DRIVER_STATE_ERROR,
    WISTAR_DRIVER_STATE_REMOVED
};

/* Driver versiyon bilgisi */
struct wistar_driver_version {
    uint8_t major;
    uint8_t minor;
    uint8_t patch;
    const char *build_info;
};

/* Driver fonksiyon imzaları */
typedef uint8_t (*driver_init_fn)(void);
typedef void (*driver_irq_fn)(void);
typedef void (*driver_deinit_fn)(void);
typedef uint8_t (*driver_ioctl_fn)(uint64_t request, void *arg);

/* Temel driver yapısı */
struct wistar_driver {
    const char *name;                    /* Driver adı */
    const char *os_name;                 /* OS adı: "WistarOS" */
    enum wistar_driver_type type;        /* Driver tipi */
    enum wistar_driver_state state;      /* Mevcut durum */
    struct wistar_driver_version version; /* Versiyon bilgisi */
    uint8_t irq;                         /* IRQ numarası (0 = yok) */
    uint16_t vendor_id;                  /* Vendor ID (PCI için) */
    uint16_t device_id;                  /* Device ID (PCI için) */
    
    /* Driver fonksiyonları */
    driver_init_fn init;
    driver_deinit_fn deinit;
    driver_irq_fn irq_handler;
    driver_ioctl_fn ioctl;
};

/* Mouse driver özel veri yapısı */
struct wistar_mouse_driver {
    struct wistar_driver base;           /* Temel driver */
    int16_t x;                           /* X pozisyonu */
    int16_t y;                           /* Y pozisyonu */
    int8_t dx;                           /* X delta */
    int8_t dy;                           /* Y delta */
    uint8_t buttons;                     /* Buton durumları (bit field) */
    uint8_t scroll_delta;                /* Scroll delta */
    uint8_t packet_size;                 /* Mouse paket boyutu */
};

/* SSD/Storage driver özel veri yapısı */
struct wistar_storage_driver {
    struct wistar_driver base;           /* Temel driver */
    uint64_t total_blocks;               /* Toplam blok sayısı */
    uint32_t block_size;                 /* Blok boyutu (genelde 512) */
    uint64_t total_size;                 /* Toplam kapasite (byte) */
    const char *model;                   /* Disk modeli */
    const char *serial;                  /* Seri numarası */
    uint8_t is_ssd;                      /* SSD mi? */
    uint8_t is_removable;                /* Çıkarılabilir mi? */
};

/* Framework fonksiyonları */
void driver_framework_init(void);
uint8_t driver_register(const struct wistar_driver *driver);
uint8_t driver_init_all(void);
void driver_dispatch_irq(uint8_t irq);
uint8_t driver_count(void);

/* Driver durum sorgulama */
const char* driver_type_to_string(enum wistar_driver_type type);
const char* driver_state_to_string(enum wistar_driver_state state);

#endif
