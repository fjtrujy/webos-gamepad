#include "gamepad/inventory.h"

#include <ctype.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define LINE_SIZE 4096
#define MAX_KEY_WORDS 64
#define BUS_USB 0x03u
#define BUS_BLUETOOTH 0x05u
#define BTN_JOYSTICK 0x120u
#define BTN_GAMEPAD_END 0x13fu

typedef struct {
    gp_device device;
    bool valid_id;
    bool gamepad_keys;
    bool gamepad_axes;
    bool keyboard_or_mouse;
    bool malformed;
} record;

static bool copy_field(char *dest, size_t size, const char *src, size_t length)
{
    if (length >= size)
        return false;
    memcpy(dest, src, length);
    dest[length] = '\0';
    return true;
}

static bool parse_hex(const char *text, size_t length, uint64_t *value)
{
    uint64_t number = 0;
    size_t i;
    if (length == 0 || length > 16)
        return false;
    for (i = 0; i < length; ++i) {
        unsigned digit;
        const unsigned char c = (unsigned char)text[i];
        if (c >= '0' && c <= '9')
            digit = c - '0';
        else if (c >= 'a' && c <= 'f')
            digit = c - 'a' + 10u;
        else if (c >= 'A' && c <= 'F')
            digit = c - 'A' + 10u;
        else
            return false;
        number = (number << 4) | digit;
    }
    *value = number;
    return true;
}

static bool parse_id(record *r, const char *line)
{
    const char *labels[] = {"Bus=", "Vendor=", "Product=", "Version="};
    uint16_t *fields[] = {&r->device.bus, &r->device.vendor,
                          &r->device.product, &r->device.version};
    size_t i;
    for (i = 0; i < 4; ++i) {
        size_t length = strlen(labels[i]);
        uint64_t value;
        while (*line == ' ')
            ++line;
        if (strncmp(line, labels[i], length) != 0)
            return false;
        line += length;
        if (strlen(line) < 4 || !parse_hex(line, 4, &value))
            return false;
        *fields[i] = (uint16_t)value;
        line += 4;
        if (*line != '\0' && *line != ' ')
            return false;
    }
    while (*line == ' ')
        ++line;
    return *line == '\0';
}

static bool bitmap_bit(const uint64_t *words, size_t count,
                    unsigned word_bits, unsigned code)
{
    const size_t from_end = code / word_bits;
    if (from_end >= count)
        return false;
    return (words[count - 1 - from_end] & (UINT64_C(1) << (code % word_bits))) != 0;
}

static bool parse_bitmap(const char *line, unsigned word_bits, uint64_t *words, size_t *count)
{
    *count = 0;
    while (*line != '\0') {
        const char *start;
        size_t length;
        while (*line == ' ')
            ++line;
        if (*line == '\0')
            break;
        start = line;
        while (*line != '\0' && *line != ' ')
            ++line;
        length = (size_t)(line - start);
        if (*count == MAX_KEY_WORDS || length > word_bits / 4 ||
            !parse_hex(start, length, &words[*count]))
            return false;
        ++*count;
    }
    return *count != 0;
}

static bool parse_keys(record *r, const char *line, unsigned word_bits)
{
    uint64_t words[MAX_KEY_WORDS];
    size_t count;
    unsigned code;
    if (!parse_bitmap(line, word_bits, words, &count))
        return false;
    for (code = BTN_JOYSTICK; code <= BTN_GAMEPAD_END; ++code)
        if (bitmap_bit(words, count, word_bits, code))
            r->gamepad_keys = true;
    return true;
}

static bool parse_axes(record *r, const char *line, unsigned word_bits)
{
    uint64_t words[MAX_KEY_WORDS];
    size_t count;
    if (!parse_bitmap(line, word_bits, words, &count))
        return false;
    r->gamepad_axes =
        (bitmap_bit(words, count, word_bits, 0) && bitmap_bit(words, count, word_bits, 1)) ||
        (bitmap_bit(words, count, word_bits, 3) && bitmap_bit(words, count, word_bits, 4)) ||
        (bitmap_bit(words, count, word_bits, 0x10) && bitmap_bit(words, count, word_bits, 0x11));
    return true;
}

