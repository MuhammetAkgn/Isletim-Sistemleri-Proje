#include "common/system.h"

void *consumer(void *arg) {
    Worker *w = arg;
    Buffer *in = w->input, *out = w->output;
    /* Veri beklemesine geçmeden önce deney çiftini buluştur. */
    if (w->test) test_cycle(w);
    for (;;) {
        if (!acquire(w, in, 0)) break;
        int value = in->items[in->head];
        in->head = (in->head + 1) % in->capacity;
        in->count--;
        in->removed++;
        pthread_mutex_lock(&sys.state);
        w->consumed++;
        event("%s tüketti %c -> %d (%d/%d)", w->id, in->name, value, in->count, in->capacity);
        release(w, in);
        pthread_mutex_unlock(&sys.state);

        /* Hesaplama ve çıkış beklemesi sırasında giriş kilidi tutulmaz.
           Süre biterse elde kalan öğe, tamamlanmamış iş olarak sayılır. */
        delay_ms(w->ms);
        if (now_ns() >= sys.end) break;
        if (out) {
            if (!acquire(w, out, 1)) break;
            int tail = (out->head + out->count) % out->capacity;
            out->items[tail] = value + 1;
            out->count++;
            out->added++;
            pthread_mutex_lock(&sys.state);
            w->produced++;
            event("%s üretti %d -> %c (%d/%d)", w->id, value+1, out->name, out->count, out->capacity);
            release(w, out);
            pthread_mutex_unlock(&sys.state);
        }
        w->completed++;
    }
    return NULL;
}
