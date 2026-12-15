/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  UTF-8 ↔ UCS-4 codec.  Self-contained, zero external dependencies.
**
**  Compliant with Unicode 18.0 / RFC 3629.
**    - 1–4 byte sequences, overlong rejection, surrogate rejection
**    - ASCII fast path, 256-byte lookup table, unrolled switch
**    - Branchless encoder, fall-through decoder
*/
#ifndef CCUNICODE_H
#define CCUNICODE_H

/*
 * Branch prediction hint — marks error/edge paths that are almost never
 * taken in valid-UTF-8 input.  Compiler lays out the hot (taken) path
 * inline and moves the error handling out of line.
 */
#if defined(__GNUC__) || defined(__clang__)
  #define CCUNICODE_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
  #define CCUNICODE_UNLIKELY(x) (x)
#endif

/*
 * Portable fallthrough hint — suppresses -Wimplicit-fallthrough (GCC/Clang)
 * and C5260 (MSVC).
 */
#if defined(_MSC_VER)
  #define CCUNICODE_FALLTHROUGH __fallthrough
#else
  #define CCUNICODE_FALLTHROUGH /* fall through */
#endif

#if defined(__cplusplus) && __cplusplus >= 201703L
  #define CCUNICODE_NOEXCEPT noexcept
#else
  #define CCUNICODE_NOEXCEPT
#endif

#define CCUNICODE_INLINE static inline

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

/* Lookup tables indexed by (bytes - 1). */
static const uint8_t  lead_mark[4]  = { 0x00, 0xC0, 0xE0, 0xF0 };
static const uint8_t  lead_shift[4] = {    0,    6,   12,   18 };
static const uint32_t cp_ranges[5]  = { 0, 0, 0x80, 0x800, 0x10000 };

/* Tables for branchless multi-byte assembly: indexed by (bytes - 1). */
static const uint8_t byte_sh[4][4] = {
  { 0,  0,  0,  0},  /* ASCII: unused (goes through fast path) */
  { 6,  0,  0,  0},  /* 2-byte: lead<<6 | cont1 */
  {12,  6,  0,  0},  /* 3-byte: lead<<12 | cont1<<6 | cont2 */
  {18, 12,  6,  0},  /* 4-byte: lead<<18 | cont1<<12 | cont2<<6 | cont3 */
};
static const uint8_t byte_ms[4][4] = {
  {0x7F, 0x00, 0x00, 0x00},
  {0x1F, 0x3F, 0x00, 0x00},
  {0x0F, 0x3F, 0x3F, 0x00},
  {0x07, 0x3F, 0x3F, 0x3F},
};
/*
  * Lookup table: number of bytes in the sequence for each possible first byte.
  * 0   = invalid first byte (continuation bytes 0x80-0xBF,
  *                           overlong 2-byte leaders 0xC0-0xC1,
  *                           out-of-range leaders 0xF5-0xFF).
  * 1   = ASCII (handled above — included for completeness).
  * 2–4 = valid multi-byte sequence length.
  */
static const uint8_t seq_len[256] = {
  1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1, /* 00-1F */
  1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1, /* 20-3F */
  1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1, /* 40-5F */
  1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1, 1,1,1,1,1,1,1,1, /* 60-7F */
  0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0, /* 80-9F */
  0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0, /* A0-BF */
  0,0,                                                                /* C0-C1: overlong */
  2,2,2,2,2,2,2,2, 2,2,2,2,2,2,2,2, 2,2,2,2,2,2,2,2, 2,2,2,2,2,2,     /* C2-DF */
  3,3,3,3,3,3,3,3, 3,3,3,3,3,3,3,3,                                   /* E0-EF */
  4,4,4,4,4,                                                          /* F0-F4 */
  0,0,0,0,0,0,0,0, 0,0,0,                                             /* F5-FF: >U+10FFFF */
};

/*
 * White_Space bits for U+2000–U+20FF (bit N = U+2000 + N).
 * Covers U+2000–U+200A, U+2028, U+2029, U+202F and U+205F.
 * The ASCII set and the isolated code points U+0085, U+00A0, U+1680 and
 * U+3000 are handled by the scalar branches in ccunicode_isspace().
 */
