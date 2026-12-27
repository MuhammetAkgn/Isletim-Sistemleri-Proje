/*
 * utils.c - Zaman ölçümü, milisaniyelik uyku ve olay günlüğü.
 */
#include "utils.h"
#include "system.h"
#include <errno.h>
#include <stdarg.h>
#include <time.h>
#include <unistd.h>

#ifdef _WIN32
#include <windows.h>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
#endif

static int64_t read_clock(clockid_t id) {
    struct timespec ts;
    if (clock_gettime(id, &ts)) return 0;
    return (int64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

int64_t now_ns(void) { return read_clock(CLOCK_MONOTONIC); }

int64_t cpu_ns(void) { return read_clock(CLOCK_PROCESS_CPUTIME_ID); }

/* Bir saniyeden kısa uyku. Windows'ta nanosleep yaklaşık 15,6 ms'lik sistem
   adımına yuvarlanır ve 10 ms'lik aralık 16 ms'ye çıkar. Bu yüzden orada
   yüksek çözünürlüklü zamanlayıcı kullanılır. Kesilirse 0 döner. */
static int short_sleep(int64_t ns) {
#ifdef _WIN32
    HANDLE timer = CreateWaitableTimerExW(NULL, NULL,
        CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (timer) {
        LARGE_INTEGER due;
        due.QuadPart = -(ns / 100);   /* 100 ns birimi, eksi: göreli süre */
        int done = SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE) &&
                   WaitForSingleObject(timer, INFINITE) == WAIT_OBJECT_0;
        CloseHandle(timer);
        if (done) return 1;
    }
#endif
    struct timespec ts = {0, (long)ns};
    return !nanosleep(&ts, NULL) || errno != EINTR;
}

/* sleep tam saniyeler içindir, kalan milisaniyeler short_sleep ile uyunur.
   Bitiş anı baştan hesaplandığı için sinyalle bölünen uyku kaldığı yerden
   sürer. Uzun beklemeler deneyin sonunu aşmayacak şekilde kısaltılır. */
void delay_ms(int ms) {
    int64_t until = now_ns() + (int64_t)ms * NS_MS;
    if (until > sys.end) until = sys.end;
    for (;;) {
        int64_t left = until - now_ns();
        if (left <= 0) return;
        if (left >= 1000000000) sleep((unsigned)(left / 1000000000));
        else if (short_sleep(left)) return;
    }
}

/* Çağıran state kilidini tutar. Böylece satırlar birbirine karışmaz
   ve olay sırası, sahiplik değişiklikleriyle tutarlı kalır. */
void event(const char *format, ...) {
    fprintf(sys.log, "%10.3f ms | ", (now_ns() - sys.start) / 1e6);
    va_list args;
    va_start(args, format);
    vfprintf(sys.log, format, args);
    va_end(args);
    fputc('\n', sys.log);
}
