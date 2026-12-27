/*
 * main.c - Program akışı: ayarları oku, işçileri başlat, süre dolana kadar
 *          izle, düzenli biçimde durdur ve ölçümleri özetle.
 */
#include "common/system.h"
#include "common/utils.h"
#include <stdlib.h>
#include <string.h>

/* Mutex ve koşul değişkeni statik olarak hazırlanır, kalan alanlar sıfırdır. */
System sys = {
    .state = PTHREAD_MUTEX_INITIALIZER,
    .changed = PTHREAD_COND_INITIALIZER
};

static double blocked_ms(const Worker *w) {
    return (w->blocked_ns[WAIT_LOCK] + w->blocked_ns[WAIT_SPACE] +
            w->blocked_ns[WAIT_ITEM]) / 1e6;
}

/* Her işçi için bir ISCI satırı yazar ve toplamları t içinde biriktirir. */
static void worker_table(Worker *t) {
    fprintf(sys.log, "\nİşçi | üretilen | tüketilen | tamamlanan | bekleme | "
            "bloke_ms | kilit_ms | dolu_ms | boş_ms | çekişme | geri_çekilme\n");
    for (int i = 0; i < sys.size; ++i) {
        const Worker *w = &sys.workers[i];
        fprintf(sys.log, "ISCI %s %lld %lld %lld %lld %.3f %.3f %.3f %.3f %lld %lld\n",
                w->id, w->produced, w->consumed, w->completed, w->waits,
                blocked_ms(w), w->blocked_ns[WAIT_LOCK] / 1e6,
                w->blocked_ns[WAIT_SPACE] / 1e6, w->blocked_ns[WAIT_ITEM] / 1e6,
                w->contentions, w->rollbacks);
        t->produced += w->produced;
        t->consumed += w->consumed;
        t->completed += w->completed;
        t->dropped += w->dropped;
        t->waits += w->waits;
        t->contentions += w->contentions;
        for (int k = 0; k < WAIT_KINDS; ++k) t->blocked_ns[k] += w->blocked_ns[k];
    }
}

/* Her tampon için bir satır yazar. Doğruluk koşulları sağlanıyorsa 1 döner:
   kilit bırakılmış, doluluk sınırlar içinde, eklenen - çıkan = kalan ve
   tampon sayaçları işçi sayaçlarıyla aynı. */
static int buffer_table(const Worker *t) {
    long long added = 0, removed = 0;
    int valid = 1;
    for (int i = 0; i < MAX_BUFFERS; ++i) {
        const Buffer *b = &sys.buffers[i];
        if (!b->capacity) continue;
        fprintf(sys.log, "TAMPON %c eklenen=%lld çıkan=%lld kalan=%d kapasite=%d "
                "çekişme=%lld en_uzun_kuyruk=%d\n", b->name, b->added, b->removed,
                b->count, b->capacity, b->contentions, b->max_queue);
        if (b->count < 0 || b->count > b->capacity || b->owner ||
            b->added - b->removed != b->count) valid = 0;
        added += b->added;
        removed += b->removed;
    }
    return valid && added == t->produced && removed == t->consumed;
}

/* Sonuçlar işçiler birleştirildikten sonra okunur. Verim, ara aktarımlar
   dahil tamamlanmış tüketici işlemlerinin hızıdır. */
static int summary(int64_t cpu) {
    Worker t = {.id = "toplam"};
    double elapsed = (now_ns() - sys.start) / 1e9;
    worker_table(&t);
    int valid = buffer_table(&t);
    double blocked = blocked_ms(&t);

    char result[1024];
    snprintf(result, sizeof result,
             "ÖZET süre_s=%.3f üretilen=%lld tüketilen=%lld tamamlanan=%lld "
             "verim=%.2f bekleme=%lld ort_ms=%.4f bloke_ms=%.3f bloke_yüzde=%.2f "
             "çekişme=%lld cpu_yüzde=%.2f kilitlenme=%lld kilitlenme_dk=%.2f "
             "çözülen=%lld tespit_ms=%.2f tarama=%lld atılan=%lld uzun_bloke=%lld denge=%s\n",
             elapsed, t.produced, t.consumed, t.completed, t.completed / elapsed,
             t.waits, t.waits ? blocked / t.waits : 0.0, blocked,
             blocked / (elapsed * 10.0 * sys.size), t.contentions,
             cpu / (elapsed * 1e7), sys.deadlocks, sys.deadlocks * 60 / elapsed,
             sys.resolved,
             sys.deadlocks ? sys.detect_ns / 1e6 / sys.deadlocks : 0.0,
             sys.scans, t.dropped, sys.long_blocks, valid ? "OK" : "HATA");
    fputs(result, sys.log);
    if (sys.log != stdout) fputs(result, stdout);
    return valid;
}

/* İşçileri başlatır, izler ve durdurur. Başarılıysa 1 döner. */
static int run(void) {
    /* Başlangıç kilidi, tüm işçilerin aynı zaman aralığını kullanmasını sağlar. */
    pthread_mutex_lock(&sys.state);
    int started = 0;
    for (; started < sys.size; ++started) {
        Worker *w = &sys.workers[started];
        int err = pthread_create(&w->thread, NULL, w->input ? consumer : producer, w);
        if (err) {
            fprintf(stderr, "%s başlatılamadı: %s\n", w->id, strerror(err));
            break;
        }
    }
    int64_t cpu = cpu_ns();
    sys.start = now_ns();
    sys.end = sys.start + (int64_t)sys.seconds * 1000000000;
    if (started != sys.size) {
        sys.stop = 1;
        sys.end = sys.start;
    }
    event("Başlangıç: %d işçi, %d saniye", started, sys.seconds);
    pthread_mutex_unlock(&sys.state);

    monitor();

    /* Süre doldu: bekleyen herkesi uyandır ve bitmelerini bekle. */
    pthread_mutex_lock(&sys.state);
    sys.stop = 1;
    pthread_cond_broadcast(&sys.changed);
    pthread_mutex_unlock(&sys.state);
    for (int i = 0; i < started; ++i)
        pthread_join(sys.workers[i].thread, NULL);
    return started == sys.size && summary(cpu_ns() - cpu);
}

int main(int argc, char **argv) {
    if (argc < 2 || argc > 3) {
        fprintf(stderr, "Kullanım: %s yapılandırma [log dosyası]\n", argv[0]);
        return EXIT_FAILURE;
    }
    if (!parse_config(argv[1])) return EXIT_FAILURE;
    for (int i = 0; i < MAX_BUFFERS; ++i) {
        Buffer *b = &sys.buffers[i];
        if (!b->capacity) continue;
        b->items = calloc((size_t)b->capacity, sizeof(int));
        if (!b->items) { perror("calloc"); return EXIT_FAILURE; }
    }
    sys.log = argc == 3 ? fopen(argv[2], "w") : stdout;
    if (!sys.log) { perror(argv[2]); return EXIT_FAILURE; }
    if (sys.log != stdout) printf("Çalışıyor: %s, %d saniye\n", argv[1], sys.seconds);
    fflush(stdout);

    int ok = run();
    if (ferror(sys.log) || (sys.log != stdout && fclose(sys.log))) {
        fprintf(stderr, "Log yazma hatası\n");
        ok = 0;
    }
    for (int i = 0; i < MAX_BUFFERS; ++i) free(sys.buffers[i].items);
    pthread_cond_destroy(&sys.changed);
    pthread_mutex_destroy(&sys.state);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
