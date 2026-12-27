#include "common/system.h"

/* Bir işçi en fazla bir kilidi bekler. Sahip zincirinde aynı işçi
   ikinci kez görülürse zincirin tekrarlanan bölümü gerçek bir döngüdür.
   Boş ve dolu tampon beklemeleri sahiplik kenarı oluşturmaz. */
static int detect_cycle(void) {
    int visited[MAX_WORKERS] = {0};
    for (int i = 0; i < sys.size; ++i) {
        Worker *w = &sys.workers[i];
        while (w && !visited[w - sys.workers]) {
            visited[w - sys.workers] = i + 1;
            w = w->waiting ? w->waiting->owner : NULL;
        }
        if (!w || visited[w - sys.workers] != i + 1) continue;
        Worker *first = w;
        event("KİLİTLENME: döngüsel bekleme tespit edildi");
        do {
            Buffer *b = w->waiting;
            event("%s -> %c kilidi -> %s", w->id, b->name, b->owner->id);
            w = b->owner;
        } while (w != first);
        return 1;
    }
    return 0;
}

/* Ana iş parçacığı 50 ms arayla tutarlı bir grafik görüntüsü alır.
   Kurtarma sinyali kilitleri zorla açmaz. Sahipler kendileri bırakır. */
void monitor(void) {
    while (now_ns() < sys.end) {
        delay_ms(50);
        pthread_mutex_lock(&sys.state);
        if (!sys.recovered && detect_cycle()) {
            sys.recovered = 1;
            event("Kurtarma: deney kilitleri bırakılacak");
            printf("Kilitlenme tespit edildi. İşçiler serbest bırakılıyor.\n");
            pthread_cond_broadcast(&sys.changed);
        }
        pthread_mutex_unlock(&sys.state);
    }
}
