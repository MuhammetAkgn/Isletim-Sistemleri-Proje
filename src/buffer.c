/*
 * buffer.c - Sınırlı tampon: dairesel kuyruk üzerinde ekleme, çıkarma ve
 *            dolu/boş denetimi.
 *
 * Bu işlevler beklemez ve kilit almaz. Çağıran, acquire() ile tamponun
 * sahibi olmuş ve koşulun sağlandığından emin olmuş olmalıdır.
 */
#include "common/system.h"

int buffer_full(const Buffer *b) { return b->count == b->capacity; }

int buffer_empty(const Buffer *b) { return b->count == 0; }

/* Kuyruğun sonu, baş indis ile doluluğun kapasiteye göre kalanıdır. */
void buffer_put(Buffer *b, int value) {
    b->items[(b->head + b->count) % b->capacity] = value;
    b->count++;
    b->added++;
}

/* Alınan öğe tampondan silinir. Baş indis dizinin sonunda sıfıra döner. */
int buffer_take(Buffer *b) {
    int value = b->items[b->head];
    b->head = (b->head + 1) % b->capacity;
    b->count--;
    b->removed++;
    return value;
}
