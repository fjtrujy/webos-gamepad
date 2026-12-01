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
static bool signed_number(cursor *c, int32_t *out)
{
    bool negative = consume(c, '-');
    unsigned n;
    if (!number(c, negative ? UINT32_C(2147483648) : INT32_MAX, &n) || (negative && !n))
        return false;
    *out = (int32_t)(negative ? -(int64_t)n : (int64_t)n);
    return true;
}

static bool records(cursor *c,gp_mapping *mapping,gp_snapshot *signature,bool full,bool hats,bool require_hat,bool complete_schema)
{
    gp_mapped_state checked;
    unsigned code,action;
    bool has_hat=false;
    while (!literal(c, "END\n")) {
        if (full && literal(c, "A ")) {
            unsigned deadzone, inverted;
            int32_t minimum, maximum, center;
            gp_axis_binding b = {0};
            unsigned roles=hats?GP_MAPPING_AXIS_COUNT:GP_LOGICAL_AXIS_COUNT;
            if ((*mapping).axis_count >= roles ||
                !number(c, roles - 1, &action) || !consume(c, ' ') ||
                !number(c, GP_MAX_AXES - 1, &code) || !consume(c, ' ') ||
                !signed_number(c, &minimum) || !consume(c, ' ') ||
                !signed_number(c, &maximum) || !consume(c, ' ') ||
                !signed_number(c, &center) || !consume(c, ' ') ||
                !number(c, 50, &deadzone) || !consume(c, ' ') ||
                !number(c, 1, &inverted) || !consume(c, '\n')) return false;
            b.code = (uint16_t)code;
            b.logical_axis = (uint8_t)action;
            b.mode = action>=GP_DPAD_X?GP_AXIS_HAT:action >= GP_LEFT_TRIGGER ? GP_AXIS_UNIPOLAR : GP_AXIS_CENTERED;
            if (b.mode != GP_AXIS_CENTERED && center != 0) return false;
            if(b.mode==GP_AXIS_HAT)has_hat=true;
            b.minimum = minimum; b.maximum = maximum; b.center = center;
            b.deadzone_percent = (uint8_t)deadzone; b.inverted = inverted != 0;
            if (!complete_schema && !gp_snapshot_add_axis(signature, code, minimum, minimum, maximum, 0)) return false;
            (*mapping).axes[(*mapping).axis_count++] = b;
            continue;
        }
        if (full && !literal(c, "B ")) return false;
        if ((*mapping).button_count >= GP_ACTION_COUNT ||
            !number(c, GP_ACTION_COUNT - 1, &action) || !consume(c, ' ') ||
            !number(c, UINT16_MAX, &code) || !consume(c, '\n')) return false;
        (*mapping).buttons[(*mapping).button_count++] = (gp_button_binding){(uint16_t)code, (uint8_t)action};
    }
    if (c->p != c->end || (require_hat&&!has_hat) || !gp_map_snapshot(mapping, signature, &checked)) return false;
    return true;
}

