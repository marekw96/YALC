#include "inflate.h"

#include <string.h>

#define WINDOW_SIZE 32768u
#define WINDOW_MASK (WINDOW_SIZE - 1u)
#define FLUSH_CHUNK 4096u
#define MAX_BITS 15
#define MAX_LCODES 286
#define MAX_DCODES 30
#define MAX_CODES (MAX_LCODES + MAX_DCODES)

typedef struct {
    int16_t count[MAX_BITS + 1];
    int16_t symbol[MAX_LCODES];
} HuffTable;

typedef struct {
    const uint8_t* src;
    size_t src_len;
    size_t src_pos;

    uint32_t bit_buf;
    int bit_count;

    uint32_t expected_out;
    uint32_t total_out;
    uint32_t win_pos;

    uint32_t adler_s1;
    uint32_t adler_s2;

    ota_inflate_write_cb write_cb;
    void* write_ctx;
    int err;
} InflateState;

// Static storage keeps stack small on RP2040 and avoids heap allocation.
static uint8_t g_window[WINDOW_SIZE];
static HuffTable g_len_table;
static HuffTable g_dist_table;
static int16_t g_lengths[MAX_CODES];

static const uint16_t kLenBase[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
    35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
};
static const uint8_t kLenExtra[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
    3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
};
static const uint16_t kDistBase[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
    257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
};
static const uint8_t kDistExtra[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
    7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};
static const uint8_t kCodeLenOrder[19] = {
    16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
};

static int need_bits(InflateState* s, int n) {
    while (s->bit_count < n) {
        if (s->src_pos >= s->src_len) {
            s->err = -1;
            return -1;
        }
        s->bit_buf |= ((uint32_t)s->src[s->src_pos++]) << s->bit_count;
        s->bit_count += 8;
    }
    return 0;
}

static uint32_t get_bits(InflateState* s, int n) {
    if (n == 0) {
        return 0;
    }
    if (need_bits(s, n) != 0) {
        return 0;
    }
    const uint32_t val = s->bit_buf & ((1u << n) - 1u);
    s->bit_buf >>= n;
    s->bit_count -= n;
    return val;
}

static void align_byte(InflateState* s) {
    const int drop = s->bit_count & 7;
    s->bit_buf >>= drop;
    s->bit_count -= drop;
}

static int get_byte(InflateState* s) {
    if (s->bit_count >= 8) {
        const int b = (int)(s->bit_buf & 0xFFu);
        s->bit_buf >>= 8;
        s->bit_count -= 8;
        return b;
    }
    if (s->src_pos >= s->src_len) {
        s->err = -1;
        return -1;
    }
    return (int)s->src[s->src_pos++];
}

static void adler_update_chunk(InflateState* s, const uint8_t* data, size_t len) {
    uint32_t s1 = s->adler_s1;
    uint32_t s2 = s->adler_s2;
    for (size_t i = 0; i < len; ++i) {
        s1 += data[i];
        if (s1 >= 65521u) {
            s1 -= 65521u;
        }
        s2 += s1;
        if (s2 >= 65521u) {
            s2 -= 65521u;
        }
    }
    s->adler_s1 = s1;
    s->adler_s2 = s2;
}

static int flush_chunk(InflateState* s, const uint8_t* data, size_t len) {
    adler_update_chunk(s, data, len);
    if (s->write_cb(s->write_ctx, data, len) != 0) {
        s->err = -2;
        return -2;
    }
    return 0;
}

static int emit_byte(InflateState* s, uint8_t b) {
    if (s->total_out >= s->expected_out) {
        s->err = -3;
        return -3;
    }
    g_window[s->win_pos] = b;
    s->win_pos = (s->win_pos + 1u) & WINDOW_MASK;
    s->total_out++;

    // FLUSH_CHUNK divides WINDOW_SIZE, so every completed chunk is contiguous.
    if ((s->win_pos & (FLUSH_CHUNK - 1u)) == 0u) {
        const uint32_t start = (s->win_pos - FLUSH_CHUNK) & WINDOW_MASK;
        return flush_chunk(s, g_window + start, FLUSH_CHUNK);
    }
    return 0;
}