static const uint8_t space_page20[32] = {
  0xFF, 0x07, 0x00, 0x00, 0x00, 0x83, 0x00, 0x00, /* 2000-203F */
  0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, /* 2040-207F */
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Internal: validate one UTF-8 sequence and (optionally) return its codepoint.
 *
 * Shared by ccunicode_to_codepoint (code != NULL) and ccunicode_verify
 * (code == NULL).  The assembled codepoint is always computed for
 * range/surrogate checks; writing it back is conditional on `code`.
 *
 * Returns bytes (1–4) on success, 0 on failure.
 */
CCUNICODE_INLINE
int ccunicode_validate_seq(const uint8_t *p, size_t len, uint32_t *code)
{
  if (p[0] < 0x80) {
    if (code) *code = p[0];
    return 1;
  }
  int bytes = seq_len[p[0]];
  if (CCUNICODE_UNLIKELY(bytes < 2)) return 0;
  if (CCUNICODE_UNLIKELY(len < (size_t)bytes)) return 0;

  /* Safe reads: predictable ternary → cmov/csel, no branch */
  uint32_t b1 = p[1];
  uint32_t b2 = (bytes >= 3) ? (uint32_t)p[2] : 0;
  uint32_t b3 = (bytes >= 4) ? (uint32_t)p[3] : 0;

  /* Continuation-byte validity: arithmetic masking, no branch */
  int bad  = ((b1 ^ 0x80) & 0xC0);
  bad |= (((b2 ^ 0x80) & 0xC0) & -(bytes >= 3));
  bad |= (((b3 ^ 0x80) & 0xC0) & -(bytes >= 4));
  if (CCUNICODE_UNLIKELY(bad)) return 0;

  /* Table-driven assembly */
  int idx = bytes - 1;
  uint32_t v = ((uint32_t)(p[0] & byte_ms[idx][0]) << byte_sh[idx][0])
             | ((uint32_t)(b1 & byte_ms[idx][1]) << byte_sh[idx][1])
             | ((uint32_t)(b2 & byte_ms[idx][2]) << byte_sh[idx][2])
             | ((uint32_t)(b3 & byte_ms[idx][3]) << byte_sh[idx][3]);

  /* Combined range/surrogate check */
  if (CCUNICODE_UNLIKELY((v < cp_ranges[bytes]) | (v > 0x10FFFF)
      | ((uint32_t)(v - 0xD800) < 0x0800u))) return 0;

  if (code) *code = v;
  return bytes;
}

/**
 * @brief Convert one UTF-8 character to its UCS-4 code point.
 *
 * @param str Pointer to UTF-8 encoded byte sequence (not necessarily null-terminated).
 * @param len Number of bytes available in the buffer (must be > 0).
 * @param val Pointer to a uint32_t variable that will receive the code point on success.
 * @return    Number of UTF-8 bytes consumed (1–4) on success,
 *            0 on failure (invalid encoding, incomplete sequence, or invalid code point).
 */
CCUNICODE_INLINE
int ccunicode_to_codepoint(const char *str, size_t len, uint32_t *val) CCUNICODE_NOEXCEPT
{
  if (CCUNICODE_UNLIKELY(!str || len == 0 || !val)) return 0;
  return ccunicode_validate_seq((const uint8_t *)str, len, val);
}

/**
 * @brief Encode a UCS-4 code point into UTF-8.
 *
 * Performance-oriented implementation:
 *     - Branchless byte-count computation (compiler emits SETcc/CMOV, not jumps).
 *     - Table-driven first byte eliminates per-case prefix logic.
 *     - Fall-through switch unrolls continuation-byte writes with a single shift
 *       chain — same pattern as the decoder.
 *
 * @param val  UCS-4 code point to encode.
 * @param str  Destination buffer (at least 4 bytes).
 * @param len  [out] Number of UTF-8 bytes written (1–4).
 * @return     true on success, false for invalid code points
 *             (surrogates, > U+10FFFF, or null parameters).
 */
CCUNICODE_INLINE
bool ccunicode_from_codepoint(uint32_t val, char str[4], int *len) CCUNICODE_NOEXCEPT
{
  if (CCUNICODE_UNLIKELY(!str || !len)) return false;

  /* Unicode range caps at U+10FFFF. */
  if (CCUNICODE_UNLIKELY(val > 0x10FFFF)) return false;
  /* Surrogates are not valid Unicode scalar values. */
  if (CCUNICODE_UNLIKELY(val >= 0xD800 && val <= 0xDFFF)) return false;

  uint8_t *p = (uint8_t *)str;

  /*
   * Branchless byte count: 1 + (val > 0x7F) + (val > 0x7FF) + (val > 0xFFFF).
   * The compiler lowers this to SETcc/arithmetic — no mispredict penalty.
   */
  int bytes = 1 + (val > 0x7F) + (val > 0x7FF) + (val > 0xFFFF);

  int idx = bytes - 1;
  p[0] = (uint8_t)(lead_mark[idx] | (val >> lead_shift[idx]));

  /*
   * Continuation bytes via fall-through switch — same unrolled pattern
   * as the decoder.  Writes LSB first, shifts val right 6 bits at each
   * step so the next byte picks up the next 6-bit window.
   */
  switch (bytes) {
    case 4:
      p[3] = (uint8_t)(0x80 | (val & 0x3F));
      val >>= 6;
      CCUNICODE_FALLTHROUGH;
    case 3:
      p[2] = (uint8_t)(0x80 | (val & 0x3F));
      val >>= 6;
      CCUNICODE_FALLTHROUGH;
    case 2:
      p[1] = (uint8_t)(0x80 | (val & 0x3F));
      break;
  }

  *len = bytes;
  return true;
}

/**
 * @brief Test whether a code point is Unicode White_Space.
 *
 * Recognizes the 25 White_Space code points of Unicode 18.0:
 *   U+0009–U+000D, U+0020, U+0085, U+00A0, U+1680,
 *   U+2000–U+200A, U+2028, U+2029, U+202F, U+205F, U+3000.
 *
 * The ASCII subset (U+0009–U+000D and U+0020) matches C isspace() in the
 * "C" locale, but this function is locale-independent and never consults
 * <ctype.h>.
 *
 * @param cp  UCS-4 code point; values above U+10FFFF return false.
 * @return    true for White_Space code points, false otherwise.
 */
CCUNICODE_INLINE
bool ccunicode_isspace(uint32_t cp) CCUNICODE_NOEXCEPT
{
  /* ASCII fast path: 0x09–0x0D and 0x20. */
  if (cp < 0x80)
    return (cp == 0x20) | ((cp - 0x09) <= 4);

  /* U+2000–U+20FF: one 32-byte bitmap covers 16 of the 25 code points.
   * Unsigned wraparound sends cp < 0x2000 to the scalar branches below. */
  if ((cp - 0x2000) < 0x100)
    return (space_page20[(cp & 0xFF) >> 3] >> (cp & 7)) & 1;

  /* Remaining isolated code points. */
  return (cp == 0x3000) | (cp == 0x1680) | (cp == 0xA0) | (cp == 0x85);
}

/**
 * @brief Test whether the next UTF-8 sequence is Unicode White_Space.
 *
 * @param str  Input buffer (not necessarily null-terminated).
 * @param len  Number of bytes available (must be > 0).
 * @return     Number of bytes in the sequence (1–4) when it is White_Space,
 *             0 when it is not White_Space or the sequence is invalid.
 */
CCUNICODE_INLINE
int ccunicode_isspace_utf8(const char *str, size_t len) CCUNICODE_NOEXCEPT
{
  uint32_t cp;
  int n;

  if (CCUNICODE_UNLIKELY(!str || len == 0)) return 0;
  n = ccunicode_to_codepoint(str, len, &cp);
  if (CCUNICODE_UNLIKELY(!n)) return 0;
  return ccunicode_isspace(cp) ? n : 0;
}

/**
 * @brief Test whether a code point terminates a line.
 *
 * Recognizes U+000A (LF), U+000B (VT), U+000C (FF), U+000D (CR),
 * U+0085 (NEL), U+2028 (LS) and U+2029 (PS).  A CRLF pair is two code points.
 *
 * @param cp  UCS-4 code point.
 * @return    true for the seven line terminators, false otherwise.
 */
CCUNICODE_INLINE
bool ccunicode_is_newline(uint32_t cp) CCUNICODE_NOEXCEPT
{
  return ((cp - 0x0A) <= 3) | (cp == 0x85) | (cp == 0x2028) | (cp == 0x2029);
}

/**
 * @brief Test whether a code point is horizontal white space.
 *
 * This is White_Space minus line terminators: U+0009 (TAB) plus the Zs
 * category (U+0020, U+00A0, U+1680, U+2000–U+200A, U+202F, U+205F, U+3000).
 *
 * @param cp  UCS-4 code point.
 * @return    true for blank code points, false otherwise.
 */
CCUNICODE_INLINE
bool ccunicode_is_blank(uint32_t cp) CCUNICODE_NOEXCEPT
{
  return ccunicode_isspace(cp) & !ccunicode_is_newline(cp);
}

/**
 * @brief Test whether a code point is a Unicode control character (Cc).
 *
 * Covers exactly U+0000–U+001F and U+007F–U+009F.
 *
 * @param cp  UCS-4 code point.
 * @return    true for Cc code points, false otherwise.
 */
CCUNICODE_INLINE
bool ccunicode_is_control(uint32_t cp) CCUNICODE_NOEXCEPT
{
  return (cp <= 0x1F) | ((cp - 0x7F) <= 0x20);
}

/**
 * @brief Test whether a code point is ASCII.
 *
 * @param cp  UCS-4 code point.
 * @return    true for U+0000–U+007F, false otherwise.
 */
CCUNICODE_INLINE
bool ccunicode_is_ascii(uint32_t cp) CCUNICODE_NOEXCEPT
{
  return cp < 0x80;
}

/**
 * @brief Test whether a code point is a UTF-16 surrogate half.
 *
 * @param cp  UCS-4 code point.
 * @return    true for U+D800–U+DFFF, false otherwise.
 */
CCUNICODE_INLINE
bool ccunicode_is_surrogate(uint32_t cp) CCUNICODE_NOEXCEPT
{
  return (cp - 0xD800) < 0x800;
}

/**
 * @brief Test whether a code point is a Unicode scalar value.
 *
 * A scalar value is any code point in U+0000–U+10FFFF that is not a
 * surrogate (U+D800–U+DFFF).
 *
 * @param cp  UCS-4 code point.
 * @return    true for scalar values, false otherwise.
 */
CCUNICODE_INLINE
bool ccunicode_is_scalar(uint32_t cp) CCUNICODE_NOEXCEPT
{
  return (cp <= 0x10FFFF) & ((cp - 0xD800) >= 0x800);
}

/**
 * @brief Test whether a code point has zero display width.
 *
 * Covers U+200B (ZWSP), U+200C (ZWNJ), U+200D (ZWJ), U+2060 (WJ),
 * U+180E (Mongolian vowel separator) and U+FEFF (BOM/ZWNBSP).
 * U+00AD (soft hyphen) is intentionally excluded: it is Cf but not zero-width.
 *
 * @param cp  UCS-4 code point.
 * @return    true for the listed zero-width code points, false otherwise.
 */
CCUNICODE_INLINE
bool ccunicode_is_zero_width(uint32_t cp) CCUNICODE_NOEXCEPT
{
  return ((cp - 0x200B) <= 2) | (cp == 0x2060) | (cp == 0x180E) | (cp == 0xFEFF);
}

/**
 * @brief Test whether a code point is the byte-order mark.
 *
 * @param cp  UCS-4 code point.
 * @return    true for U+FEFF, false otherwise.
 */
CCUNICODE_INLINE
bool ccunicode_is_bom(uint32_t cp) CCUNICODE_NOEXCEPT
{
  return cp == 0xFEFF;
}

/**
 * @brief Test whether a buffer contains only ASCII bytes.
 *
 * A buffer containing any multi-byte UTF-8 sequence or any byte >= 0x80
 * returns false.  NULL returns true only when len is 0.
 *
 * @param str  Input buffer (not necessarily null-terminated).
 * @param len  Number of bytes in the buffer.
 * @return     true if every byte is < 0x80, false otherwise.
 */
CCUNICODE_INLINE
bool ccunicode_is_ascii_utf8(const char *str, size_t len) CCUNICODE_NOEXCEPT
{
  size_t i = 0;

  if (CCUNICODE_UNLIKELY(!str)) return len == 0;
  while (i + 8 <= len) {
    uint64_t w;
    memcpy(&w, str + i, sizeof w);
    if (CCUNICODE_UNLIKELY(w & 0x8080808080808080ULL)) return false;
    i += 8;
  }
  while (i < len) {
    if (CCUNICODE_UNLIKELY((uint8_t)str[i] & 0x80)) return false;
    i++;
  }
  return true;
}

/**
 * @brief Count the code points in a UTF-8 buffer.
 *
 * @param str  Input buffer (not necessarily null-terminated).
 * @param len  Number of bytes in the buffer.
 * @return     Number of code points, or -1 when str is NULL with len > 0,
 *             or when the buffer contains invalid UTF-8.
 */
CCUNICODE_INLINE
int64_t ccunicode_count(const char *str, size_t len) CCUNICODE_NOEXCEPT
{
  size_t off = 0;
  int64_t n = 0;

  if (CCUNICODE_UNLIKELY(!str)) return len == 0 ? 0 : -1;
  while (off < len) {
    uint8_t b = (uint8_t)str[off];
    int k;
    if (b < 0x80) {
      off++;
      n++;
      continue;
    }
    k = ccunicode_validate_seq((const uint8_t *)str + off, len - off, NULL);
    if (CCUNICODE_UNLIKELY(!k)) return -1;
    off += (size_t)k;
    n++;
  }
  return n;
}

/**
 * @brief Test whether a UTF-8 buffer consists only of White_Space.
 *
 * An empty buffer returns true.  Invalid UTF-8, or a NULL pointer with a
 * non-zero length, returns false.
 *
 * @param str  Input buffer (not necessarily null-terminated).
 * @param len  Number of bytes in the buffer.
 * @return     true if every code point is White_Space (or len == 0).
 */
CCUNICODE_INLINE
bool ccunicode_is_all_space(const char *str, size_t len) CCUNICODE_NOEXCEPT
{
  size_t off = 0;

  if (CCUNICODE_UNLIKELY(!str)) return false;
  while (off < len) {
    uint32_t cp;
    int n = ccunicode_to_codepoint(str + off, len - off, &cp);
    if (CCUNICODE_UNLIKELY(!n)) return false;
    if (!ccunicode_isspace(cp)) return false;
    off += (size_t)n;
  }
  return true;
}

/**
 * @brief Return the byte length of a UTF-8 sequence from its first byte.
 *
 * @param first  First byte of a UTF-8 sequence.
 * @return       1–4 for a valid lead byte, 0 for invalid first bytes
 *               (continuation bytes, overlong leaders, leaders > U+10FFFF).
 */
CCUNICODE_INLINE
int ccunicode_seq_len(uint8_t first) CCUNICODE_NOEXCEPT
{
  return seq_len[first];
}

/**
 * @brief Validate that a buffer contains well-formed UTF-8.
 *
 * Scans the input linearly, checking each sequence for:
 *   - valid lead byte
 *   - correctly formatted continuation bytes
 *   - no overlong encodings
 *   - no surrogate halves (U+D800–U+DFFF)
 *   - no code points beyond U+10FFFF
 *
 * @param str  Input buffer (not necessarily null-terminated).
 * @param len  Number of bytes in the buffer.
 * @return     true if the entire buffer is valid UTF-8, false otherwise.
 */
CCUNICODE_INLINE
bool ccunicode_verify(const char *str, size_t len) CCUNICODE_NOEXCEPT
{
  size_t offset = 0;

  /* 4× unrolled loop: process 4 sequences per iteration.
   * All 4 decoded before any error check — eliminates 3 of 4 branches
   * from the hot path.  A single multiply-and-test catches any failure. */
  while (len - offset >= 16) {
    int n1 = ccunicode_validate_seq((const uint8_t *)str + offset,
                                    len - offset, NULL);
    int n2 = ccunicode_validate_seq((const uint8_t *)str + offset + n1,
                                    len - offset - n1, NULL);
    int n3 = ccunicode_validate_seq((const uint8_t *)str + offset + n1 + n2,
                                    len - offset - n1 - n2, NULL);
    int n4 = ccunicode_validate_seq((const uint8_t *)str + offset + n1 + n2 + n3,
                                    len - offset - n1 - n2 - n3, NULL);
    if (CCUNICODE_UNLIKELY(!(n1 * n2 * n3 * n4))) return false;
    offset += (size_t)(n1 + n2 + n3 + n4);
  }

  /* Tail: process remaining bytes one by one */
  const uint8_t *p = (const uint8_t *)str + offset;
  size_t remain = len - offset;
  while (remain) {
    if (p[0] < 0x80) {
      p++; remain--;            /* ASCII fast path: inline, no function call */
      continue;
    }
    int n = ccunicode_validate_seq(p, remain, NULL);
    if (CCUNICODE_UNLIKELY(!n)) return false;
    p += n; remain -= (size_t)n;
  }

  return true;
}

#ifdef __cplusplus
}
#endif

/* ── internal implementation macros (must not leak into user TUs) ─────── */

#undef CCUNICODE_UNLIKELY
#undef CCUNICODE_FALLTHROUGH

#endif /* CCUNICODE_H */
