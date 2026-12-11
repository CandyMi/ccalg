/*
**  LICENSE: BSD
**  Author: CandyMi[https://github.com/candymi]
**
**  Test suite for ccunicode (UTF-8 ↔ UCS-4 codec)
**  Build:  gcc -std=c99 -Wall -Wextra -o test_ccunicode test_ccunicode.c && ./test_ccunicode
*/
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include "../include/ccunicode.h"

/* ── test harness ─────────────────────────────────────────────────────── */
static int passed, failed;
#define TEST(name) static void test_##name(void)
#define ASSERT(cond) do { \
  if (!(cond)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failed++; } \
  else passed++; \
} while(0)
#define RUN(name) do { printf("  %s\n", #name); test_##name(); } while(0)

/* ── helpers ──────────────────────────────────────────────────────────── */

/* Encode a codepoint, then decode back and verify round-trip. */
static int roundtrip(uint32_t cp) {
  char buf[8];
  int n;
  if (!ccunicode_from_codepoint(cp, buf, &n)) return -1;
  if (n < 1 || n > 4) return -2;
  uint32_t out;
  int m = ccunicode_to_codepoint(buf, n, &out);
  if (m != n) return -3;
  if (out != cp) return -4;
  return 0;
}

/* ── basic ASCII ──────────────────────────────────────────────────────── */

TEST(ascii_null) {
  uint32_t cp;
  /* null terminator */
  int n = ccunicode_to_codepoint("\x00", 1, &cp);
  ASSERT(n == 1);
  ASSERT(cp == 0x00);
}

TEST(ascii_basic) {
  uint32_t cp;
  /* 'A' = U+0041 */
  int n = ccunicode_to_codepoint("A", 1, &cp);
  ASSERT(n == 1);
  ASSERT(cp == 0x41);
}

TEST(ascii_delim) {
  uint32_t cp;
  /* 0x7F is the highest ASCII value */
  int n = ccunicode_to_codepoint("\x7F", 1, &cp);
  ASSERT(n == 1);
  ASSERT(cp == 0x7F);
}

/* ── multi-byte encode/decode ─────────────────────────────────────────── */

TEST(two_byte_min) {
  /* U+0080 — minimum 2-byte sequence: 0xC2 0x80 */
  uint32_t cp;
  int n = ccunicode_to_codepoint("\xC2\x80", 2, &cp);
  ASSERT(n == 2);
  ASSERT(cp == 0x80);
}

TEST(two_byte_max) {
  /* U+07FF — maximum 2-byte sequence: 0xDF 0xBF */
  uint32_t cp;
  int n = ccunicode_to_codepoint("\xDF\xBF", 2, &cp);
  ASSERT(n == 2);
  ASSERT(cp == 0x7FF);
}

TEST(three_byte_min) {
  /* U+0800 — minimum 3-byte sequence: 0xE0 0xA0 0x80 */
  uint32_t cp;
  int n = ccunicode_to_codepoint("\xE0\xA0\x80", 3, &cp);
  ASSERT(n == 3);
  ASSERT(cp == 0x800);
}

TEST(three_byte_max) {
  /* U+FFFF — maximum 3-byte sequence: 0xEF 0xBF 0xBF */
  uint32_t cp;
  int n = ccunicode_to_codepoint("\xEF\xBF\xBF", 3, &cp);
  ASSERT(n == 3);
  ASSERT(cp == 0xFFFF);
}

TEST(four_byte_min) {
  /* U+10000 — minimum 4-byte sequence: 0xF0 0x90 0x80 0x80 */
  uint32_t cp;
  int n = ccunicode_to_codepoint("\xF0\x90\x80\x80", 4, &cp);
  ASSERT(n == 4);
  ASSERT(cp == 0x10000);
}

TEST(four_byte_max) {
  /* U+10FFFF — maximum valid 4-byte: 0xF4 0x8F 0xBF 0xBF */
  uint32_t cp;
  int n = ccunicode_to_codepoint("\xF4\x8F\xBF\xBF", 4, &cp);
  ASSERT(n == 4);
  ASSERT(cp == 0x10FFFF);
}

/* ── from_codepoint (encode) ──────────────────────────────────────────── */

TEST(encode_ascii) {
  char buf[8];
  int n;
  ASSERT(ccunicode_from_codepoint(0x41, buf, &n));
  ASSERT(n == 1);
  ASSERT((unsigned char)buf[0] == 0x41);
}

