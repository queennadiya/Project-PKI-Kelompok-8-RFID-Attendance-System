// Compact ASCON-128 AEAD (original v1.2 spec). Header-only, no dependencies.
// Layout of encrypt() output: ciphertext || 16-byte tag.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace ascon128 {

static inline uint64_t rotr(uint64_t x, int n) { return (x >> n) | (x << (64 - n)); }
static inline uint64_t ld(const uint8_t *p) { uint64_t v = 0; for (int i = 0; i < 8; i++) v = (v << 8) | p[i]; return v; }
static inline void st(uint8_t *p, uint64_t v) { for (int i = 7; i >= 0; i--) { p[i] = (uint8_t)v; v >>= 8; } }

static void perm(uint64_t S[5], int rounds) {
  for (int r = 12 - rounds; r < 12; r++) {
    S[2] ^= (uint64_t)(0xF0 - r * 0x10 + r);
    S[0] ^= S[4]; S[4] ^= S[3]; S[2] ^= S[1];
    uint64_t T[5];
    for (int i = 0; i < 5; i++) T[i] = (~S[i]) & S[(i + 1) % 5];
    for (int i = 0; i < 5; i++) S[i] ^= T[(i + 1) % 5];
    S[1] ^= S[0]; S[0] ^= S[4]; S[3] ^= S[2]; S[2] = ~S[2];
    S[0] ^= rotr(S[0], 19) ^ rotr(S[0], 28);
    S[1] ^= rotr(S[1], 61) ^ rotr(S[1], 39);
    S[2] ^= rotr(S[2], 1)  ^ rotr(S[2], 6);
    S[3] ^= rotr(S[3], 10) ^ rotr(S[3], 17);
    S[4] ^= rotr(S[4], 7)  ^ rotr(S[4], 41);
  }
}

static void init(uint64_t S[5], const uint8_t *key, const uint8_t *nonce, const uint8_t *ad, size_t adlen) {
  S[0] = 0x80400C0600000000ULL;
  S[1] = ld(key); S[2] = ld(key + 8); S[3] = ld(nonce); S[4] = ld(nonce + 8);
  perm(S, 12);
  S[3] ^= ld(key); S[4] ^= ld(key + 8);
  if (adlen > 0) {
    size_t full = adlen - (adlen % 8);
    for (size_t i = 0; i < full; i += 8) { S[0] ^= ld(ad + i); perm(S, 6); }
    uint8_t blk[8] = {0};
    size_t rem = adlen - full;
    memcpy(blk, ad + full, rem);
    blk[rem] = 0x80;
    S[0] ^= ld(blk);
    perm(S, 6);
  }
  S[4] ^= 1;
}

static void finish(uint64_t S[5], const uint8_t *key, uint8_t tag[16]) {
  S[1] ^= ld(key); S[2] ^= ld(key + 8);
  perm(S, 12);
  S[3] ^= ld(key); S[4] ^= ld(key + 8);
  st(tag, S[3]); st(tag + 8, S[4]);
}

// out needs len + 16 bytes. Returns len + 16.
static size_t encrypt(const uint8_t key[16], const uint8_t nonce[16],
                      const uint8_t *ad, size_t adlen,
                      const uint8_t *pt, size_t len, uint8_t *out) {
  uint64_t S[5];
  init(S, key, nonce, ad, adlen);
  size_t full = len - (len % 8);
  for (size_t i = 0; i < full; i += 8) {
    S[0] ^= ld(pt + i);
    st(out + i, S[0]);
    perm(S, 6);
  }
  uint8_t blk[8] = {0}, ks[8];
  size_t rem = len - full;
  memcpy(blk, pt + full, rem);
  blk[rem] = 0x80;
  S[0] ^= ld(blk);
  st(ks, S[0]);
  memcpy(out + full, ks, rem);
  finish(S, key, out + len);
  return len + 16;
}

// out needs inlen - 16 bytes (must not overlap in). Returns plaintext length, or -1 if the tag is wrong.
static int decrypt(const uint8_t key[16], const uint8_t nonce[16],
                   const uint8_t *ad, size_t adlen,
                   const uint8_t *in, size_t inlen, uint8_t *out) {
  if (inlen < 16) return -1;
  size_t len = inlen - 16;
  uint64_t S[5];
  init(S, key, nonce, ad, adlen);
  size_t full = len - (len % 8);
  for (size_t i = 0; i < full; i += 8) {
    uint64_t c = ld(in + i);
    st(out + i, S[0] ^ c);
    S[0] = c;
    perm(S, 6);
  }
  uint8_t ks[8], blk[8] = {0};
  size_t rem = len - full;
  st(ks, S[0]);
  for (size_t i = 0; i < rem; i++) { out[full + i] = in[full + i] ^ ks[i]; blk[i] = out[full + i]; }
  blk[rem] = 0x80;
  S[0] ^= ld(blk);
  uint8_t tag[16];
  finish(S, key, tag);
  uint8_t diff = 0;                       // constant-time compare
  for (int i = 0; i < 16; i++) diff |= tag[i] ^ in[len + i];
  return diff == 0 ? (int)len : -1;
}

}  // namespace ascon128
