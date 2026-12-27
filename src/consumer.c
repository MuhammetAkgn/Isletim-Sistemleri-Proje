/*
 * consumer.c - Tüketici iş parçacıkları.
 *
 *   Son tüketici (A>C)   : öğeyi alır ve w->ms boyunca işler.
 *   Aktarıcı     (A>C>B) : öğeyi alır, işler ve başka bir tampona ekler.
 *
 * Aktarımın iki düzeni vardır:
 *   Normal   : giriş kilidi bırakıldıktan sonra çıkış kilidi istenir. Hiçbir
 *              an iki kilit birlikte tutulmaz, kilit döngüsü oluşamaz.
 *   İç içe   : giriş kilidi tutulurken çıkış kilidi istenir (deadlock:1).
 *              A>C>B kilitleri A, B sırasıyla, B>C>A ise B, A sırasıyla alır.
 *              Bu zıt sıra üçüncü deneyde gerçek kilitlenmeler üretir.
 */
#include "common/system.h"
#include "common/utils.h"

/* Normal düzen. Deney bittiğinde 0 döner. */
static int transfer_or_consume(Worker *w) {
    Buffer *in = w->input, *out = w->output;
    if (acquire(w, in, 0) != ACQUIRED) return 0;
    int value = buffer_take(in);
    finish_take(w, in, value);

    /* Hesaplama ve çıkış beklemesi sırasında giriş kilidi tutulmaz.
       Süre biterse elde kalan öğe, tamamlanmamış iş olarak sayılır. */
    delay_ms(w->ms);
    if (now_ns() >= sys.end) return 0;
    if (out) {
        Result r = acquire(w, out, 1);
        if (r == STOPPED) return 0;
        if (r == CANCELLED) {
            /* Tamponlar karşılıklı dolu. Eldeki öğeden vazgeçilir, işçi
               girişinden yeni öğe alarak tıkanan tamponda yer açar. */
            pthread_mutex_lock(&sys.state);
            w->dropped++;
            event("%s vazgeçti: %d değeri atıldı", w->id, value);
            pthread_mutex_unlock(&sys.state);
            return 1;
        }
        buffer_put(out, value + 1);
        finish_put(w, out, value + 1);
    }
    w->completed++;
    return 1;
}

/* İç içe düzen. Öğe ancak iki kilit de alındıktan sonra taşınır. Bu yüzden
   iptal edilen aktarımda giriş kilidini bırakmak yeter, veri kaybolmaz. */
static int transfer_nested(Worker *w) {
    Buffer *in = w->input, *out = w->output;
    if (acquire(w, in, 0) != ACQUIRED) return 0;
    delay_ms(w->ms);                          /* işlem, kilit tutulurken  */

    Result r = acquire(w, out, 1);            /* tut ve bekle             */
    if (r == ACQUIRED) {
        int value = buffer_take(in);
        buffer_put(out, value + 1);
        finish_take(w, in, value);
        finish_put(w, out, value + 1);
        w->completed++;
        return 1;
    }

    pthread_mutex_lock(&sys.state);
    if (r == CANCELLED) {
        w->rollbacks++;
        event("%s geri çekildi: ilk kilidini bırakıyor", w->id);
    }
    release(w, in);
    pthread_mutex_unlock(&sys.state);
    if (r == STOPPED) return 0;
    delay_ms(w->ms);                          /* diğer işçiye fırsat ver  */
    return 1;
}

void *consumer(void *arg) {
    Worker *w = arg;
    while (w->nested ? transfer_nested(w) : transfer_or_consume(w)) {}
    return NULL;
}
