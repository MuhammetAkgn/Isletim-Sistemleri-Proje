/*
 * monitor.c - Kilitlenme tespiti, bloke işçi ve kaynak çekişmesi izleme.
 *
 * İzleyici her taramada state kilidini alır. Bu sırada hiçbir işçi sahiplik
 * veya bekleme durumunu değiştiremediği için grafik tutarlı bir görüntüdür.
 *
 * Tespit iki adımdır:
 *   1. İndirgeme: ilerleyebilen işçilerden başlanır, onların uyandırabileceği
 *      işçiler de ilerleyebilir sayılır. Değişiklik kalmayınca işaretsiz
 *      kalan işçileri uyandırabilecek kimse yoktur, yani kalıcı blokedirler.
 *   2. Döngü arama: bloke işçiler arasında bekleme grafiği (wait-for graph)
 *      izlenir ve döngüsel bekleme bulunur.
 * Böylece hem kilit sahipliğinden hem de karşılıklı dolu ya da boş
 * tamponlardan doğan kilitlenmeler yakalanır.
 */
#include "common/system.h"
#include "common/utils.h"
#include <stdarg.h>

enum {
    SCAN_MS = 50,            /* tarama aralığı                              */
    LONG_BLOCK_MS = 1000,    /* bundan uzun beklemeler günlüğe yazılır      */
    SHOWN = 3                /* terminale ayrıntılı yazılan kilitlenme      */
};

/* Satırı günlüğe, ilk birkaç kilitlenme için terminale de yazar. */
static void report(const char *format, ...) {
    char line[512];
    va_list args;
    va_start(args, format);
    vsnprintf(line, sizeof line, format, args);
    va_end(args);
    event("%s", line);
    if (sys.log != stdout && sys.deadlocks <= SHOWN) printf("%s\n", line);
}

/* other, w'nin beklediği yeri açabilir veya veriyi koyabilir mi? */
static int can_supply(const Worker *other, const Worker *w) {
    return w->need == WAIT_SPACE ? other->input == w->waiting
                                 : other->output == w->waiting;
}

/* free_[i]: i numaralı işçinin ilerleyebildiği biliniyor. Doluluk yalnızca
   tampon sahipsizken okunur, çünkü sahip onu state kilidi olmadan değiştirir. */
static int can_progress(const Worker *w, const int *free_) {
    if (w->need == RUNNING) return 1;
    const Buffer *b = w->waiting;
    if (b->owner) return free_[b->owner - sys.workers];
    if (w->need == WAIT_LOCK) return 1;
    if (w->need == WAIT_SPACE ? !buffer_full(b) : !buffer_empty(b)) return 1;
    for (int i = 0; i < sys.size; ++i)
        if (free_[i] && can_supply(&sys.workers[i], w)) return 1;
    return 0;
}

/* 1. adım. Kalıcı bloke işçi sayısını döndürür. */
static int reduce(int *free_) {
    int left = sys.size, changed = 1;
    while (changed) {
        changed = 0;
        for (int i = 0; i < sys.size; ++i)
            if (!free_[i] && can_progress(&sys.workers[i], free_)) {
                free_[i] = changed = 1;
                left--;
            }
    }
    return left;
}

/* Bloke bir işçinin beklediği işçi: kilidin sahibi, kilit boşsa yeri veya
   veriyi sağlayabilecek ilk işçi. Kimse yoksa NULL. */
static Worker *blocker(const Worker *w) {
    if (w->waiting->owner) return w->waiting->owner;
    for (int i = 0; i < sys.size; ++i)
        if (can_supply(&sys.workers[i], w)) return &sys.workers[i];
    return NULL;
}

/* 2. adım. Her bloke işçinin tek bir çıkış kenarı izlenir. Aynı zincirde bir
   işçiye ikinci kez gelinirse zincirin tekrarlanan bölümü döngüdür. */
static int find_cycle(const int *free_, Worker **cycle) {
    int visited[MAX_WORKERS] = {0};
    for (int i = 0; i < sys.size; ++i) {
        if (free_[i]) continue;
        Worker *w = &sys.workers[i];
        while (w && !visited[w - sys.workers]) {
            visited[w - sys.workers] = i + 1;
            w = blocker(w);
        }
        if (!w || visited[w - sys.workers] != i + 1) continue;
        int n = 0;
        Worker *first = w;
        do {
            cycle[n++] = w;
            w = blocker(w);
        } while (w != first);
        return n;
    }
    return 0;
}

static int holds_lock(const Worker *w) {
    for (int i = 0; i < MAX_BUFFERS; ++i)
        if (sys.buffers[i].owner == w) return 1;
    return 0;
}

/* Geri çekilince döngüyü gerçekten açacak işçiyi seçer: kilit tutan ya da
   elindeki öğeye yer bekleyen aktarıcı. Eşitlikte daha az geri çekilmiş
   olan seçilir, böylece hep aynı işçi kurban olmaz. */
static Worker *pick_victim(Worker **cycle, int n) {
    Worker *best = NULL;
    for (int i = 0; i < n; ++i) {
        Worker *w = cycle[i];
        if (!holds_lock(w) && !(w->need == WAIT_SPACE && w->input)) continue;
        if (!best || w->rollbacks + w->dropped < best->rollbacks + best->dropped)
            best = w;
    }
    return best;
}