TEST(encode_two_byte) {
  char buf[8];
  int n;
  ASSERT(ccunicode_from_codepoint(0x80, buf, &n));
  ASSERT(n == 2);
  ASSERT((unsigned char)buf[0] == 0xC2);
  ASSERT((unsigned char)buf[1] == 0x80);
}

TEST(encode_three_byte) {
  char buf[8];
  int n;
  ASSERT(ccunicode_from_codepoint(0x800, buf, &n));
  ASSERT(n == 3);
  ASSERT((unsigned char)buf[0] == 0xE0);
  ASSERT((unsigned char)buf[1] == 0xA0);
  ASSERT((unsigned char)buf[2] == 0x80);
}

TEST(encode_four_byte) {
  char buf[8];
  int n;
  ASSERT(ccunicode_from_codepoint(0x10000, buf, &n));
  ASSERT(n == 4);
  ASSERT((unsigned char)buf[0] == 0xF0);
  ASSERT((unsigned char)buf[1] == 0x90);
  ASSERT((unsigned char)buf[2] == 0x80);
  ASSERT((unsigned char)buf[3] == 0x80);
}

TEST(encode_emoji) {
  /* U+1F600 = 😀 */
  char buf[8];
  int n;
  ASSERT(ccunicode_from_codepoint(0x1F600, buf, &n));
  ASSERT(n == 4);
  uint32_t cp;
  int m = ccunicode_to_codepoint(buf, n, &cp);
  ASSERT(m == 4);
  ASSERT(cp == 0x1F600);
}

/* ── round-trip ───────────────────────────────────────────────────────── */

TEST(roundtrip_boundaries) {
  /* Test key boundary values across all ranges */
  ASSERT(roundtrip(0x00) == 0);
  ASSERT(roundtrip(0x41) == 0);
  ASSERT(roundtrip(0x7F) == 0);
  ASSERT(roundtrip(0x80) == 0);
  ASSERT(roundtrip(0x7FF) == 0);
  ASSERT(roundtrip(0x800) == 0);
  ASSERT(roundtrip(0xFFFF) == 0);
  ASSERT(roundtrip(0x10000) == 0);
  ASSERT(roundtrip(0x10FFFF) == 0);
}

TEST(roundtrip_cjk) {
  /* U+4E2D = 中, U+6587 = 文, U+5B57 = 字 */
  ASSERT(roundtrip(0x4E2D) == 0);
  ASSERT(roundtrip(0x6587) == 0);
  ASSERT(roundtrip(0x5B57) == 0);
}

TEST(roundtrip_musical) {
  /* U+1D11E = 𝄞 musical symbol G clef */
  ASSERT(roundtrip(0x1D11E) == 0);
}

TEST(roundtrip_unicode_18_blocks) {
  /* Unicode 18.0 additions: Proto-Cuneiform numerals (U+12550),
   * Jurchen (U+18E00), Seal (U+3D000), and the CJK Ext D endpoint
   * extended to U+2B81E.  All are ordinary scalar values, so the
   * codec requires no repertoire-specific handling. */
  ASSERT(roundtrip(0x12550) == 0);
  ASSERT(roundtrip(0x18E00) == 0);
  ASSERT(roundtrip(0x3D000) == 0);
  ASSERT(roundtrip(0x2B81E) == 0);

  /* Literal 4-byte encodings must also pass verify(). */
  ASSERT(ccunicode_verify("\xF0\x92\x95\x90", 4) == true);  /* U+12550 */
  ASSERT(ccunicode_verify("\xF0\x98\xB8\x80", 4) == true);  /* U+18E00 */
  ASSERT(ccunicode_verify("\xF0\xBD\x80\x80", 4) == true);  /* U+3D000 */
}

/* ── error handling ───────────────────────────────────────────────────── */

TEST(reject_null_str) {
  uint32_t cp;
  int n = ccunicode_to_codepoint(NULL, 4, &cp);
  ASSERT(n == 0);
}

TEST(reject_null_val) {
  int n = ccunicode_to_codepoint("A", 1, NULL);
  ASSERT(n == 0);
}

TEST(reject_zero_len) {
  uint32_t cp;
  int n = ccunicode_to_codepoint("A", 0, &cp);
  ASSERT(n == 0);
}

TEST(reject_encode_null_str) {
  int n;
  ASSERT(!ccunicode_from_codepoint(0x41, NULL, &n));
}

TEST(reject_encode_null_len) {
  char buf[8];
  ASSERT(!ccunicode_from_codepoint(0x41, buf, NULL));
}

