/*
 * WistarOS — Smart Page Allocator (Öngörülü Sayfa Tahsisi)
 *
 * Her programın sayfa tahsis geçmişini takip eder.
 * Son N açılışa bakarak gelecek ihtiyacı tahmin eder
 * ve fazladan sayfa önceden ayırır.
 *
 * Örnek senaryo:
 *   Program "editor" her açılışta 80 sayfa istiyor,
 *   sonra 40 daha istiyor → toplam 120.
 *   40 açılış sonra kernel bunu öğrenir:
 *   "Bu program hep ~120 sayfa kullanıyor, baştan 132 vereyim"
 *   (120 + %10 buffer = 132)
 */

#include "../include/smart_alloc.h"
#include "../include/debug.h"
#include "../include/string.h"

static struct alloc_profile profiles[SPA_MAX_PROGRAMS];
static uint32_t profile_count = 0;

void spa_init(void)
{
    debug_write("spa: initializing smart page allocator\n");

    for (uint32_t i = 0; i < SPA_MAX_PROGRAMS; i++) {
        profiles[i].active = 0;
        profiles[i].total_launches = 0;
        profiles[i].history_index = 0;
        profiles[i].current_session_pages = 0;
        profiles[i].predicted_pages = 0;

        for (uint32_t j = 0; j < SPA_HISTORY_WINDOW; j++) {
            profiles[i].pages_per_session[j] = 0;
        }
    }

    profile_count = 0;
    debug_write("spa: ready (window=");
    debug_write_hex64(SPA_HISTORY_WINDOW);
    debug_write(", max_programs=");
    debug_write_hex64(SPA_MAX_PROGRAMS);
    debug_write(")\n");
}

/* ---- internal: profil bul veya oluştur ---- */

static struct alloc_profile *find_profile(const char *name)
{
    for (uint32_t i = 0; i < SPA_MAX_PROGRAMS; i++) {
        if (profiles[i].active) {
            /* basit strcmp */
            const char *a = profiles[i].name;
            const char *b = name;
            uint8_t match = 1;

            while (*a && *b) {
                if (*a != *b) {
                    match = 0;
                    break;
                }
                a++;
                b++;
            }
            if (*a != *b) {
                match = 0;
            }

            if (match) {
                return &profiles[i];
            }
        }
    }

    return 0;
}

static struct alloc_profile *create_profile(const char *name)
{
    if (profile_count >= SPA_MAX_PROGRAMS) {
        debug_write("spa: WARNING — profile table full, cannot track '");
        debug_write(name);
        debug_write("'\n");
        return 0;
    }

    /* Boş slot bul */
    for (uint32_t i = 0; i < SPA_MAX_PROGRAMS; i++) {
        if (!profiles[i].active) {
            profiles[i].active = 1;
            strncpy(profiles[i].name, name, sizeof(profiles[i].name) - 1);
            profiles[i].name[sizeof(profiles[i].name) - 1] = '\0';
            profiles[i].total_launches = 0;
            profiles[i].history_index = 0;
            profiles[i].current_session_pages = 0;
            profiles[i].predicted_pages = 0;

            for (uint32_t j = 0; j < SPA_HISTORY_WINDOW; j++) {
                profiles[i].pages_per_session[j] = 0;
            }

            profile_count++;
            return &profiles[i];
        }
    }

    return 0;
}

/* ---- internal: tahmin hesapla ---- */

