/*
 * system.h - Tüm modüllerin paylaştığı veri yapıları ve modül arayüzleri.
 *
 * Eşzamanlılık kuralı: aksi belirtilmedikçe buradaki alanlar yalnızca
 * sys.state kilidi tutulurken okunur ve yazılır. Tek istisna tamponun
 * içeriğidir (items, head, count, added, removed). Onları, state kilidini
 * tutmasına gerek kalmadan, yalnızca tamponun o anki sahibi değiştirir.
 */
#ifndef SYSTEM_H
#define SYSTEM_H

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>

enum { MAX_WORKERS = 128, MAX_BUFFERS = 26 };

/* Bir işçinin neyi beklediği. */
typedef enum {
    RUNNING,      /* beklemiyor: çalışıyor veya uyuyor   */
    WAIT_LOCK,    /* tampon başka bir işçinin elinde     */
    WAIT_SPACE,   /* tampon dolu, boş yer gerekiyor      */
    WAIT_ITEM,    /* tampon boş, veri gerekiyor          */
    WAIT_KINDS
} WaitKind;

/* acquire() çağrısının sonucu. */
typedef enum {
    STOPPED,      /* deney süresi doldu                             */
    ACQUIRED,     /* kilit alındı ve istenen koşul sağlandı         */
    CANCELLED     /* izleyici, kilitlenmeyi çözmek için iptal etti  */
} Result;

typedef struct Worker Worker;

/* Dairesel kuyruk biçiminde sınırlı tampon. */
typedef struct {
    char name;
    int *items;
    int capacity, head, count;
    long long added, removed;
    Worker *owner;            /* kilidi tutan işçi, yoksa NULL           */
    long long contentions;    /* kilidi dolu bulan istek sayısı          */
    int max_queue;            /* kilidi aynı anda bekleyen en çok işçi   */
} Buffer;

/* Üretici (yalnızca output), son tüketici (yalnızca input) veya
   aktarıcı (ikisi birden). */
struct Worker {
    char id[16];
    Buffer *input, *output;
    int ms;                   /* üretim aralığı veya işlem süresi        */
    int nested;               /* aktarımda iki kilidi birlikte tutar     */
    pthread_t thread;

    /* Bekleme durumu: izleyicinin grafiği bu alanlardan kurulur. */
    WaitKind need;
    Buffer *waiting;
    int64_t since;            /* şimdiki bekleme nedeninin başlangıcı    */
    int64_t op_start;         /* şimdiki acquire beklemesinin başlangıcı */
    long long op;             /* acquire sıra numarası                   */
    long long reported, warned; /* bildirilen son op numaraları          */
    int contended;            /* bu op çekişme olarak sayıldı mı         */
    int cancel;               /* izleyicinin iptal isteği                */

    /* Ölçümler */
    long long produced, consumed, completed, dropped;
    long long waits, contentions, rollbacks;
    int64_t blocked_ns[WAIT_KINDS];
};

typedef struct {
    Buffer buffers[MAX_BUFFERS];
    Worker workers[MAX_WORKERS];
    int size, seconds, test, stop;
    int64_t start, end;
    pthread_mutex_t state;    /* sahiplik, bekleme kayıtları ve günlük   */
    pthread_cond_t changed;   /* herhangi bir sahiplik değiştiğinde      */
    FILE *log;

    /* İzleyicinin sonuçları */
    long long deadlocks, resolved, scans, long_blocks;
    int64_t detect_ns;        /* oluşma ile tespit arasındaki toplam süre */
} System;

extern System sys;

/* config.c */
int parse_config(const char *path);

/* buffer.c - çağıran, tamponun sahibi olmalıdır */
int buffer_full(const Buffer *b);
int buffer_empty(const Buffer *b);
void buffer_put(Buffer *b, int value);
int buffer_take(Buffer *b);

/* sync.c */
Result acquire(Worker *w, Buffer *b, int writing);
void release(Worker *w, Buffer *b);
void finish_put(Worker *w, Buffer *b, int value);
void finish_take(Worker *w, Buffer *b, int value);

/* monitor.c */
void monitor(void);

/* producer.c ve consumer.c: iş parçacığı giriş işlevleri */
void *producer(void *arg);
void *consumer(void *arg);

#endif