static bool handler_matches(const char *text, size_t length, const char *prefix)
{
    size_t i = strlen(prefix);
    if (length <= i || strncmp(text, prefix, i) != 0)
        return false;
    for (; i < length; ++i)
        if (text[i] < '0' || text[i] > '9')
            return false;
    return true;
}

static bool parse_handlers(record *r, const char *line)
{
    while (*line) {
        const char *start;
        size_t length;
        while (*line == ' ')
            ++line;
        start = line;
        while (*line && *line != ' ')
            ++line;
        length = (size_t)(line - start);
        if (handler_matches(start, length, "event")) {
            if (r->device.event[0] != '\0' ||
                !copy_field(r->device.event, sizeof(r->device.event), start, length))
                return false;
        } else if (handler_matches(start, length, "js")) {
            if (r->device.joystick[0] != '\0' ||
                !copy_field(r->device.joystick, sizeof(r->device.joystick), start, length))
                return false;
        } else if ((length == 3 && strncmp(start, "kbd", 3) == 0) ||
                   handler_matches(start, length, "mouse")) {
            r->keyboard_or_mouse = true;
        }
    }
    return true;
}

static void parse_line(record *r, const char *line, unsigned word_bits)
{
    if (strncmp(line, "I: ", 3) == 0)
        r->valid_id = parse_id(r, line + 3);
    else if (strncmp(line, "N: Name=\"", 9) == 0) {
        const size_t length = strlen(line + 9);
        if (length == 0 || line[9 + length - 1] != '"' ||
            !copy_field(r->device.name, sizeof(r->device.name), line + 9, length - 1))
            r->malformed = true;
    } else if (strncmp(line, "U: Uniq=", 8) == 0) {
        if (!copy_field(r->device.unique, sizeof(r->device.unique), line + 8, strlen(line + 8)))
            r->malformed = true;
    } else if (strncmp(line, "P: Phys=", 8) == 0) {
        if (!copy_field(r->device.physical, sizeof(r->device.physical), line + 8, strlen(line + 8)))
            r->malformed = true;
    } else if (strncmp(line, "S: Sysfs=", 9) == 0) {
        if (!copy_field(r->device.sysfs, sizeof(r->device.sysfs), line + 9, strlen(line + 9)))
            r->malformed = true;
    } else if (strncmp(line, "H: Handlers=", 12) == 0) {
        if (!parse_handlers(r, line + 12))
            r->malformed = true;
    } else if (strncmp(line, "B: KEY=", 7) == 0) {
        if (!parse_keys(r, line + 7, word_bits))
            r->malformed = true;
    } else if (strncmp(line, "B: ABS=", 7) == 0) {
        if (!parse_axes(r, line + 7, word_bits))
            r->malformed = true;
    }
}

static gp_result finish_record(record *r, gp_device *devices, size_t capacity, size_t *count)
{
    if (r->valid_id && !r->malformed && r->gamepad_keys &&
        r->device.event[0] != '\0' &&
        (r->device.joystick[0] != '\0' || (r->gamepad_axes && !r->keyboard_or_mouse)) &&
        (r->device.bus == BUS_USB || r->device.bus == BUS_BLUETOOTH)) {
        if (*count == capacity)
            return GP_CAPACITY_EXCEEDED;
        devices[(*count)++] = r->device;
    }
    memset(r, 0, sizeof(*r));
    return GP_OK;
}

