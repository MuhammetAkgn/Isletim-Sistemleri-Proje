#define _POSIX_C_SOURCE 200809L
#include "system.h"
#include <errno.h>
#include <stdarg.h>
#include <time.h>
#include <unistd.h>

int64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

/* sleep tam saniyeler içindir. Milisaniyelik sürelerde nanosleep
   kullanılır. Uzun beklemeler bitiş anını aşmayacak şekilde kısaltılır. */
void delay_ms(int ms) {
    int64_t until = now_ns() + (int64_t)ms * NS_MS;
    if (until > sys.end) until = sys.end;
    for (;;) {
        int64_t left = until - now_ns();
        if (left <= 0) return;
        if (left >= 1000000000) {
            sleep((unsigned)(left / 1000000000));
        } else {
            struct timespec ts = {0, (long)left};
            if (!nanosleep(&ts, NULL) || errno != EINTR) return;
        }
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
