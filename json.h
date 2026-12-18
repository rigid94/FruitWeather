// json.h - a small JSON reader for text that goes on the phone (from FruitTube, by way of FruitFreebies).
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int js_space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
// The byte after the object or array that starts at p; NULL when the text ends first.
static const char *json_skip(const char *p) {
    int depth = 0, in = 0;
    for (; *p; p++) {
        if (in) { if (*p == '\\' && p[1]) p++; else if (*p == '"') in = 0; }
        else if (*p == '"') in = 1;
        else if (*p == '{' || *p == '[') depth++;
        else if (*p == '}' || *p == ']') { if (--depth <= 0) return depth ? NULL : p + 1; }
    }
    return NULL;
}
// The value of `key` in the object a..b, the object's own keys only (not those of what it holds); NULL: none.
static const char *json_key(const char *a, const char *b, const char *key) {
    int depth = 0; size_t kl = strlen(key);
    for (const char *p = a; p < b; p++) {
        if (*p == '"') {
            const char *s = p + 1, *e = s;
            while (e < b && *e != '"') e += (*e == '\\' && e + 1 < b) ? 2 : 1;
            if (e >= b) return NULL;
            const char *v = e + 1; while (v < b && js_space(*v)) v++;
            if (depth == 1 && v < b && *v == ':' && (size_t)(e - s) == kl && !memcmp(s, key, kl)) {
                for (v++; v < b && js_space(*v); v++) {}
                return v < b ? v : NULL;
            }
            p = e;
        } else if (*p == '{' || *p == '[') depth++;
        else if (*p == '}' || *p == ']') depth--;
    }
    return NULL;
}
static int js_hex4(const char *p) {
    int v = 0;
    for (int i = 0; i < 4; i++) {
        char c = p[i]; int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return -1;
        v = v * 16 + d;
    }
    return v;
}
static size_t js_utf8(char *o, unsigned cp) {
    if (cp < 0x80) { o[0] = (char)cp; return 1; }
    if (cp < 0x800) { o[0] = (char)(0xC0 | cp >> 6); o[1] = (char)(0x80 | (cp & 63)); return 2; }
    if (cp < 0x10000) { o[0] = (char)(0xE0 | cp >> 12); o[1] = (char)(0x80 | (cp >> 6 & 63)); o[2] = (char)(0x80 | (cp & 63)); return 3; }
    o[0] = (char)(0xF0 | cp >> 18); o[1] = (char)(0x80 | (cp >> 12 & 63)); o[2] = (char)(0x80 | (cp >> 6 & 63)); o[3] = (char)(0x80 | (cp & 63)); return 4;
}
// What the phone's text can't take: characters its font is taken not to have (emoji and their joiners) or that only
// steer text are left out, typographic quotes and dashes become plain ones, and "~" (the game's text codes start and
// end with it: a stray one breaks the codes after it) becomes "-". 0: leave the character out.
static unsigned phone_char(unsigned c) {
    if (c == '~') return '-';
    if (c == 0x2018 || c == 0x2019) return '\'';
    if (c == 0x201C || c == 0x201D) return '"';
    if (c == 0x2013 || c == 0x2014) return '-';
    if (c == 0xA0) return ' ';
    if (c < 0x20 || c == 0x7F || (c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) || (c >= 0x2060 && c <= 0x206F)
        || (c >= 0x2600 && c <= 0x27BF) || (c >= 0x2B00 && c <= 0x2BFF) || (c >= 0xFE00 && c <= 0xFE0F) || c == 0xFEFF || c == 0xFFFD
        || c == 0x20E3 || (c >= 0x1F000 && c <= 0x1FAFF) || c >= 0xE0000) return 0;
    return c;
}
// The JSON string at p (its opening quote) as text for the phone in out: UTF-8, cut at a whole character with "..."
// when it doesn't fit, line breaks and runs of spaces as one space, no space at either end.
static void json_string(char *out, size_t cap, const char *p) {
    size_t n = 0; int space = 0, cut = 0; out[0] = 0;
    if (!p || *p != '"' || cap < 8) return;
    for (p++; *p && *p != '"'; p++) {
        unsigned char c = (unsigned char)*p; unsigned cp;
        if (c == '\\' && p[1]) {
            p++;
            if (*p == 'u') {
                int u = js_hex4(p + 1); if (u < 0) break;
                p += 4; cp = (unsigned)u;
                if (cp >= 0xD800 && cp < 0xDC00 && p[1] == '\\' && p[2] == 'u') {   // a surrogate pair
                    int lo = js_hex4(p + 3);
                    if (lo >= 0xDC00 && lo < 0xE000) { cp = 0x10000 + ((cp - 0xD800) << 10) + ((unsigned)lo - 0xDC00); p += 6; }
                }
                if (cp >= 0xD800 && cp < 0xE000) cp = '?';
            } else cp = (*p == 'n' || *p == 'r' || *p == 't' || *p == 'b' || *p == 'f') ? ' ' : (unsigned char)*p;
        } else if (c < 0x80) cp = c;
        else {   // a UTF-8 sequence
            int len = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1, ok = len > 1;
            cp = len == 4 ? c & 7u : len == 3 ? c & 15u : c & 31u;
            for (int i = 1; i < len && ok; i++) { ok = ((unsigned char)p[i] & 0xC0) == 0x80; cp = cp << 6 | ((unsigned char)p[i] & 63u); }
            if (!ok) cp = '?'; else p += len - 1;
        }
        if (cp < 0x20 || cp == 0x7F) cp = ' ';
        if (!(cp = phone_char(cp))) continue;
        if (cp == ' ') { space = n > 0; continue; }
        if (n + (size_t)space + 4 + 4 > cap) { cut = 1; break; }   // (room for this character, "..." and the 0)
        if (space) { out[n++] = ' '; space = 0; }
        n += js_utf8(out + n, cp);
    }
    if (cut) { memcpy(out + n, "...", 3); n += 3; }
    out[n] = 0;
}
static double json_number(const char *p, int *ok) {
    char *end = NULL; double v = p ? strtod(p, &end) : 0;
    if (ok) *ok = p && end != p;
    return v;
}
// The same value whether the JSON has it as 24 or as "24"; `none` when it is neither.
static int json_int(const char *p, int none) {
    if (p && *p == '"') p++;
    int ok; double v = json_number(p, &ok);
    return ok && v > -1e9 && v < 1e9 ? (int)v : none;
}
static int json_true(const char *p) { return p && !strncmp(p, "true", 4); }
// The end of the object or array `key` of a..b, its start in *from; NULL: none (or not an object / array).
static const char *json_in(const char *a, const char *b, const char *key, const char **from) {
    const char *v = json_key(a, b, key);
    if (!v || (*v != '{' && *v != '[')) return NULL;
    *from = v; return json_skip(v);
}
// The next object in an array: *p moves past it. NULL: no more. end: its end.
static const char *json_next(const char **p, const char *array_end, const char **end) {
    const char *q = *p; while (q < array_end && *q != '{') q++;
    if (q >= array_end || !(*end = json_skip(q))) return NULL;
    *p = *end; return q;
}
