/* The glyph strings the port composes, in the game's font (a main glyph is one byte, an extra one two: `01 xx`;
 * the digits are glyph 4 + d). A window keeps the pointer it is given, so callers keep their texts in static buffers;
 * every function here appends at buf[*p], never past `size` - 1, and keeps the text 0-ended. */
#include <stddef.h>

#include "definitive.h"

extern const unsigned char def_str_HuntRomanI[], def_str_HuntRomanV[], def_str_HuntRomanX[];

void def_glyph_put(unsigned char *buf, int *p, int size, const unsigned char *s) {
    while (s != NULL && *s != 0 && *p < size - 1) {
        buf[(*p)++] = *s++;
    }
    buf[*p] = 0;
}

void def_glyph_count(unsigned char *buf, int *p, int size, int n) {
    n = n < 0 ? 0 : n > 99 ? 99 : n;
    if (n >= 10 && *p < size - 2) {
        buf[(*p)++] = (unsigned char)(4 + n / 10);
    }
    if (*p < size - 1) {
        buf[(*p)++] = (unsigned char)(4 + n % 10);
    }
    buf[*p] = 0;
}

void def_glyph_roman(unsigned char *buf, int *p, int size, int n) {
    static const char *const units[10] = { "", "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX" };
    const char *u;

    for (; n >= 10; n -= 10) {
        def_glyph_put(buf, p, size, def_str_HuntRomanX);
    }
    for (u = units[n < 0 ? 0 : n]; *u != 0; u++) {
        def_glyph_put(buf, p, size, *u == 'I' ? def_str_HuntRomanI : def_str_HuntRomanV);
    }
}

void def_glyph_number(unsigned char *buf, int *p, int size, int n) {
    unsigned char digits[10];
    int k = 0;

    n = n < 0 ? 0 : n;
    do {
        digits[k++] = (unsigned char)(n % 10);
        n /= 10;
    } while (n > 0 && k < 10);
    if (*p + k > size - 1) { /* a number cut short would read as another one: none at all */
        buf[*p] = 0;
        return;
    }
    while (k > 0) {
        buf[(*p)++] = (unsigned char)(4 + digits[--k]);
    }
    buf[*p] = 0;
}

int def_glyph_chars(const unsigned char *s) {
    int n = 0;

    for (; s != NULL && *s != 0; s++) {
        n++;
        if (*s == 0x01 && s[1] != 0) { /* an extra glyph is two bytes */
            s++;
        }
    }
    return n;
}

/* The old games' name scroll: a text too wide for its place shows `max` glyphs of it, rests, slides one glyph at a time to
 * its end, rests, and slides back. The window has no clipping, so the slice itself is what changes. */
void def_glyph_marquee(unsigned char *out, int size, const unsigned char *s, int max, int tick) {
    enum { REST = 45, STEP = 7 };
    int start[128], n = 0, off, travel, cycle, at, p = 0, i, end;
    const unsigned char *q;

    if (size < 1) {
        return;
    }
    out[0] = 0;
    for (q = s; q != NULL && *q != 0 && n < 127; q += (*q == 0x01 && q[1] != 0) ? 2 : 1) {
        start[n++] = (int)(q - s);
    }
    start[n] = (int)(q - s);
    if (n <= max || max < 1) {
        def_glyph_put(out, &p, size, s);
        return;
    }
    travel = n - max;
    cycle = 2 * (REST + travel * STEP);
    at = (tick < 0 ? 0 : tick) % cycle;
    if (at < REST) {
        off = 0;
    } else if (at < REST + travel * STEP) {
        off = (at - REST) / STEP;
    } else if (at < 2 * REST + travel * STEP) {
        off = travel;
    } else {
        off = travel - (at - 2 * REST - travel * STEP) / STEP;
    }
    end = off + max;
    for (i = start[off]; i < start[end] && p < size - 1; i++) {
        out[p++] = s[i];
    }
    out[p] = 0;
}