static bool parse_profile(const char *text, size_t size, gp_button_profile *out, unsigned *player)
{
    gp_button_profile p = {0};
    gp_snapshot signature = {0};
    cursor c;
    unsigned code;
    bool hats=false;
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (!text || !size || size > GP_BUTTON_PROFILE_MAX) return false;
    c = (cursor){text, text + size};
    if(player)hats=literal(&c,"WGP-PAD-2\n");
    if ((!hats&&!literal(&c, player ? "WGP-PAD-1\n" : "WGP-BUTTONS-1\n")) || !address(&c, p.address) ||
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
    if (player && (!literal(&c, "P ") || !number(&c, 4, player) || !consume(&c, '\n')))
        return false;
    if (!records(&c,&p.mapping,&signature,player!=NULL,hats,hats,false)) return false;
    *out = p;
    return true;
}

bool gp_button_profile_parse(const char *text, size_t size, gp_button_profile *out)
{
    return parse_profile(text, size, out, NULL);
}

bool gp_controller_profile_parse(const char *text, size_t size, gp_controller_profile *out)
{
    gp_controller_profile result = {0};
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (!parse_profile(text, size, &result.controls, &result.player)) return false;
    *out = result;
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

bool gp_controller_profile_map(const gp_controller_profile *p, const gp_device *d,
    const gp_snapshot *s, gp_mapped_state *out)
{
    if (!p || p->player > 4) {
        if (out) memset(out, 0, sizeof(*out));
        return false;
    }
    return gp_button_profile_map(&p->controls, d, s, out);
}

bool gp_session_profile_parse(const char *text,size_t size,gp_session_profile *out)
{
    gp_session_profile p={0};cursor c;unsigned bus,code;
    if(!out)return false;
    memset(out,0,sizeof *out);
    if(!text||!size||size>GP_SESSION_PROFILE_MAX)return false;
    c=(cursor){text,text+size};
    if(!literal(&c,"WGP-SESSION-1\n")||!number(&c,UINT16_MAX,&bus)||(bus!=3&&bus!=5)||
       !field(&c,&p.vendor)||!field(&c,&p.product)||!field(&c,&p.version)||!literal(&c,"\nK "))return false;
    p.bus=(uint16_t)bus;
    for(;;){
        if(!number(&c,UINT16_MAX,&code)||
           (p.schema.button_count&&code<=p.schema.buttons[p.schema.button_count-1].code)||
           !gp_snapshot_add_button(&p.schema,code,false))return false;
        if(consume(&c,'\n'))break;
        if(!consume(&c,','))return false;
    }
    while(literal(&c,"S ")){
        int32_t minimum,maximum,flat;
        if(!number(&c,GP_MAX_AXES-1,&code)||!consume(&c,' ')||
           !signed_number(&c,&minimum)||!consume(&c,' ')||!signed_number(&c,&maximum)||
           !consume(&c,' ')||!signed_number(&c,&flat)||!consume(&c,'\n')||
           (p.schema.axis_count&&code<=p.schema.axes[p.schema.axis_count-1].code)||
           !gp_snapshot_add_axis(&p.schema,code,minimum,minimum,maximum,flat))return false;
    }
    if(!records(&c,&p.mapping,&p.schema,true,true,false,true))return false;
    *out=p;return true;
}

bool gp_session_profile_map(const gp_session_profile *p,const gp_device *d,const gp_snapshot *s,gp_mapped_state *out)
{
    size_t i,j;uint64_t buttons=0,axes=0;
    if(!out)return false;
    memset(out,0,sizeof *out);
    if(!p||!d||!s||(p->bus!=3&&p->bus!=5)||p->bus!=d->bus||p->vendor!=d->vendor||p->product!=d->product||p->version!=d->version||
       !p->schema.button_count||p->schema.button_count>GP_MAX_BUTTONS||p->schema.axis_count>GP_MAX_AXES||
       p->schema.button_count!=s->button_count||p->schema.axis_count!=s->axis_count)return false;
    for(i=0;i<s->button_count;i++){
        if(!gp_gamepad_button(s->buttons[i].code))return false;
        for(j=0;j<p->schema.button_count;j++)if(p->schema.buttons[j].code==s->buttons[i].code)break;
        if(j==p->schema.button_count||(buttons&(UINT64_C(1)<<j)))return false;
        buttons|=UINT64_C(1)<<j;
    }
    for(i=0;i<s->axis_count;i++){
        const gp_axis *a=&s->axes[i];
        if(a->code>=GP_MAX_AXES||a->minimum>=a->maximum||a->flat<0)return false;
        for(j=0;j<p->schema.axis_count;j++)if(p->schema.axes[j].code==a->code)break;
        if(j==p->schema.axis_count||(axes&(UINT64_C(1)<<j))||p->schema.axes[j].minimum!=a->minimum||p->schema.axes[j].maximum!=a->maximum||p->schema.axes[j].flat!=a->flat)return false;
        axes|=UINT64_C(1)<<j;
    }
    return gp_map_snapshot(&p->mapping,s,out);
}
