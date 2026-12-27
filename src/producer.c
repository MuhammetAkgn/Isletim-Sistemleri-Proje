#include "common/system.h"

/* Dairesel dizinin sonuna ekle. İşçi sayısı ile sıra numarası
   birleştirildiğinde her üreticinin değer dizisi farklı olur. */
void *producer(void *arg) {
    Worker *w = arg;
    Buffer *b = w->output;
    int value = (int)(w - sys.workers) + 1;
    /* Başlangıç anı ana iş parçacığı tarafından yayımlanana kadar bekle. */
    pthread_mutex_lock(&sys.state);
    pthread_mutex_unlock(&sys.state);
    for (;;) {
        delay_ms(w->ms);
        if (!acquire(w, b, 1)) break;
        int tail = (b->head + b->count) % b->capacity;
        b->items[tail] = value;
        b->count++;
        b->added++;
        pthread_mutex_lock(&sys.state);
        w->produced++;
        event("%s üretti %d -> %c (%d/%d)", w->id, value, b->name, b->count, b->capacity);
        release(w, b);
        pthread_mutex_unlock(&sys.state);
        value += sys.size;
    }
    return NULL;
}