TEST(reject_overlong_2byte) {
  /* 0xC0 0x80 would decode to U+0000 but is overlong */
  uint32_t cp;
  int n = ccunicode_to_codepoint("\xC0\x80", 2, &cp);
  ASSERT(n == 0);
}

TEST(reject_overlong_3byte) {
  /* 0xE0 0x80 0x80 → U+0000 overlong 3-byte */
  uint32_t cp;
  int n = ccunicode_to_codepoint("\xE0\x80\x80", 3, &cp);
  ASSERT(n == 0);
}

TEST(reject_overlong_4byte) {
  /* 0xF0 0x80 0x80 0x80 → U+0000 overlong 4-byte */
  uint32_t cp;
  int n = ccunicode_to_codepoint("\xF0\x80\x80\x80", 4, &cp);
  ASSERT(n == 0);
}

TEST(reject_surrogate_high) {
  /* U+D800 encoded as UTF-8: 0xED 0xA0 0x80 */
  uint32_t cp;
  int n = ccunicode_to_codepoint("\xED\xA0\x80", 3, &cp);
  ASSERT(n == 0);
}

TEST(reject_surrogate_low) {
  /* U+DFFF encoded as UTF-8: 0xED 0xBF 0xBF */
  uint32_t cp;
  int n = ccunicode_to_codepoint("\xED\xBF\xBF", 3, &cp);
  ASSERT(n == 0);
}

TEST(reject_encode_surrogate) {
  char buf[8];
  int n;
  ASSERT(!ccunicode_from_codepoint(0xD800, buf, &n));
  ASSERT(!ccunicode_from_codepoint(0xDFFF, buf, &n));
}

TEST(reject_encode_above_max) {
  char buf[8];
  int n;
  ASSERT(!ccunicode_from_codepoint(0x110000, buf, &n));
  ASSERT(!ccunicode_from_codepoint(0xFFFFFFFF, buf, &n));
}

TEST(reject_decode_above_max) {
  /* 0xF4 0x90 0x80 0x80 → U+110000 > U+10FFFF */
  uint32_t cp;
  int n = ccunicode_to_codepoint("\xF4\x90\x80\x80", 4, &cp);
  ASSERT(n == 0);
}

TEST(reject_invalid_first_byte) {
  uint32_t cp;
  /* 0xFF is not a valid lead byte */
  int n = ccunicode_to_codepoint("\xFF\x80\x80\x80", 4, &cp);
  ASSERT(n == 0);
  /* 0xF8 is out of range */
  n = ccunicode_to_codepoint("\xF8\x80\x80\x80", 4, &cp);
  ASSERT(n == 0);
}

TEST(reject_continuation_missing) {
  uint32_t cp;
  /* incomplete 2-byte sequence (missing second byte) */
  int n = ccunicode_to_codepoint("\xC2", 1, &cp);
  ASSERT(n == 0);
}

TEST(reject_bad_continuation) {
  uint32_t cp;
  /* continuation byte must start with 10xxxxxx; 0xC0 is 11000000 */
  int n = ccunicode_to_codepoint("\xC2\xC0", 2, &cp);
  ASSERT(n == 0);
}

/* ── multiple codepoints (successive decode) ──────────────────────────── */

TEST(decode_ascii_string) {
  const char *s = "Hello";
  uint32_t cp;
  int offset = 0;
  int len = (int)strlen(s);
  int n = ccunicode_to_codepoint(s + offset, len - offset, &cp);
  ASSERT(n == 1); ASSERT(cp == 'H'); offset += n;
  n = ccunicode_to_codepoint(s + offset, len - offset, &cp);
  ASSERT(n == 1); ASSERT(cp == 'e'); offset += n;
  n = ccunicode_to_codepoint(s + offset, len - offset, &cp);
  ASSERT(n == 1); ASSERT(cp == 'l'); offset += n;
  n = ccunicode_to_codepoint(s + offset, len - offset, &cp);
  ASSERT(n == 1); ASSERT(cp == 'l'); offset += n;
  n = ccunicode_to_codepoint(s + offset, len - offset, &cp);
  ASSERT(n == 1); ASSERT(cp == 'o');
}

