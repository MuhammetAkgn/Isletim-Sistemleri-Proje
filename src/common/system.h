#ifndef SYSTEM_H
#define SYSTEM_H

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>

enum { MAX_WORKERS = 128, MAX_BUFFERS = 26, NS_MS = 1000000 };
typedef struct Worker Worker;

typedef struct {
    char name;
    int *items;
    int capacity, head, count;
    long long added, removed;
    Worker *owner; /* Sahiplik bilgisi yalnızca state kilidi altında okunur. */
} Buffer;

struct Worker {
    char id[16];
    Buffer *input, *output;
    int ms, test;
    pthread_t thread;
    Buffer *waiting;
    long long produced, consumed, completed;
    long long waits, blocked_ns, contentions;
};

typedef struct {
    Buffer buffers[MAX_BUFFERS];
    Worker workers[MAX_WORKERS];
    int size, seconds, test, arrived, recovered, stop;
    int64_t start, end;
    pthread_mutex_t state;
    pthread_cond_t changed;
    FILE *log;
} System;

extern System sys;
int parse_config(const char *path);
int64_t now_ns(void);
void delay_ms(int ms);
void event(const char *format, ...);
int acquire(Worker *w, Buffer *b, int writing);
void release(Worker *w, Buffer *b);
void test_cycle(Worker *w);
void monitor(void);
void *producer(void *arg);
void *consumer(void *arg);
#endif