/* Bloke işçinin tuttuğu ve beklediği kaynakları yazar. */
static void report_blocked(const Worker *w) {
    char held[MAX_BUFFERS + 1];
    int n = 0;
    for (int i = 0; i < MAX_BUFFERS; ++i)
        if (sys.buffers[i].owner == w) held[n++] = sys.buffers[i].name;
    held[n] = '\0';
    const Buffer *b = w->waiting;
    report("  %s bloke: tuttuğu %s, beklediği %c %s%s (%.1f ms)", w->id,
           n ? held : "-", b->name,
           w->need == WAIT_LOCK ? "kilidi, sahibi " :
           w->need == WAIT_SPACE ? "tamponunda yer" : "tamponunda veri",
           w->need == WAIT_LOCK && b->owner ? b->owner->id : "",
           (now_ns() - w->since) / 1e6);
}

/* Bu kilitlenme daha önce bildirildi mi? Her acquire çağrısının numarası
   farklı olduğundan aynı bekleme ikinci kez sayılmaz. */
static int already_reported(Worker **cycle, int n) {
    for (int i = 0; i < n; ++i)
        if (cycle[i]->reported != cycle[i]->op) return 0;
    return 1;
}

static void check_deadlock(void) {
    int free_[MAX_WORKERS] = {0};
    Worker *cycle[MAX_WORKERS];
    int blocked = reduce(free_);
    if (!blocked) return;
    int n = find_cycle(free_, cycle);
    if (!n || already_reported(cycle, n)) return;

    /* Döngü, son üyesi beklemeye başladığı anda kapanmıştır. */
    int64_t formed = 0;
    for (int i = 0; i < n; ++i) {
        cycle[i]->reported = cycle[i]->op;
        if (cycle[i]->since > formed) formed = cycle[i]->since;
    }
    int64_t delay = now_ns() - formed;
    sys.deadlocks++;
    sys.detect_ns += delay;

    report("KİLİTLENME #%lld: döngüsel bekleme tespit edildi "
           "(%d işçi döngüde, %d işçi bloke, gecikme %.1f ms)",
           sys.deadlocks, n, blocked, delay / 1e6);
    for (int i = 0; i < n; ++i)
        report("  %s -> %c %s -> %s", cycle[i]->id, cycle[i]->waiting->name,
               cycle[i]->need == WAIT_LOCK ? "kilidi" : "tamponu",
               cycle[(i + 1) % n]->id);
    for (int i = 0; i < sys.size; ++i)
        if (!free_[i]) report_blocked(&sys.workers[i]);

    Worker *victim = pick_victim(cycle, n);
    if (victim) {
        /* Kilit zorla açılmaz. Kurban uyanır ve kendisi geri çekilir. */
        victim->cancel = 1;
        sys.resolved++;
        report("  Kurtarma: %s geri çekilecek", victim->id);
        pthread_cond_broadcast(&sys.changed);
    } else {
        report("  Kurtarma yapılamadı: geri çekilebilecek işçi yok");
    }
    if (sys.deadlocks == SHOWN && sys.log != stdout)
        printf("Sonraki kilitlenmeler yalnızca günlüğe yazılacak.\n");
    fflush(stdout);
}

/* Kaynak çekişmesi: her kilit için aynı anda bekleyen işçi sayısı ölçülür,
   yeni en yüksek değer günlüğe yazılır. */
static void check_contention(void) {
    int queue[MAX_BUFFERS] = {0};
    for (int i = 0; i < sys.size; ++i) {
        const Worker *w = &sys.workers[i];
        if (w->need == WAIT_LOCK && w->waiting->owner)
            queue[w->waiting - sys.buffers]++;
    }
    for (int i = 0; i < MAX_BUFFERS; ++i) {
        Buffer *b = &sys.buffers[i];
        if (queue[i] <= b->max_queue) continue;
        b->max_queue = queue[i];
        event("ÇEKİŞME: %c kilidini %d işçi bekliyor, sahibi %s", b->name,
              queue[i], b->owner->id);
    }
}

/* Kilitlenme olmasa da uzun süredir bekleyen işçi bir kez bildirilir. */
static void check_long_blocks(void) {
    int64_t now = now_ns();
    for (int i = 0; i < sys.size; ++i) {
        Worker *w = &sys.workers[i];
        if (w->need == RUNNING || w->warned == w->op ||
            now - w->op_start < (int64_t)LONG_BLOCK_MS * NS_MS) continue;
        w->warned = w->op;
        sys.long_blocks++;
        event("UZUN BLOKE: %s, %.0f ms'dir %c için bekliyor", w->id,
              (now - w->op_start) / 1e6, w->waiting->name);
    }
}

/* Ana iş parçacığında, deney süresi dolana kadar çalışır. */
void monitor(void) {
    while (now_ns() < sys.end) {
        delay_ms(SCAN_MS);
        pthread_mutex_lock(&sys.state);
        sys.scans++;
        check_contention();
        check_long_blocks();
        check_deadlock();
        pthread_mutex_unlock(&sys.state);
    }
}