TEST(decode_mixed_string) {
  /* "A中😀" = U+0041 + U+4E2D + U+1F600 */
  const unsigned char utf8[] = {
    0x41,                   /* 'A' */
    0xE4, 0xB8, 0xAD,       /* 中 */
    0xF0, 0x9F, 0x98, 0x80, /* 😀 */
    0x00
  };
  uint32_t cp;
  int offset = 0;
  int len = (int)strlen((const char *)utf8) + 1; /* include null terminator */
  int n;
  n = ccunicode_to_codepoint((const char *)utf8 + offset, len - offset, &cp);
  ASSERT(n == 1); ASSERT(cp == 0x41); offset += n;
  n = ccunicode_to_codepoint((const char *)utf8 + offset, len - offset, &cp);
  ASSERT(n == 3); ASSERT(cp == 0x4E2D); offset += n;
  n = ccunicode_to_codepoint((const char *)utf8 + offset, len - offset, &cp);
  ASSERT(n == 4); ASSERT(cp == 0x1F600);
}

/* ── Unicode White_Space ──────────────────────────────────────────────── */

/* The 25 White_Space code points of Unicode 18.0. */
static const uint32_t ws_cps[] = {
  0x0009, 0x000A, 0x000B, 0x000C, 0x000D,
  0x0020, 0x0085, 0x00A0, 0x1680,
  0x2000, 0x2001, 0x2002, 0x2003, 0x2004, 0x2005, 0x2006,
  0x2007, 0x2008, 0x2009, 0x200A,
  0x2028, 0x2029, 0x202F, 0x205F, 0x3000
};

TEST(isspace_whitespace_set) {
  size_t i;
  for (i = 0; i < sizeof(ws_cps) / sizeof(ws_cps[0]); i++)
    ASSERT(ccunicode_isspace(ws_cps[i]));
}

TEST(isspace_reject_near_misses) {
  static const uint32_t bad[] = {
    0x0000, 0x0008, 0x000E, 0x001F, 0x0021, 0x007F,
    0x0084, 0x0086, 0x009F, 0x00A1, 0x00FF,
    0x167F, 0x1681, 0x1FFF,
    0x200B, 0x2027, 0x202A, 0x202E, 0x2030, 0x205E, 0x2060, 0x206F,
    0x2FFF, 0x3001,
    0xD800, 0xDFFF, 0x10FFFF, 0x110000
  };
  size_t i;
  for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
    ASSERT(!ccunicode_isspace(bad[i]));
}

TEST(isspace_ascii_exhaustive) {
  uint32_t cp;
  for (cp = 0; cp < 0x80; cp++) {
    bool expect = (cp >= 0x09 && cp <= 0x0D) || cp == 0x20;
    ASSERT(ccunicode_isspace(cp) == expect);
  }
}

TEST(isspace_utf8) {
  /* ASCII space, tab, NEL (C2 85), NBSP (C2 A0), ideographic space (E3 80 80) */
  ASSERT(ccunicode_isspace_utf8(" ", 1) == 1);
  ASSERT(ccunicode_isspace_utf8("\t", 1) == 1);
  ASSERT(ccunicode_isspace_utf8("\xC2\x85", 2) == 2);
  ASSERT(ccunicode_isspace_utf8("\xC2\xA0", 2) == 2);
  ASSERT(ccunicode_isspace_utf8("\xE3\x80\x80", 3) == 3);

  /* Non-space characters and invalid input return 0. */
  ASSERT(ccunicode_isspace_utf8("A", 1) == 0);
  ASSERT(ccunicode_isspace_utf8("\xE4\xB8\xAD", 3) == 0);  /* U+4E2D */
  ASSERT(ccunicode_isspace_utf8("\xE3\x80", 2) == 0);      /* truncated */
  ASSERT(ccunicode_isspace_utf8(NULL, 1) == 0);
  ASSERT(ccunicode_isspace_utf8(" ", 0) == 0);
}

/* ── Unicode character predicates ─────────────────────────────────────── */

TEST(is_newline) {
  static const uint32_t nl[] = { 0x0A, 0x0B, 0x0C, 0x0D, 0x85, 0x2028, 0x2029 };
  size_t i;
  for (i = 0; i < sizeof(nl) / sizeof(nl[0]); i++)
    ASSERT(ccunicode_is_newline(nl[i]));
  ASSERT(!ccunicode_is_newline(0x09));
  ASSERT(!ccunicode_is_newline(0x20));
  ASSERT(!ccunicode_is_newline(0x0E));
  ASSERT(!ccunicode_is_newline(0x2027));
  ASSERT(!ccunicode_is_newline(0x202A));
  ASSERT(!ccunicode_is_newline(0x110000));
}