gp_result gp_inventory_read(FILE *input, unsigned word_bits,
                            gp_device *devices, size_t capacity, size_t *count)
{
    char line[LINE_SIZE];
    record r = {0};
    gp_result result;
    if (!input || !devices || !count || (word_bits != 32 && word_bits != 64))
        return GP_INVALID_ARGUMENT;
    *count = 0;
    while (fgets(line, sizeof(line), input)) {
        size_t length = strlen(line);
        if (length == sizeof(line) - 1 && line[length - 1] != '\n') {
            int c;
            r.malformed = true;
            while ((c = fgetc(input)) != EOF && c != '\n') {}
            continue;
        }
        while (length && (line[length - 1] == '\n' || line[length - 1] == '\r'))
            line[--length] = '\0';
        if (length == 0) {
            result = finish_record(&r, devices, capacity, count);
            if (result != GP_OK)
                return result;
        } else {
            parse_line(&r, line, word_bits);
        }
    }
    if (ferror(input))
        return GP_IO_ERROR;
    return finish_record(&r, devices, capacity, count);
}

static size_t utf8_sequence_length(const unsigned char *p)
{
    size_t i, length;
    if (*p >= 0xc2 && *p <= 0xdf)
        length = 2;
    else if (*p >= 0xe0 && *p <= 0xef)
        length = 3;
    else if (*p >= 0xf0 && *p <= 0xf4)
        length = 4;
    else
        return 0;
    for (i = 1; i < length; ++i)
        if (p[i] < 0x80 || p[i] > 0xbf)
            return 0;
    if ((*p == 0xe0 && p[1] < 0xa0) || (*p == 0xed && p[1] > 0x9f) ||
        (*p == 0xf0 && p[1] < 0x90) || (*p == 0xf4 && p[1] > 0x8f))
        return 0;
    return length;
}

static void json_string(FILE *out, const char *value)
{
    const unsigned char *p = (const unsigned char *)value;
    fputc('"', out);
    while (*p) {
        if (*p >= 0x80) {
            size_t length = utf8_sequence_length(p);
            if (length) {
                fwrite(p, 1, length, out);
                p += length;
            } else {
                fputs("\\ufffd", out);
                ++p;
            }
            continue;
        }
        if (*p == '"' || *p == '\\')
            fputc('\\', out);
        if (*p < 0x20)
            fprintf(out, "\\u%04x", (unsigned)*p);
        else
            fputc(*p, out);
        ++p;
    }
    fputc('"', out);
}

gp_result gp_inventory_json(FILE *output, const gp_device *devices, size_t count)
{
    size_t i;
    if (!output || !devices || count > GP_MAX_DEVICES)
        return GP_INVALID_ARGUMENT;
    for (i = 0; i < count; ++i) {
        const gp_device *d = &devices[i];
        if (!memchr(d->name, '\0', sizeof(d->name)) ||
            !memchr(d->unique, '\0', sizeof(d->unique)) ||
            !memchr(d->physical, '\0', sizeof(d->physical)) ||
            !memchr(d->sysfs, '\0', sizeof(d->sysfs)) ||
            !memchr(d->event, '\0', sizeof(d->event)) ||
            !memchr(d->joystick, '\0', sizeof(d->joystick)))
            return GP_INVALID_ARGUMENT;
    }
    fputs("{\"returnValue\":true,\"devices\":[", output);
    for (i = 0; i < count; ++i) {
        const gp_device *d = &devices[i];
        if (i)
            fputc(',', output);
        fprintf(output, "{\"bus\":%u,\"vendor\":%u,\"product\":%u,\"version\":%u,\"name\":",
                (unsigned)d->bus, (unsigned)d->vendor, (unsigned)d->product, (unsigned)d->version);
        json_string(output, d->name);
        fputs(",\"unique\":", output);
        json_string(output, d->unique);
        fputs(",\"physical\":", output);
        json_string(output, d->physical);
        fputs(",\"sysfs\":", output);
        json_string(output, d->sysfs);
        fputs(",\"event\":", output);
        json_string(output, d->event);
        fputs(",\"joystick\":", output);
        json_string(output, d->joystick);
        fputc('}', output);
    }
    fputs("]}\n", output);
    return ferror(output) ? GP_IO_ERROR : GP_OK;
}
