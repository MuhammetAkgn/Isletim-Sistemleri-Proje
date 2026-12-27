/*
 * config.c - Yapılandırma dosyası ayrıştırıcısı.
 *
 * Satır biçimleri ("//" sonrası açıklamadır, boşluklar önemsizdir):
 *   A[22]       tampon ve kapasitesi        t:20      çalışma süresi (sn)
 *   P1>A        üretici bağlantısı          P1:2      işçi süresi (ms)
 *   A>C1        tüketici bağlantısı         B>C3>A    aktarıcı bağlantısı
 *   deadlock:1  karşılıklı aktarıcılar kilitleri iç içe ve zıt sırada alır
 */
#include "common/system.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* Küçük ve büyük harf ayrımı korunur. Tampon adları A-Z aralığındadır. */
static Buffer *buffer(const char *s) {
    if (s[0] < 'A' || s[0] > 'Z' || s[1]) return NULL;
    return &sys.buffers[s[0] - 'A'];
}

/* 1 ile limit arasındaki tamsayıyı okur. Geçersiz metinde 0 döner. */
static int number(const char *s, int limit) {
    if (!*s) return 0;
    for (const char *p = s; *p; ++p)
        if (!isdigit((unsigned char)*p)) return 0;
    long n = strtol(s, NULL, 10);
    return n > 0 && n <= limit ? (int)n : 0;
}

/* Kimliği verilen işçiyi bulur, ilk kez görülüyorsa kaydeder. */
static Worker *worker(const char *id) {
    if ((id[0] != 'C' && id[0] != 'P') || !number(id + 1, 999999999))
        return NULL;
    /* Baştaki sıfırlar sayıyı büyütmez ama kimliği id alanından taşırabilir. */
    if (strlen(id) >= sizeof sys.workers[0].id) return NULL;
    for (int i = 0; i < sys.size; ++i)
        if (!strcmp(sys.workers[i].id, id)) return &sys.workers[i];
    if (sys.size == MAX_WORKERS) return NULL;
    Worker *w = &sys.workers[sys.size++];
    strcpy(w->id, id);
    return w;
}

/* Zaman satırları bağlantılardan önce de gelebilir. Son kontrolde
   tüm referansların ve sürelerin tanımlı olması zorunludur. */
static int parse_line(char *s) {
    char *p = strchr(s, '[');
    if (p) {                                  /* A[22] */
        size_t n = strlen(p);
        if (n < 3 || p[n-1] != ']') return 0;
        p[n-1] = *p = '\0';
        Buffer *b = buffer(s);
        if (!b || b->capacity) return 0;
        b->name = *s;
        return (b->capacity = number(p+1, 1000000)) != 0;
    }
    p = strchr(s, ':');
    if (p) {                                  /* t:20, deadlock:1, P1:2 */
        *p++ = '\0';
        if (!strcmp(s, "t"))
            return !sys.seconds && (sys.seconds = number(p, 86400));
        if (!strcmp(s, "deadlock"))
            return !sys.test && (sys.test = number(p, 1));
        Worker *w = worker(s);
        return w && !w->ms && (w->ms = number(p, 60000));
    }
    p = strchr(s, '>');                       /* P1>A, A>C1, B>C3>A */
    if (!p) return 0;
    *p++ = '\0';
    char *q = strchr(p, '>');
    if (q) *q++ = '\0';
    /* P1 bir üreticidir, tek başına P ise tampon adıdır (P>C1). */
    if (*s == 'P' && s[1]) {
        Worker *w = worker(s);
        if (!w || w->output || q) return 0;
        return (w->output = buffer(p)) != NULL;
    }
    Worker *w = worker(p);
    if (!w || *p != 'C' || w->input) return 0;
    w->input = buffer(s);
    w->output = q ? buffer(q) : NULL;
    return w->input && (!q || (w->output && w->output != w->input));
}

/* İşçinin bağlandığı tampon tanımlı mı? Bağlantı yoksa (NULL) sorun yoktur.
   Tanımsız tamponun name alanı boş olduğundan ad, dizideki yerinden bulunur. */