static int build_table(HuffTable* t, const int16_t* lengths, int num_syms) {
    int16_t offs[MAX_BITS + 1];
    memset(t->count, 0, sizeof(t->count));

    for (int i = 0; i < num_syms; ++i) {
        const int len = lengths[i];
        if (len < 0 || len > MAX_BITS) {
            return -4;
        }
        t->count[len]++;
    }

    if (t->count[0] == num_syms) {
        return 0;
    }

    int left = 1;
    for (int len = 1; len <= MAX_BITS; ++len) {
        left <<= 1;
        left -= t->count[len];
        if (left < 0) {
            return -5;
        }
    }

    offs[1] = 0;
    for (int len = 1; len < MAX_BITS; ++len) {
        offs[len + 1] = (int16_t)(offs[len] + t->count[len]);
    }

    for (int sym = 0; sym < num_syms; ++sym) {
        const int len = lengths[sym];
        if (len != 0) {
            t->symbol[offs[len]++] = (int16_t)sym;
        }
    }
    return 0;
}

static int decode_symbol(InflateState* s, const HuffTable* t) {
    int code = 0;
    int first = 0;
    int index = 0;
    for (int len = 1; len <= MAX_BITS; ++len) {
        if (need_bits(s, 1) != 0) {
            return -1;
        }
        code |= (int)(s->bit_buf & 1u);
        s->bit_buf >>= 1;
        s->bit_count -= 1;

        const int count = t->count[len];
        if (code - count < first) {
            return t->symbol[index + (code - first)];
        }
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    s->err = -6;
    return -6;
}

static int decode_huffman_block(InflateState* s, const HuffTable* lt, const HuffTable* dt) {
    for (;;) {
        const int sym = decode_symbol(s, lt);
        if (sym < 0) {
            return sym;
        }
        if (sym < 256) {
            if (emit_byte(s, (uint8_t)sym) != 0) {
                return s->err;
            }
            continue;
        }
        if (sym == 256) {
            return 0;
        }
        const int len_idx = sym - 257;
        if (len_idx < 0 || len_idx >= 29) {
            s->err = -7;
            return -7;
        }
        const uint32_t match_len = kLenBase[len_idx] + get_bits(s, kLenExtra[len_idx]);
        if (s->err != 0) {
            return s->err;
        }

        const int dist_sym = decode_symbol(s, dt);
        if (dist_sym < 0 || dist_sym >= 30) {
            s->err = -8;
            return -8;
        }
        const uint32_t dist = kDistBase[dist_sym] + get_bits(s, kDistExtra[dist_sym]);
        if (s->err != 0) {
            return s->err;
        }
        if (dist == 0 || dist > s->total_out || dist > WINDOW_SIZE) {
            s->err = -9;
            return -9;
        }

        for (uint32_t i = 0; i < match_len; ++i) {
            const uint8_t b = g_window[(s->win_pos - dist) & WINDOW_MASK];
            if (emit_byte(s, b) != 0) {
                return s->err;
            }
        }
    }
}

static int inflate_stored(InflateState* s) {
    align_byte(s);
    const int l0 = get_byte(s);
    const int l1 = get_byte(s);
    const int n0 = get_byte(s);
    const int n1 = get_byte(s);
    if (s->err != 0) {
        return s->err;
    }
    const uint16_t len = (uint16_t)(l0 | (l1 << 8));
    const uint16_t nlen = (uint16_t)(n0 | (n1 << 8));
    if (len != (uint16_t)(~nlen)) {
        s->err = -10;
        return -10;
    }
    for (uint16_t i = 0; i < len; ++i) {
        const int b = get_byte(s);
        if (b < 0) {
            return s->err;
        }
        if (emit_byte(s, (uint8_t)b) != 0) {
            return s->err;
        }
    }
    return 0;
}

static int inflate_fixed(InflateState* s) {
    int i = 0;
    for (; i < 144; ++i) g_lengths[i] = 8;
    for (; i < 256; ++i) g_lengths[i] = 9;
    for (; i < 280; ++i) g_lengths[i] = 7;
    for (; i < 288; ++i) g_lengths[i] = 8;
    if (build_table(&g_len_table, g_lengths, 288) != 0) {
        s->err = -11;
        return -11;
    }
    for (i = 0; i < 32; ++i) g_lengths[i] = 5;
    if (build_table(&g_dist_table, g_lengths, 32) != 0) {
        s->err = -11;
        return -11;
    }
    return decode_huffman_block(s, &g_len_table, &g_dist_table);
}

static int inflate_dynamic(InflateState* s) {
    const int hlit = (int)get_bits(s, 5) + 257;
    const int hdist = (int)get_bits(s, 5) + 1;
    const int hclen = (int)get_bits(s, 4) + 4;
    if (s->err != 0 || hlit > MAX_LCODES || hdist > MAX_DCODES) {
        s->err = -12;
        return -12;
    }

    memset(g_lengths, 0, sizeof(int16_t) * 19);
    for (int i = 0; i < hclen; ++i) {
        g_lengths[kCodeLenOrder[i]] = (int16_t)get_bits(s, 3);
        if (s->err != 0) {
            return s->err;
        }
    }
    if (build_table(&g_len_table, g_lengths, 19) != 0) {
        s->err = -13;
        return -13;
    }

    const int total = hlit + hdist;
    int idx = 0;
    while (idx < total) {
        const int sym = decode_symbol(s, &g_len_table);
        if (sym < 0) {
            return sym;
        }
        if (sym < 16) {
            g_lengths[idx++] = (int16_t)sym;
        } else {
            int16_t val = 0;
            int rep = 0;
            if (sym == 16) {
                if (idx == 0) {
                    s->err = -14;
                    return -14;
                }
                val = g_lengths[idx - 1];
                rep = 3 + (int)get_bits(s, 2);
            } else if (sym == 17) {
                rep = 3 + (int)get_bits(s, 3);
            } else if (sym == 18) {
                rep = 11 + (int)get_bits(s, 7);
            } else {
                s->err = -15;
                return -15;
            }
            if (s->err != 0 || idx + rep > total) {
                s->err = -16;
                return -16;
            }
            for (int j = 0; j < rep; ++j) {
                g_lengths[idx++] = val;
            }
        }
    }

    if (g_lengths[256] == 0) {
        s->err = -17;
        return -17;
    }
    if (build_table(&g_len_table, g_lengths, hlit) != 0) {
        s->err = -18;
        return -18;
    }
    if (build_table(&g_dist_table, g_lengths + hlit, hdist) != 0) {
        s->err = -19;
        return -19;
    }
    return decode_huffman_block(s, &g_len_table, &g_dist_table);
}

int ota_zlib_inflate(
    const uint8_t* src,
    size_t src_len,
    uint32_t expected_out_len,
    ota_inflate_write_cb write_cb,
    void* write_ctx)
{
    if (src == NULL || write_cb == NULL || src_len < 6u) {
        return -20;
    }

    // Validate RFC 1950 zlib header (DEFLATE, window <= 32 KiB, no preset dictionary).
    const uint8_t cmf = src[0];
    const uint8_t flg = src[1];
    if ((cmf & 0x0Fu) != 8u || (cmf >> 4) > 7u) {
        return -21;
    }
    if ((((uint16_t)cmf << 8) + flg) % 31u != 0u) {
        return -22;
    }
    if ((flg & 0x20u) != 0u) {
        return -23;
    }

    InflateState s;
    memset(&s, 0, sizeof(s));
    s.src = src;
    s.src_len = src_len;
    s.src_pos = 2u;
    s.expected_out = expected_out_len;
    s.adler_s1 = 1u;
    s.adler_s2 = 0u;
    s.write_cb = write_cb;
    s.write_ctx = write_ctx;

    uint32_t bfinal = 0;
    do {
        bfinal = get_bits(&s, 1);
        const uint32_t btype = get_bits(&s, 2);
        if (s.err != 0) {
            return s.err;
        }
        int rc = 0;
        if (btype == 0u) {
            rc = inflate_stored(&s);
        } else if (btype == 1u) {
            rc = inflate_fixed(&s);
        } else if (btype == 2u) {
            rc = inflate_dynamic(&s);
        } else {
            return -24;
        }
        if (rc != 0) {
            return rc;
        }
    } while (!bfinal);

    const uint32_t rem = s.win_pos & (FLUSH_CHUNK - 1u);
    if (rem != 0u) {
        const uint32_t start = s.win_pos - rem;
        if (flush_chunk(&s, g_window + start, rem) != 0) {
            return s.err;
        }
    }

    if (s.total_out != expected_out_len) {
        return -25;
    }

    align_byte(&s);
    const int a0 = get_byte(&s);
    const int a1 = get_byte(&s);
    const int a2 = get_byte(&s);
    const int a3 = get_byte(&s);
    if (s.err != 0) {
        return -26;
    }
    const uint32_t expected_adler =
        ((uint32_t)a0 << 24) | ((uint32_t)a1 << 16) | ((uint32_t)a2 << 8) | (uint32_t)a3;
    const uint32_t actual_adler = (s.adler_s2 << 16) | s.adler_s1;
    if (expected_adler != actual_adler) {
        return -27;
    }

    // Reject trailing unconsumed bytes.
    const size_t consumed = s.src_pos - (size_t)(s.bit_count / 8);
    if (consumed != src_len) {
        return -28;
    }

    return 0;
}