static uint64_t calculate_prediction(struct alloc_profile *p)
{
    if (p->total_launches < SPA_MIN_LAUNCHES) {
        return 0; /* Yeterli veri yok */
    }

    /*
     * Son N oturumun ortalamasını al.
     * N = min(total_launches, HISTORY_WINDOW)
     */
    uint32_t window = p->total_launches;
    if (window > SPA_HISTORY_WINDOW) {
        window = SPA_HISTORY_WINDOW;
    }

    uint64_t total = 0;
    uint64_t max_pages = 0;

    for (uint32_t i = 0; i < window; i++) {
        uint64_t val = p->pages_per_session[i];
        total += val;
        if (val > max_pages) {
            max_pages = val;
        }
    }

    uint64_t average = total / window;

    /*
     * Tahmin stratejisi:
     * - Ortalama ile maksimum arasında bir yere koy
     * - Ağırlıklı: %70 ortalama + %30 maksimum
     * - Sonra %10 buffer ekle
     *
     * Bu şekilde spike'ları tamamen görmezden gelmiyoruz
     * ama normal davranışa da aşırı tepki vermiyoruz.
     */
    uint64_t weighted = (average * 7 + max_pages * 3) / 10;

    /* %10 güvenlik tamponu ekle */
    uint64_t buffer = weighted * SPA_BUFFER_PERCENT / 100;
    if (buffer == 0 && weighted > 0) {
        buffer = 1; /* En az 1 sayfa tampon */
    }

    return weighted + buffer;
}

/* ---- public API ---- */

uint64_t spa_program_start(const char *program_name)
{
    struct alloc_profile *p = find_profile(program_name);

    if (!p) {
        p = create_profile(program_name);
        if (!p) {
            return 0;
        }
        debug_write("spa: new profile for '");
        debug_write(program_name);
        debug_write("'\n");
    }

    /* Yeni oturum başlat */
    p->current_session_pages = 0;

    /* Mevcut tahmini hesapla */
    p->predicted_pages = calculate_prediction(p);

    if (p->predicted_pages > 0) {
        debug_write("spa: prediction for '");
        debug_write(program_name);
        debug_write("' = ");
        debug_write_hex64(p->predicted_pages);
        debug_write(" pages (launch #");
        debug_write_hex64(p->total_launches + 1);
        debug_write(")\n");
    }

    return p->predicted_pages;
}

void spa_record_allocation(const char *program_name, uint64_t pages)
{
    struct alloc_profile *p = find_profile(program_name);
    if (!p) {
        return;
    }

    p->current_session_pages += pages;
}

void spa_program_end(const char *program_name)
{
    struct alloc_profile *p = find_profile(program_name);
    if (!p) {
        return;
    }

    /* Bu oturumun toplamını geçmişe yaz (circular buffer) */
    p->pages_per_session[p->history_index] = p->current_session_pages;
    p->history_index = (p->history_index + 1) % SPA_HISTORY_WINDOW;
    p->total_launches++;

    debug_write("spa: session end '");
    debug_write(program_name);
    debug_write("' used ");
    debug_write_hex64(p->current_session_pages);
    debug_write(" pages (total launches: ");
    debug_write_hex64(p->total_launches);
    debug_write(")\n");

    /* Tahmini güncelle */
    p->predicted_pages = calculate_prediction(p);
}

uint64_t spa_get_prediction(const char *program_name)
{
    struct alloc_profile *p = find_profile(program_name);
    if (!p) {
        return 0;
    }

    return p->predicted_pages;
}

void spa_dump_profiles(void)
{
    debug_write("spa: === PROFILE DUMP ===\n");

    for (uint32_t i = 0; i < SPA_MAX_PROGRAMS; i++) {
        if (!profiles[i].active) {
            continue;
        }

        struct alloc_profile *p = &profiles[i];

        debug_write("  [");
        debug_write(p->name);
        debug_write("] launches=");
        debug_write_hex64(p->total_launches);
        debug_write(" current_session=");
        debug_write_hex64(p->current_session_pages);
        debug_write(" prediction=");
        debug_write_hex64(p->predicted_pages);
        debug_write("\n");

        /* Son birkaç oturumu göster */
        uint32_t window = p->total_launches;
        if (window > SPA_HISTORY_WINDOW) {
            window = SPA_HISTORY_WINDOW;
        }
        if (window > 8) {
            window = 8; /* Dump'ta en fazla 8 göster */
        }

        debug_write("    history: ");
        for (uint32_t j = 0; j < window; j++) {
            debug_write_hex64(p->pages_per_session[j]);
            debug_write(" ");
        }
        debug_write("\n");
    }

    debug_write("spa: === END DUMP ===\n");
}
