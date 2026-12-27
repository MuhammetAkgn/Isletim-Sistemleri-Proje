/*
 * sync.c - Senkronizasyon: tampon kilitleri ve koşullu bekleme.
 *
 * Her tamponun en fazla bir sahibi vardır ve sahiplik, tamponun kilididir.
 * Sahiplik kaydını tek bir pthread mutex (state) korur. İşçiler kilit, boş
 * yer veya veri beklerken state üzerindeki koşul değişkeninde uyur. Böylece
 * işlemci harcanmaz ve izleyici tüm bekleme ilişkilerini tek kilitle,
 * tutarlı bir görüntü olarak okuyabilir.
 */
#include "common/system.h"
#include "common/utils.h"

/* Karşılıklı dışlama: owner alanı yalnızca NULL iken ve state kilidi
   altında değiştirilir. İki işçi aynı tamponu aynı anda alamaz. */
static void claim(Worker *w, Buffer *b) {
    b->owner = w;
    event("%s %c kilidini aldı", w->id, b->name);
}

/* Kilidi bırakır ve bekleyenleri uyandırır. Çağıran state kilidini tutar. */
void release(Worker *w, Buffer *b) {
    event("%s %c kilidini bıraktı", w->id, b->name);
    b->owner = NULL;
    pthread_cond_broadcast(&sys.changed);
}

/* Geçen süreyi şimdiki bekleme nedenine yazar ve yeni nedene geçer. */
static void change_need(Worker *w, Buffer *b, WaitKind need) {
    int64_t now = now_ns();
    if (w->need != RUNNING) w->blocked_ns[w->need] += now - w->since;
    else w->op_start = now;
    w->need = need;
    w->waiting = need == RUNNING ? NULL : b;
    w->since = now;
}

/* İşçiyi uyutur. pthread_cond_wait state kilidini atomik olarak bırakır ve
   dönmeden önce geri alır. Uyanan işçi koşulu acquire içinde yeniden sınar.
   Bu sırada koşul hâlâ sağlanmıyorsa aynı bekleme sürüyor sayılır. */
static void wait_for(Worker *w, Buffer *b, WaitKind need) {
    if (w->need == RUNNING) w->waits++;
    if (need == WAIT_LOCK && !w->contended) {
        w->contended = 1;
        w->contentions++;
        b->contentions++;
    }
    if (w->need != need) {
        change_need(w, b, need);
        if (need == WAIT_LOCK)
            event("%s bekliyor: %c kilidi (%s)", w->id, b->name, b->owner->id);
        else
            event("%s bekliyor: %c tamponu %s", w->id, b->name,
                  need == WAIT_SPACE ? "dolu" : "boş");
    }
    pthread_cond_wait(&sys.changed, &sys.state);
}

/* Tamponun kilidini, yazma için boş yer veya okuma için veri varken alır.
   Kilit ile koşul tek adımda sınandığından koşulu bekleyen işçi kilidi
   tutmaz ve diğerlerini engellemez. ACQUIRED dışındaki sonuçlarda kilit
   alınmamıştır. */
Result acquire(Worker *w, Buffer *b, int writing) {
    Result result = STOPPED;
    pthread_mutex_lock(&sys.state);
    w->op++;
    w->contended = w->cancel = 0;
    while (!sys.stop && now_ns() < sys.end) {
        if (w->cancel) {
            result = CANCELLED;
            break;
        }
        WaitKind need = RUNNING;
        if (b->owner) need = WAIT_LOCK;   /* sahipliyken doluluk okunmaz */
        else if (writing && buffer_full(b)) need = WAIT_SPACE;
        else if (!writing && buffer_empty(b)) need = WAIT_ITEM;
        if (need == RUNNING) {
            claim(w, b);
            result = ACQUIRED;
            break;
        }
        wait_for(w, b, need);
    }
    if (w->need != RUNNING) change_need(w, NULL, RUNNING);
    pthread_mutex_unlock(&sys.state);
    return result;
}

/* Ekleme bittikten sonra sayaç ve günlük güncellenir, kilit bırakılır. */
void finish_put(Worker *w, Buffer *b, int value) {
    pthread_mutex_lock(&sys.state);
    w->produced++;
    event("%s üretti %d -> %c (%d/%d)", w->id, value, b->name, b->count,
          b->capacity);
    release(w, b);
    pthread_mutex_unlock(&sys.state);
}

/* Çıkarma bittikten sonra sayaç ve günlük güncellenir, kilit bırakılır. */
void finish_take(Worker *w, Buffer *b, int value) {
    pthread_mutex_lock(&sys.state);
    w->consumed++;
    event("%s tüketti %c -> %d (%d/%d)", w->id, b->name, value, b->count,
          b->capacity);
    release(w, b);
    pthread_mutex_unlock(&sys.state);
}
