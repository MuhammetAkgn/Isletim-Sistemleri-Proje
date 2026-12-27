#include "common/system.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* Küçük ve büyük harf ayrımı korunur. Tampon adları A-Z aralığındadır. */
static Buffer *buffer(const char *s) {
    if (s[0] < 'A' || s[0] > 'Z' || s[1]) return NULL;
    return &sys.buffers[s[0] - 'A'];
}

static int number(const char *s, int limit) {
    if (!*s) return 0;
    for (const char *p = s; *p; ++p)
        if (!isdigit((unsigned char)*p)) return 0;
    long n = strtol(s, NULL, 10);
    return n > 0 && n <= limit ? (int)n : 0;
}

static Worker *worker(const char *id) {
    if ((id[0] != 'C' && id[0] != 'P') || !number(id + 1, 999999999))
        return NULL;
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
    if (p) {
        size_t n = strlen(p);
        if (n < 3 || p[n-1] != ']') return 0;
        p[n-1] = *p = '\0';
        Buffer *b = buffer(s);
        if (!b || b->capacity) return 0;
        b->name = *s;
        return (b->capacity = number(p+1, 1000000)) != 0;
    }
    p = strchr(s, ':');
    if (p) {
        *p++ = '\0';
        if (!strcmp(s, "t"))
            return !sys.seconds && (sys.seconds = number(p, 86400));
        if (!strcmp(s, "deadlock"))
            return !sys.test && (sys.test = number(p, 1));
        Worker *w = worker(s);
        return w && !w->ms && (w->ms = number(p, 60000));
    }
    p = strchr(s, '>');
    if (!p) return 0;
    *p++ = '\0';
    char *q = strchr(p, '>');
    if (q) *q++ = '\0';
    if (*s == 'P') {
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

static int validate(void) {
    if (!sys.seconds || sys.size < 3) return 0;
    int producers = 0, consumers = 0;
    for (int i = 0; i < sys.size; ++i) {
        Worker *w = &sys.workers[i];
        if (!w->ms || (!w->input && !w->output)) return 0;
        if ((w->input && !w->input->capacity) ||
            (w->output && !w->output->capacity)) return 0;
        if (w->input) consumers++;
        else producers++;
    }
    if (!producers || !consumers) return 0;
    if (!sys.test) return 1;
    /* Deney için karşılıklı aktarım yapan ilk çifti seç. */
    for (int i = 0; i < sys.size; ++i) {
        Worker *a = &sys.workers[i];
        if (!a->input || !a->output) continue;
        for (int j = i+1; j < sys.size; ++j) {
            Worker *b = &sys.workers[j];
            if (a->input == b->output && a->output == b->input) {
                a->test = b->test = 1;
                return 1;
            }
        }
    }
    return 0;
}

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
        fprintf(stderr, "Eksik bağlantı, süre, tampon, işçi veya deney çifti.\n");
    return ok;
}
