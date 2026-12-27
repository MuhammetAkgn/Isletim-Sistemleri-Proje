#include "common/system.h"
#include <stdlib.h>
#include <string.h>

System sys = {
    .state = PTHREAD_MUTEX_INITIALIZER,
    .changed = PTHREAD_COND_INITIALIZER
};

/* Sonuçlar işçiler birleştirildikten sonra okunur. Verim, ara
   aktarımlar dahil tamamlanmış tüketici işlemlerinin hızıdır. */
static int summary(void) {
    long long produced = 0, consumed = 0, completed = 0;
    long long waits = 0, blocked = 0, conflicts = 0;
    int valid = 1;
    double elapsed = (now_ns() - sys.start) / 1e9;
    fprintf(sys.log, "\nİşçi | üretilen | tüketilen | tamamlanan | bekleme | bloke_ms | çekişme\n");
    for (int i = 0; i < sys.size; ++i) {
        Worker *w = &sys.workers[i];
        fprintf(sys.log, "ISCI %s %lld %lld %lld %lld %.3f %lld\n",
                w->id, w->produced, w->consumed, w->completed, w->waits,
                w->blocked_ns / 1e6, w->contentions);
        produced += w->produced;
        consumed += w->consumed;
        completed += w->completed;
        waits += w->waits;
        blocked += w->blocked_ns;
        conflicts += w->contentions;
    }
    long long added = 0, removed = 0;
    for (int i = 0; i < MAX_BUFFERS; ++i) {
        Buffer *b = &sys.buffers[i];
        if (!b->capacity) continue;
        fprintf(sys.log, "TAMPON %c eklenen=%lld çıkan=%lld kalan=%d kapasite=%d\n",
                b->name, b->added, b->removed, b->count, b->capacity);
        if (b->count < 0 || b->count > b->capacity || b->owner ||
            b->added - b->removed != b->count) valid = 0;
        added += b->added;
        removed += b->removed;
    }
    if (added != produced || removed != consumed) valid = 0;
    char result[512];
    snprintf(result, sizeof result,
             "ÖZET süre_s=%.3f üretilen=%lld tüketilen=%lld tamamlanan=%lld "
             "verim=%.2f bekleme=%lld ort_ms=%.4f bloke_ms=%.3f çekişme=%lld "
             "kilitlenme=%d denge=%s\n",
             elapsed, produced, consumed, completed, completed / elapsed,
             waits, waits ? blocked / 1e6 / waits : 0.0, blocked / 1e6,
             conflicts, sys.recovered, valid ? "OK" : "HATA");
    fputs(result, sys.log);
    fputs(result, stdout);
    return valid;
}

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
    sys.start = now_ns();
    sys.end = sys.start + (int64_t)sys.seconds * 1000000000;
    if (started != sys.size) {
        sys.stop = 1;
        sys.end = sys.start;
    }
    event("Başlangıç: %d işçi, %d saniye", started, sys.seconds);
    pthread_mutex_unlock(&sys.state);
    monitor();
    pthread_mutex_lock(&sys.state);
    sys.stop = 1;
    pthread_cond_broadcast(&sys.changed);
    pthread_mutex_unlock(&sys.state);
    for (int i = 0; i < started; ++i)
        pthread_join(sys.workers[i].thread, NULL);
    return started == sys.size && summary();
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