TEST(is_blank) {
  static const uint32_t blank[] = {
    0x09, 0x20, 0xA0, 0x1680,
    0x2000, 0x2001, 0x2002, 0x2003, 0x2004, 0x2005, 0x2006,
    0x2007, 0x2008, 0x2009, 0x200A,
    0x202F, 0x205F, 0x3000
  };
  size_t i;
  for (i = 0; i < sizeof(blank) / sizeof(blank[0]); i++)
    ASSERT(ccunicode_is_blank(blank[i]));
  ASSERT(!ccunicode_is_blank(0x0A));
  ASSERT(!ccunicode_is_blank(0x0B));
  ASSERT(!ccunicode_is_blank(0x0C));
  ASSERT(!ccunicode_is_blank(0x0D));
  ASSERT(!ccunicode_is_blank(0x85));
  ASSERT(!ccunicode_is_blank(0x2028));
  ASSERT(!ccunicode_is_blank(0x2029));
  ASSERT(!ccunicode_is_blank(0x200B));
  ASSERT(!ccunicode_is_blank(0x110000));
}

TEST(is_control) {
  ASSERT(ccunicode_is_control(0x00));
  ASSERT(ccunicode_is_control(0x1F));
  ASSERT(ccunicode_is_control(0x7F));
  ASSERT(ccunicode_is_control(0x80));
  ASSERT(ccunicode_is_control(0x9F));
  ASSERT(!ccunicode_is_control(0x20));
  ASSERT(!ccunicode_is_control(0x7E));
  ASSERT(!ccunicode_is_control(0xA0));
  ASSERT(!ccunicode_is_control(0x2028));
  ASSERT(!ccunicode_is_control(0x110000));
}

TEST(is_ascii_surrogate_scalar) {
  ASSERT(ccunicode_is_ascii(0x00));
  ASSERT(ccunicode_is_ascii(0x7F));
  ASSERT(!ccunicode_is_ascii(0x80));
  ASSERT(!ccunicode_is_ascii(0x110000));

  ASSERT(ccunicode_is_surrogate(0xD800));
  ASSERT(ccunicode_is_surrogate(0xDFFF));
  ASSERT(!ccunicode_is_surrogate(0xD7FF));
  ASSERT(!ccunicode_is_surrogate(0xE000));
  ASSERT(!ccunicode_is_surrogate(0x110000));

  ASSERT(ccunicode_is_scalar(0x00));
  ASSERT(ccunicode_is_scalar(0xD7FF));
  ASSERT(ccunicode_is_scalar(0xE000));
  ASSERT(ccunicode_is_scalar(0x10FFFF));
  ASSERT(!ccunicode_is_scalar(0xD800));
  ASSERT(!ccunicode_is_scalar(0xDFFF));
  ASSERT(!ccunicode_is_scalar(0x110000));
}

TEST(is_zero_width_bom) {
  ASSERT(ccunicode_is_zero_width(0x200B));
  ASSERT(ccunicode_is_zero_width(0x200C));
  ASSERT(ccunicode_is_zero_width(0x200D));
  ASSERT(ccunicode_is_zero_width(0x2060));
  ASSERT(ccunicode_is_zero_width(0x180E));
  ASSERT(ccunicode_is_zero_width(0xFEFF));
  ASSERT(!ccunicode_is_zero_width(0x00AD));   /* soft hyphen is Cf, not zero-width */
  ASSERT(!ccunicode_is_zero_width(0x200A));
  ASSERT(!ccunicode_is_zero_width(0x200E));
  ASSERT(!ccunicode_is_zero_width(0x2061));
  ASSERT(!ccunicode_is_zero_width(0x110000));

  ASSERT(ccunicode_is_bom(0xFEFF));
  ASSERT(!ccunicode_is_bom(0x200B));
}

/* ── string-level helpers ─────────────────────────────────────────────── */

TEST(is_ascii_utf8) {
  ASSERT(ccunicode_is_ascii_utf8("hello", 5));
  ASSERT(ccunicode_is_ascii_utf8("", 0));
  ASSERT(ccunicode_is_ascii_utf8(NULL, 0));
  ASSERT(!ccunicode_is_ascii_utf8(NULL, 1));
  ASSERT(!ccunicode_is_ascii_utf8("\xE4\xB8\xAD", 3));
  ASSERT(!ccunicode_is_ascii_utf8("\x80", 1));
  /* crosses the 8-byte word-scan boundary */
  ASSERT(ccunicode_is_ascii_utf8("12345678", 8));
  ASSERT(ccunicode_is_ascii_utf8("1234567890123456", 16));
  ASSERT(!ccunicode_is_ascii_utf8("12345678\x80", 9));
  ASSERT(!ccunicode_is_ascii_utf8("123456789012345\xE4", 17));
}

