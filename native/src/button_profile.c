#include "gamepad/button_profile.h"
#include <string.h>

typedef struct { const char *p, *end; } cursor;
static bool consume(cursor *c, char value)
{
    if (c->p == c->end || *c->p != value) return false;
    ++c->p; return true;
}
static bool literal(cursor *c, const char *value)
{
    size_t n = strlen(value);
    if ((size_t)(c->end - c->p) < n || memcmp(c->p, value, n)) return false;
    c->p += n; return true;
}
static bool number(cursor *c, unsigned maximum, unsigned *out)
{
    unsigned n = 0, digit;
    const char *start = c->p;
    while (c->p < c->end && *c->p >= '0' && *c->p <= '9') {
        digit = (unsigned)(*c->p - '0');
        if (digit > maximum || n > (maximum - digit) / 10u) return false;
        n = n * 10u + digit;
        ++c->p;
    }
    if (c->p == start || (c->p - start > 1 && *start == '0')) return false;
    *out = n; return true;
}
static char upper(char c)
{
    return c >= 'a' && c <= 'f' ? (char)(c - 'a' + 'A') : c;
}
static bool address(cursor *c, char out[18])
{
    unsigned i;
    bool nonzero = false, nonff = false;
    for (i = 0; i < 17; ++i) {
        char ch;
        if (c->p == c->end) return false;
        ch = *c->p++;
        if (i % 3 == 2) { if (ch != ':') return false; }
        else {
            if (!((ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'F'))) return false;
            if (ch != '0') nonzero = true;
            if (ch != 'F') nonff = true;
        }
        out[i] = ch;
    }
    out[17] = 0;
    return nonzero && nonff;
}
static bool field(cursor *c, uint16_t *out)
{
    unsigned n;
    if (!consume(c, '/') || !number(c, UINT16_MAX, &n)) return false;
    *out = (uint16_t)n; return true;
}
bool gp_button_profile_parse(const char *text, size_t size, gp_button_profile *out)
{
    gp_button_profile p = {0};
    gp_snapshot signature = {0};
    gp_mapped_state checked;
    cursor c;
    unsigned code, action;
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (!text || !size || size > GP_BUTTON_PROFILE_MAX) return false;
    c = (cursor){text, text + size};
    if (!literal(&c, "WGP-BUTTONS-1\n") || !address(&c, p.address) ||
        !field(&c, &p.bus) || (p.bus != 3 && p.bus != 5) ||
        !field(&c, &p.vendor) || !field(&c, &p.product) || !field(&c, &p.version) ||
        !consume(&c, '/')) return false;
    for (;;) {
        if (!number(&c, UINT16_MAX, &code) || p.code_count >= GP_MAX_BUTTONS ||
            (p.code_count && code <= p.codes[p.code_count - 1]) ||
            !gp_snapshot_add_button(&signature, code, false)) return false;
        p.codes[p.code_count++] = (uint16_t)code;
        if (consume(&c, '\n')) break;
        if (!consume(&c, ',')) return false;
    }
    while (!literal(&c, "END\n")) {
        if (p.mapping.button_count >= GP_ACTION_COUNT ||
            !number(&c, GP_ACTION_COUNT - 1, &action) || !consume(&c, ' ') ||
            !number(&c, UINT16_MAX, &code) || !consume(&c, '\n')) return false;
        p.mapping.buttons[p.mapping.button_count++] = (gp_button_binding){(uint16_t)code, (uint8_t)action};
    }
    if (c.p != c.end || !gp_map_snapshot(&p.mapping, &signature, &checked)) return false;
    *out = p;
    return true;
}

bool gp_button_profile_map(const gp_button_profile *p, const gp_device *d,
    const gp_snapshot *s, gp_mapped_state *out)
{
    size_t i, j;
    uint64_t seen = 0;
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (!p || !d || !s || p->code_count == 0 || p->code_count > GP_MAX_BUTTONS ||
        s->button_count != p->code_count || d->unique[17] != 0 ||
        p->address[17] != 0 || d->bus != p->bus || d->vendor != p->vendor ||
        d->product != p->product || d->version != p->version) return false;
    for (i = 0; i < 17; ++i) if (upper(d->unique[i]) != p->address[i]) return false;
    for (i = 0; i < s->button_count; ++i) {
        for (j = 0; j < p->code_count; ++j) if (s->buttons[i].code == p->codes[j]) break;
        if (j == p->code_count || (seen & (UINT64_C(1) << j))) return false;
        seen |= UINT64_C(1) << j;
    }
    return gp_map_snapshot(&p->mapping, s, out);
}
