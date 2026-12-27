/*
 * producer.c - Üretici iş parçacığı.
 *
 * Her w->ms milisaniyede bir tamsayı üretir ve çıkış tamponuna ekler.
 * Tampon doluysa acquire içinde boş yer açılana kadar uyur.
 */
#include "common/system.h"
#include "common/utils.h"

void *producer(void *arg) {
    Worker *w = arg;
    Buffer *b = w->output;
    /* Başlangıç değeri işçi numarası, artış işçi sayısıdır. Böylece her
       üreticinin değer dizisi farklı olur. */
    int value = (int)(w - sys.workers) + 1;

    /* Başlangıç anı ana iş parçacığı tarafından yayımlanana kadar bekle. */
    pthread_mutex_lock(&sys.state);
    pthread_mutex_unlock(&sys.state);

    for (;;) {
        delay_ms(w->ms);
        Result r = acquire(w, b, 1);
        if (r == STOPPED) break;
        if (r == ACQUIRED) {
            /* Kritik bölge: tampon yalnızca sahibi tarafından değiştirilir. */
            buffer_put(b, value);
            finish_put(w, b, value);
        }
        value += sys.size;
    }
    return NULL;
}
