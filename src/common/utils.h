/*
 * utils.h - Modüllerin ortak kullandığı yardımcılar: zaman, uyku ve günlük.
 */
#ifndef UTILS_H
#define UTILS_H

#include <stdint.h>

enum { NS_MS = 1000000 };   /* bir milisaniyedeki nanosaniye */

/* Monoton saat. Sistem saati değiştirilse bile geri gitmez. */
int64_t now_ns(void);

/* Sürecin tüm iş parçacıklarının şimdiye kadar kullandığı işlemci süresi. */
int64_t cpu_ns(void);

/* Çağıran iş parçacığını ms kadar uyutur. Deneyin bitiş anını aşmaz. */
void delay_ms(int ms);

/* Günlüğe zaman damgalı bir satır yazar. Çağıran sys.state kilidini tutar. */
void event(const char *format, ...);

#endif
