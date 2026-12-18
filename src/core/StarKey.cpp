// BlindCraft - StarCraft's CD-key files
// SPDX-License-Identifier: MIT
#include "StarKey.h"

#include <array>
#include <cctype>
#include <cstring>

namespace bc::starkey {
namespace {

using State = std::array<uint32_t, 5>;
constexpr State kShaInit = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u};

// Blizzard's rotate shifts the low part in arithmetically, so set high bits
// leak in. StarCraft's hash depends on it.
uint32_t rolBz(uint32_t x, int n) {
  const uint32_t high = (x & 0x80000000u) ? ~(0xFFFFFFFFu >> (32 - n)) : 0u;
  return (x << n) | high | (x >> (32 - n));
}

uint32_t le32(const uint8_t* p) {
  return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

// StarCraft's hash step: SHA-0's shape, little-endian words, rolBz.
State shaTransform(const State& s, const uint8_t* block) {
  uint32_t w[80];
  for (int t = 0; t < 16; ++t) w[t] = le32(block + 4 * t);
  for (int t = 16; t < 80; ++t) w[t] = w[t - 3] ^ w[t - 8] ^ w[t - 14] ^ w[t - 16];
  uint32_t a = s[0], b = s[1], c = s[2], d = s[3], e = s[4];
  for (int t = 0; t < 80; ++t) {
    uint32_t f, k;
    if (t < 20) {
      f = (b & c) | (~b & d);
      k = 0x5A827999u;
    } else if (t < 40) {
      f = b ^ c ^ d;
      k = 0x6ED9EBA1u;
    } else if (t < 60) {
      f = (b & c) | (b & d) | (c & d);
      k = 0x8F1BBCDCu;
    } else {
      f = b ^ c ^ d;
      k = 0xCA62C1D6u;
    }
    const uint32_t tmp = rolBz(a, 5) + f + e + w[t] + k;
    e = d;
    d = c;
    c = rolBz(b, 30);
    b = a;
    a = tmp;
  }
  return {s[0] + a, s[1] + b, s[2] + c, s[3] + d, s[4] + e};
}

void stateBytes(const State& s, uint8_t out[20]) {
  for (int i = 0; i < 5; ++i)
    for (int j = 0; j < 4; ++j) out[4 * i + j] = uint8_t(s[i] >> (8 * j));
}

struct Rand {  // MSVC rand()
  uint32_t seed;
  int next() {
    seed = seed * 0x343FDu + 0x269EC3u;
    return int((seed >> 16) & 0x7FFF);
  }
};

// IDEA, standard algorithm; StarCraft reads key and block words little-endian.
uint16_t mul(uint32_t a, uint32_t b) {
  if (!a) a = 0x10000;
  if (!b) b = 0x10000;
  return uint16_t((uint64_t(a) * b) % 0x10001u);
}
uint16_t inv(uint16_t x) {
  if (x <= 1) return x;
  uint64_t result = 1, base = x, e = 0x10001 - 2;
  while (e) {
    if (e & 1) result = result * base % 0x10001;
    base = base * base % 0x10001;
    e >>= 1;
  }
  return uint16_t(result);
}
using Keys = std::array<uint16_t, 52>;
Keys encKeys(const uint8_t key[16]) {
  uint16_t w[8];
  for (int i = 0; i < 8; ++i) w[i] = uint16_t(key[2 * i] | key[2 * i + 1] << 8);
  // 128-bit key as two 64-bit halves, rotated left 25 bits per round of 8.
  uint64_t hi = 0, lo = 0;
  for (int i = 0; i < 4; ++i) hi = (hi << 16) | w[i];
  for (int i = 4; i < 8; ++i) lo = (lo << 16) | w[i];
  Keys z{};
  int n = 0;
  while (n < 52) {
    for (int i = 0; i < 8 && n < 52; ++i) {
      const uint64_t part = i < 4 ? hi : lo;
      z[n++] = uint16_t(part >> (48 - 16 * (i % 4)));
    }
    const uint64_t nhi = (hi << 25) | (lo >> 39), nlo = (lo << 25) | (hi >> 39);
    hi = nhi;
    lo = nlo;
  }
  return z;
}
Keys decKeys(const Keys& z) {
  Keys d{};
  int n = 0;
  auto put4 = [&](int b, bool swap) {
    d[n++] = inv(z[b]);
    d[n++] = uint16_t(-z[b + (swap ? 2 : 1)]);
    d[n++] = uint16_t(-z[b + (swap ? 1 : 2)]);
    d[n++] = inv(z[b + 3]);
  };
  put4(48, false);
  d[n++] = z[46];
  d[n++] = z[47];
  for (int r = 1; r < 8; ++r) {
    const int b = 48 - 6 * r;
    put4(b, true);
    d[n++] = z[b - 2];
    d[n++] = z[b - 1];
  }
  put4(0, false);
  return d;
}
void ideaBlock(uint8_t* p, const Keys& k) {
  uint16_t x1 = uint16_t(p[0] | p[1] << 8), x2 = uint16_t(p[2] | p[3] << 8);
  uint16_t x3 = uint16_t(p[4] | p[5] << 8), x4 = uint16_t(p[6] | p[7] << 8);
  for (int r = 0; r < 8; ++r) {
    const uint16_t* s = &k[6 * r];
    x1 = mul(x1, s[0]);
    x2 = uint16_t(x2 + s[1]);
    x3 = uint16_t(x3 + s[2]);
    x4 = mul(x4, s[3]);
    uint16_t t0 = mul(x1 ^ x3, s[4]);
    const uint16_t t1 = mul(uint16_t(uint16_t(x2 ^ x4) + t0), s[5]);
    t0 = uint16_t(t0 + t1);
    x1 ^= t1;
    x4 ^= t0;
    t0 ^= x2;
    x2 = x3 ^ t1;
    x3 = t0;
  }
  const uint16_t o[4] = {mul(x1, k[48]), uint16_t(x3 + k[49]), uint16_t(x2 + k[50]), mul(x4, k[51])};
  for (int i = 0; i < 4; ++i) {
    p[2 * i] = uint8_t(o[i]);
    p[2 * i + 1] = uint8_t(o[i] >> 8);
  }
}

// StarCraft's setup for one key (fcn 0x4816b0).
struct Ctx {
  Keys enc, dec;
  State start;
  explicit Ctx(const std::string& keyIn) {
    std::string key = keyIn.substr(0, std::strlen(keyIn.c_str()));
    if (key.empty()) key.assign(1, '\0');
    Rand r{0x4FA7};
    uint8_t pad[0x70];
    for (auto& b : pad) b = uint8_t(r.next());
    uint8_t buf[64];
    for (int i = 0; i < 64; ++i) buf[i] = uint8_t(key[i % key.size()]);
    uint8_t d[20];
    stateBytes(shaTransform(kShaInit, buf), d);
    for (int i = 0; i < 0x70; ++i) pad[i] ^= d[i % 20];
    enc = encKeys(pad);
    dec = decKeys(enc);
    start = shaTransform(kShaInit, pad + 48);
  }
};

}  // namespace

Bytes encrypt(const std::string& key, const std::string& plain) {
  const Ctx ctx(key);
  const size_t blocks = plain.empty() ? 1 : (plain.size() + 63) / 64;
  const size_t used = plain.size() - 64 * (blocks - 1);
  Bytes out(64 * blocks + 8, 0);
  State st = ctx.start;
  for (size_t j = 0; j < blocks; ++j) {
    uint8_t p[64] = {}, ks[20];
    const size_t from = 64 * j;
    if (from < plain.size()) std::memcpy(p, plain.data() + from, std::min<size_t>(64, plain.size() - from));
    stateBytes(st, ks);
    uint8_t* c = &out[from];
    for (int k = 0; k < 64; ++k) c[k] = uint8_t(p[k] + ks[(63 - k) % 20]);
    if (j % 8 == 0)
      for (int i = 0; i < 64; i += 8) ideaBlock(c + i, ctx.enc);
    if (j % 16 == 0) st = shaTransform(st, p);
  }
  uint8_t* t = &out[64 * blocks];
  for (int i = 0; i < 4; ++i) t[i] = uint8_t(st[0] >> (8 * i));
  t[4] = 0;
  t[5] = uint8_t(used);
  return out;
}

std::optional<std::string> decrypt(const std::string& key, const Bytes& data) {
  if (data.size() <= 8 || (data.size() - 8) % 64) return std::nullopt;
  const Ctx ctx(key);
  const size_t n = data.size() - 8;
  std::string out(n, '\0');
  State st = ctx.start;
  for (size_t j = 0; j < n / 64; ++j) {
    uint8_t c[64], ks[20];
    std::memcpy(c, &data[64 * j], 64);
    if (j % 8 == 0)
      for (int i = 0; i < 64; i += 8) ideaBlock(c + i, ctx.dec);
    stateBytes(st, ks);
    uint8_t p[64];
    for (int k = 0; k < 64; ++k) p[k] = uint8_t(c[k] - ks[(63 - k) % 20]);
    if (j % 16 == 0) st = shaTransform(st, p);
    std::memcpy(&out[64 * j], p, 64);
  }
  const uint8_t* t = &data[n];
  if (t[4] != 0 || le32(t) != st[0] || t[5] == 0 || t[5] > 64) return std::nullopt;
  out.resize(n + t[5] - 64);
  return out;
}

std::string fileKey() {
  Rand r{0x150B};
  std::string k;
  while (k.size() < 19) {
    const char c = char(r.next() & 0xFF);
    if (c) k.push_back(c);
  }
  return k;
}

Bytes makeGid(const std::string& cdKey) { return encrypt(fileKey(), cdKey); }
Bytes makeClh(const std::string& owner) { return encrypt(fileKey(), owner); }
Bytes makeCcd(const std::string& cdKey) { return encrypt(cdKey, "sgubon"); }

std::optional<std::string> readGid(const Bytes& gid) {
  auto key = decrypt(fileKey(), gid);
  if (!key || key->empty() || key->find('\0') != std::string::npos) return std::nullopt;
  return key;
}

bool ccdMatches(const Bytes& gid, const Bytes& ccd) {
  const auto key = readGid(gid);
  if (!key) return false;
  const auto mark = decrypt(*key, ccd);
  return mark && *mark == "sgubon";
}

std::string normalizeCdKey(const std::string& typed) {
  std::string k;
  for (char c : typed) {
    if (c == '-' || c == ' ') continue;
    if (!std::isalnum(static_cast<unsigned char>(c))) return {};
    k.push_back(char(std::toupper(static_cast<unsigned char>(c))));
  }
  if (k.size() == 13) {
    for (char c : k)
      if (!std::isdigit(static_cast<unsigned char>(c))) return {};
    return k;
  }
  return k.size() == 26 ? k : std::string();
}

bool cdKeyChecksumOk(const std::string& k) {
  if (k.size() != 13) return true;
  uint32_t x = 3;
  for (int i = 0; i < 12; ++i) x += (2 * x) ^ uint32_t(k[i] - '0');
  return x % 10 == uint32_t(k[12] - '0');
}

}  // namespace bc::starkey