static int check_buffer(const Worker *w, const Buffer *b) {
    if (!b || b->capacity) return 1;
    char name = (char)('A' + (b - sys.buffers));
    fprintf(stderr, "  %s, tanımlanmamış %c tamponunu kullanıyor (örnek: %c[10])\n",
            w->id, name, name);
    return 0;
}

/* Dosyanın tamamı okunduktan sonra eksik ve tutarsız tanımları arar. İlk
   hatada durmaz, kullanıcı tüm eksikleri tek seferde görür. */
static int validate(void) {
    int ok = 1, producers = 0, consumers = 0;
    if (!sys.seconds) {
        fprintf(stderr, "  çalışma süresi tanımlanmamış (örnek: t:60)\n");
        ok = 0;
    }
    for (int i = 0; i < sys.size; ++i) {
        const Worker *w = &sys.workers[i];
        /* Rol kimlikten okunur: bağlantısı eksik işçi de doğru sayılır. */
        int is_producer = w->id[0] == 'P';
        if (is_producer) producers++;
        else consumers++;
        if (!w->ms) {
            fprintf(stderr, "  %s için süre tanımlanmamış (örnek: %s:10)\n",
                    w->id, w->id);
            ok = 0;
        }
        if (!w->input && !w->output) {
            fprintf(stderr, is_producer
                    ? "  %s için bağlantı tanımlanmamış (örnek: %s>A)\n"
                    : "  %s için bağlantı tanımlanmamış (örnek: A>%s)\n",
                    w->id, w->id);
            ok = 0;
        }
        if (!check_buffer(w, w->input)) ok = 0;
        if (!check_buffer(w, w->output)) ok = 0;
    }
    if (sys.size < 3) {
        fprintf(stderr, "  en az 3 işçi gerekli, %d işçi tanımlı\n", sys.size);
        ok = 0;
    }
    if (!producers) {
        fprintf(stderr, "  en az bir üretici gerekli (örnek: P1>A)\n");
        ok = 0;
    }
    if (!consumers) {
        fprintf(stderr, "  en az bir tüketici gerekli (örnek: A>C1)\n");
        ok = 0;
    }
    if (!ok || !sys.test) return ok;
    /* Zıt yönde aktarım yapan her çift iç içe kilit düzenine geçirilir. */
    int pairs = 0;
    for (int i = 0; i < sys.size; ++i) {
        Worker *a = &sys.workers[i];
        if (!a->input || !a->output) continue;
        for (int j = i+1; j < sys.size; ++j) {
            Worker *b = &sys.workers[j];
            if (a->input == b->output && a->output == b->input) {
                a->nested = b->nested = 1;
                pairs++;
            }
        }
    }
    if (!pairs)
        fprintf(stderr, "  deadlock:1 için zıt yönde aktarım yapan iki tüketici "
                "gerekli (örnek: A>C1>B ve B>C2>A)\n");
    return pairs > 0;
}

/* Dosyayı satır satır okur. Hatalı satırda numarasını bildirip 0 döner. */
int parse_config(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) { perror(path); return 0; }
    char line[1024];
    int n = 0, ok = 1;
    while (fgets(line, sizeof line, f)) {
        ++n;
        if (strlen(line) == sizeof line - 1 && !strchr(line, '\n')) {
            ok = 0;
            break;
        }
        char *s = line;
        if (n == 1 && !strncmp(s, "\xef\xbb\xbf", 3)) s += 3;
        char *comment = strstr(s, "//");
        if (comment) *comment = '\0';
        /* Boşlukları atarak satırı yerinde sıkıştır. */
        char *dst = line;
        for (; *s; ++s)
            if (!isspace((unsigned char)*s)) *dst++ = *s;
        *dst = '\0';
        if (*line && !parse_line(line)) { ok = 0; break; }
    }
    if (ferror(f)) ok = 0;
    fclose(f);
    if (!ok) fprintf(stderr, "%s, satır %d: geçersiz veya yinelenen tanım\n", path, n);
    else if (!(ok = validate()))
        fprintf(stderr, "%s: yapılandırma eksik, yukarıdaki tanımları düzeltin\n", path);
    return ok;
}