TEST(count_codepoints) {
  ASSERT(ccunicode_count("hello", 5) == 5);
  ASSERT(ccunicode_count("", 0) == 0);
  ASSERT(ccunicode_count(NULL, 0) == 0);
  ASSERT(ccunicode_count(NULL, 1) == -1);
  ASSERT(ccunicode_count("\xE4\xB8\xAD", 3) == 1);
  ASSERT(ccunicode_count("A\xE4\xB8\xAD\xF0\x9F\x98\x80", 8) == 3);
  ASSERT(ccunicode_count("\xE3\x80", 2) == -1);
  ASSERT(ccunicode_count("\x80", 1) == -1);
}

TEST(is_all_space) {
  ASSERT(ccunicode_is_all_space("", 0));
  ASSERT(ccunicode_is_all_space(" \t\r\n", 4));
  ASSERT(ccunicode_is_all_space("\xC2\xA0", 2));      /* NBSP */
  ASSERT(ccunicode_is_all_space("\xE3\x80\x80", 3));  /* U+3000 */
  ASSERT(!ccunicode_is_all_space(" a", 2));
  ASSERT(!ccunicode_is_all_space("\xE4\xB8\xAD", 3));
  ASSERT(!ccunicode_is_all_space(NULL, 1));
  ASSERT(!ccunicode_is_all_space("\xE3\x80", 2));
}

TEST(seq_len) {
  ASSERT(ccunicode_seq_len(0x00) == 1);
  ASSERT(ccunicode_seq_len(0x7F) == 1);
  ASSERT(ccunicode_seq_len(0x80) == 0);
  ASSERT(ccunicode_seq_len(0xBF) == 0);
  ASSERT(ccunicode_seq_len(0xC0) == 0);
  ASSERT(ccunicode_seq_len(0xC2) == 2);
  ASSERT(ccunicode_seq_len(0xDF) == 2);
  ASSERT(ccunicode_seq_len(0xE0) == 3);
  ASSERT(ccunicode_seq_len(0xEF) == 3);
  ASSERT(ccunicode_seq_len(0xF0) == 4);
  ASSERT(ccunicode_seq_len(0xF4) == 4);
  ASSERT(ccunicode_seq_len(0xF5) == 0);
  ASSERT(ccunicode_seq_len(0xFF) == 0);
}

/* ── main ─────────────────────────────────────────────────────────────── */

int main(void) {
  printf("=== test_ccunicode ===\n");

  RUN(ascii_null);
  RUN(ascii_basic);
  RUN(ascii_delim);

  RUN(two_byte_min);
  RUN(two_byte_max);
  RUN(three_byte_min);
  RUN(three_byte_max);
  RUN(four_byte_min);
  RUN(four_byte_max);

  RUN(encode_ascii);
  RUN(encode_two_byte);
  RUN(encode_three_byte);
  RUN(encode_four_byte);
  RUN(encode_emoji);

  RUN(roundtrip_boundaries);
  RUN(roundtrip_cjk);
  RUN(roundtrip_musical);
  RUN(roundtrip_unicode_18_blocks);

  RUN(reject_null_str);
  RUN(reject_null_val);
  RUN(reject_zero_len);
  RUN(reject_encode_null_str);
  RUN(reject_encode_null_len);
  RUN(reject_overlong_2byte);
  RUN(reject_overlong_3byte);
  RUN(reject_overlong_4byte);
  RUN(reject_surrogate_high);
  RUN(reject_surrogate_low);
  RUN(reject_encode_surrogate);
  RUN(reject_encode_above_max);
  RUN(reject_decode_above_max);
  RUN(reject_invalid_first_byte);
  RUN(reject_continuation_missing);
  RUN(reject_bad_continuation);

  RUN(decode_ascii_string);
  RUN(decode_mixed_string);

  RUN(isspace_whitespace_set);
  RUN(isspace_reject_near_misses);
  RUN(isspace_ascii_exhaustive);
  RUN(isspace_utf8);

  RUN(is_newline);
  RUN(is_blank);
  RUN(is_control);
  RUN(is_ascii_surrogate_scalar);
  RUN(is_zero_width_bom);

  RUN(is_ascii_utf8);
  RUN(count_codepoints);
  RUN(is_all_space);
  RUN(seq_len);

  printf("\n%d passed, %d failed\n", passed, failed);
  return failed > 0 ? 1 : 0;
}
