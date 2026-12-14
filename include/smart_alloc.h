#ifndef SMART_ALLOC_H
#define SMART_ALLOC_H

#include <stdint.h>

/*
 * WistarOS — Smart Page Allocator (Öngörülü Sayfa Tahsisi)
 *
 * Tracks per-program allocation history across launches.
 * After enough data, predicts how many pages a program will
 * need and pre-allocates upfront to avoid repeated requests.
 *
 * Design by Ömer Kerim — kağıt üstünden koda.
 */

#define SPA_HISTORY_WINDOW   40   /* Son 40 açılışa bak */
#define SPA_MAX_PROGRAMS     64   /* Takip edilecek max program sayısı */
#define SPA_MIN_LAUNCHES      5   /* Tahmin için minimum açılış sayısı */
#define SPA_BUFFER_PERCENT   10   /* Tahminin %10 fazlasını ver (güvenlik) */

/* Bir programın tahsis geçmişi */
struct alloc_profile {
    char     name[32];                          /* Program adı */
    uint64_t pages_per_session[SPA_HISTORY_WINDOW]; /* Her açılıştaki toplam sayfa */
    uint32_t total_launches;                    /* Toplam kaç kez açıldı */
    uint32_t history_index;                     /* Circular buffer index */
    uint64_t current_session_pages;             /* Bu oturumdaki toplam */
    uint64_t predicted_pages;                   /* Mevcut tahmin */
    uint8_t  active;                            /* Bu slot kullanılıyor mu */
};

/*
 * Smart allocator'ı başlat.
 */
void spa_init(void);

/*
 * Program açıldığında çağır — geçmişe göre tahmin döner.
 * Eğer yeterli veri yoksa 0 döner (tahmin yok).
 */
uint64_t spa_program_start(const char *program_name);

/*
 * Program her sayfa istediğinde çağır — geçmişi günceller.
 * pages: bu istekteki sayfa sayısı.
 */
void spa_record_allocation(const char *program_name, uint64_t pages);

/*
 * Program kapandığında çağır — oturumu sonlandır, geçmişe yaz.
 */
void spa_program_end(const char *program_name);

/*
 * Bir program için mevcut tahmini al.
 * 0 dönerse henüz yeterli veri yok.
 */
uint64_t spa_get_prediction(const char *program_name);

/*
 * Debug: tüm profilleri serial'a yaz.
 */
void spa_dump_profiles(void);

#endif
