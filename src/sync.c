#include "common/system.h"

/* Her tamponun tek bir sahibi vardır. Sahip atanırken ve silinirken
   state kilidi tutulur. Sahip, kuyruk verisini tek başına değiştirir.
   Başka bir işçi sahiplik bitmeden doluluk bilgisini bile okuyamaz. */
static void claim(Worker *w, Buffer *b) {
    b->owner = w;
    event("%s %c kilidini aldı", w->id, b->name);
}

void release(Worker *w, Buffer *b) {
    event("%s %c kilidini bıraktı", w->id, b->name);
    b->owner = NULL;
    pthread_cond_broadcast(&sys.changed);
}

/* Koşul beklemesi state kilidini atomik olarak bırakır. Yeniden
   uyanan işçi, koşulu tekrar sınar. Her bekleme evresi bir kez sayılır. */
static void wait_for(Worker *w, Buffer *b, const char *reason) {
    int64_t before = now_ns();
    w->waiting = b;
    if (b) w->contentions++;
    event("%s bekliyor: %s", w->id, reason);
    pthread_cond_wait(&sys.changed, &sys.state);
    w->waiting = NULL;
    w->blocked_ns += now_ns() - before;
    w->waits++;
}

int acquire(Worker *w, Buffer *b, int writing) {
    pthread_mutex_lock(&sys.state);
    while (!sys.stop && now_ns() < sys.end) {
        if (b->owner) {
            char reason[64];
            snprintf(reason, sizeof reason, "%c kilidi (%s)", b->name, b->owner->id);
            wait_for(w, b, reason);
        } else if (writing && b->count == b->capacity) {
            wait_for(w, NULL, "tampon dolu");
        } else if (!writing && !b->count) {
            wait_for(w, NULL, "tampon boş");
        } else {
            claim(w, b);
            pthread_mutex_unlock(&sys.state);
            return 1;
        }
    }
    pthread_mutex_unlock(&sys.state);
    return 0;
}

/* Yalnızca deney kipinde iki aktarım işçisi giriş kilidini tutarak
   buluşur. İkinci kilidi isteyenler, izleyici kararı gelene kadar
   ilk kilidi korur. Bu aşamada hiçbir öğe kuyruktan çıkarılmaz. */
void test_cycle(Worker *w) {
    pthread_mutex_lock(&sys.state);
    Buffer *first = w->input, *second = w->output;
    while (!sys.stop && first->owner)
        wait_for(w, first, "deney için giriş kilidi");
    if (sys.stop) {
        pthread_mutex_unlock(&sys.state);
        return;
    }
    claim(w, first);
    sys.arrived++;
    pthread_cond_broadcast(&sys.changed);
    while (!sys.stop && sys.arrived < 2)
        wait_for(w, NULL, "deney eşinin ilk kilidi");
    while (!sys.stop && !sys.recovered && second->owner)
        wait_for(w, second, "ikinci kilit");
    release(w, first);
    pthread_mutex_unlock(&sys.state);
}
