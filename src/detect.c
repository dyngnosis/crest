#include "detect.h"
#include <stddef.h>

/* Heuristic magic-byte format detector.
 *
 * We inspect only the first few bytes of the payload; these overlap slightly
 * between CBOR and MessagePack, so CBOR is tested first because it has a
 * wider initial-byte range that maps cleanly onto RFC 7049 major types. */

detected_fmt_t detect_format(const uint8_t *data, size_t len) {
    if (!data || len == 0)
        return FMT_UNKNOWN;

    uint8_t b0 = data[0];

    /* ---- CBOR ----
     * MT 2 (byte string):  0x40-0x57
     * MT 3 (text string):  0x60-0x77  (overlaps MP fixstr — CBOR wins here)
     * MT 4 (array):        0x80-0x97, indefinite 0x9F
     * MT 5 (map):          0xA0-0xB7, indefinite 0xBF
     * MT 6 (tag):          0xC0-0xDB
     * MT 7 (float/simple): 0xF4-0xFB
     */
    if ((b0 >= 0x40 && b0 <= 0x57) ||
        (b0 >= 0x60 && b0 <= 0x7B) ||
        (b0 >= 0x80 && b0 <= 0x9F) ||
        (b0 >= 0xA0 && b0 <= 0xBF) ||
        (b0 >= 0xC0 && b0 <= 0xDB) ||
        (b0 >= 0xF4 && b0 <= 0xFB)) {
        return FMT_CBOR;
    }

    /* ---- MessagePack ----
     * fixmap:   0x80-0x8F
     * fixarray: 0x90-0x9F
     * fixstr:   0xA0-0xBF
     * array16/32: 0xDC, 0xDD
     * map16/32:   0xDE, 0xDF
     * bin8/16/32: 0xC4-0xC6
     * ext8/16/32: 0xC7-0xC9
     */
    if ((b0 >= 0x80 && b0 <= 0xBF) ||
        b0 == 0xDC || b0 == 0xDD   ||
        b0 == 0xDE || b0 == 0xDF   ||
        (b0 >= 0xC4 && b0 <= 0xC9)) {
        return FMT_MSGPACK;
    }

    /* ---- TLV ----
     * Expect at least 8 bytes (4-byte tag + 4-byte big-endian length).
     * The encoded length field must be plausible: non-zero and not larger
     * than what the remaining payload could accommodate. */
    if (len >= 8) {
        uint32_t tlv_len = ((uint32_t)data[4] << 24) |
                           ((uint32_t)data[5] << 16) |
                           ((uint32_t)data[6] <<  8) |
                            (uint32_t)data[7];
        if (tlv_len > 0 && (size_t)tlv_len <= len - 8) {
            return FMT_TLV;
        }
    }

    return FMT_UNKNOWN;
}

const char *fmt_name(detected_fmt_t fmt) {
    switch (fmt) {
        case FMT_MSGPACK: return "msgpack";
        case FMT_CBOR:    return "cbor";
        case FMT_TLV:     return "tlv";
        default:          return "unknown";
    }
}
