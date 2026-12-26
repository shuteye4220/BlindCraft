// BlindCraft - unit tests for the portable core. Runs on any OS:
//   cmake -S . -B build-tests -DBLINDCRAFT_TESTS_ONLY=ON && cmake --build build-tests
//   ctest --test-dir build-tests
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "core/ChkInfo.h"
#include "core/CmdLine.h"
#include "core/Config.h"
#include "core/Direction.h"
#include "core/EventBatcher.h"
#include "core/Crc32.h"
#include "core/StarKey.h"
#include "core/Journal.h"
#include "core/KeyCombo.h"
#include "core/KeyMap.h"
#include "core/MapOverview.h"
#include "core/MoveSound.h"
#include "core/Plural.h"
#include "core/UnitSounds.h"
#include "core/Wav.h"
#include "core/IniFile.h"
#include "core/IsoImage.h"
#include "core/Lang.h"
#include "core/Names.h"
#include "core/Sonify.h"
#include "core/Text.h"

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond)                                                     \
  do {                                                                  \
    ++g_checks;                                                         \
    if (!(cond)) {                                                      \
      ++g_failures;                                                     \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);       \
    }                                                                   \
  } while (0)

#define CHECK_EQ(a, b)                                                  \
  do {                                                                  \
    ++g_checks;                                                         \
    auto va = (a);                                                      \
    auto vb = (b);                                                      \
    if (!(va == vb)) {                                                  \
      ++g_failures;                                                     \
      std::printf("FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b); \
    }                                                                   \
  } while (0)

using namespace bc;

static void testText() {
  CHECK_EQ(formatTemplate("Minerals: {0}, gas: {1}", {"50", "0"}), std::string("Minerals: 50, gas: 0"));
  CHECK_EQ(formatTemplate("{1} then {0}", {"a", "b"}), std::string("b then a"));
  CHECK_EQ(formatTemplate("missing {3}", {"a"}), std::string("missing {3}"));
  CHECK_EQ(formatTemplate("brace {{0}", {"a"}), std::string("brace {0}"));
  CHECK_EQ(formatTemplate("{", {}), std::string("{"));
  CHECK_EQ(formatTemplate("{12345}", {"a"}), std::string("{12345}"));
  CHECK_EQ(arg(5), std::string("5"));
  CHECK_EQ(arg(static_cast<size_t>(7)), std::string("7"));

  const std::string zh = "\xE6\x98\x9F\xE9\x99\x85";  // 星际
  CHECK(utf16ToUtf8(utf8ToUtf16(zh)) == zh);
  const std::string emoji = "\xF0\x9F\x98\x80";        // U+1F600
  CHECK_EQ(utf8ToUtf16(emoji).size(), static_cast<size_t>(2));
  CHECK(utf16ToUtf8(utf8ToUtf16(emoji)) == emoji);
  CHECK_EQ(utf8ToUtf16("\xC0\xAF"), std::u16string(u"\uFFFD"));  // overlong '/'
  CHECK_EQ(utf8ToUtf16("\xE2\x82"), std::u16string(u"\uFFFD\uFFFD"));  // truncated

  CHECK_EQ(sanitizeForSpeech("a\tb\r\n\x07  c  "), std::string("a b c"));
  CHECK_EQ(sanitizeForSpeech(std::string(1000, 'x'), 10).size(), static_cast<size_t>(10));
  // Cutting must not leave half a UTF-8 character.
  std::string cut = sanitizeForSpeech("ab" + zh, 4);
  CHECK_EQ(cut, std::string("ab"));
  CHECK_EQ(trim("  x y \r\n"), std::string("x y"));
}

static void testLang() {
  LangTable en;
  CHECK_EQ(en.parse("\xEF\xBB\xBF# comment\r\nLANGUAGE_NAME=English\r\nHELLO=Hello {0}\n"
                    "MULTI=a\\nb\n=bad\nnoequals\n  SPACED = value  \n"),
           static_cast<size_t>(4));
  CHECK_EQ(en.name, std::string("English"));
  CHECK(en.has("SPACED"));
  CHECK_EQ(*en.find("MULTI"), std::string("a\nb"));

  LangTable fr;
  fr.parse("LANGUAGE_NAME=Francais\nHELLO=Bonjour {0}\n");
  Translator t;
  t.setFallback(en);
  t.setPrimary(fr);
  CHECK_EQ(t.tr("HELLO", {"Jim"}), std::string("Bonjour Jim"));
  CHECK_EQ(t.tr("SPACED"), std::string("value"));  // falls back, recorded
  CHECK(t.missing().count("SPACED") == 1);
  CHECK_EQ(t.tr("NOT_THERE", {"1"}), std::string("NOT THERE, 1"));
  CHECK_EQ(t.trOr("unit.Terran_Marine", "Marine"), std::string("Marine"));
  CHECK(t.missing().count("unit.Terran_Marine") == 0);
  const std::string report = t.missingReport();
  CHECK(report.find("MULTI=a\\nb") != std::string::npos);
  CHECK(report.find("HELLO=") == std::string::npos);
}

static void testConfig() {
  Config c;
  c.parse("[section]\nSpeech = nvda\nvolume=0.5\nbad\ncursor_sounds = off\ncount=99999\nneg=-5\n");
  CHECK_EQ(c.getString("speech"), std::string("nvda"));
  CHECK(!c.getBool("cursor_sounds", true));
  CHECK(c.getBool("missing", true));
  CHECK_EQ(c.getInt("count", 1, 0, 100), 100);
  CHECK_EQ(c.getInt("neg", 1, 0, 100), 0);
  CHECK_EQ(c.getInt("speech", 7, 0, 100), 7);
  CHECK(std::fabs(c.getFloat("volume", 1.0f, 0.0f, 1.0f) - 0.5f) < 1e-6f);
  c.set("Language", "fr\nbad=1");
  CHECK_EQ(c.getString("language"), std::string("fr bad=1"));
  Config d;
  d.parse(c.serialize());
  CHECK_EQ(d.getString("language"), std::string("fr bad=1"));
  CHECK_EQ(d.getString("speech"), std::string("nvda"));
}

static void testDirection() {
  CHECK(bearing(10, 10, 10, 0).dir == Compass::N);
  CHECK(bearing(10, 10, 20, 0).dir == Compass::NE);
  CHECK(bearing(10, 10, 20, 10).dir == Compass::E);
  CHECK(bearing(10, 10, 10, 20).dir == Compass::S);
  CHECK(bearing(10, 10, 0, 20).dir == Compass::SW);
  CHECK(bearing(10, 10, 0, 10).dir == Compass::W);
  CHECK(bearing(10, 10, 0, 0).dir == Compass::NW);
  CHECK(bearing(10, 10, 11, 10).dir == Compass::Here);
  CHECK_EQ(bearing(0, 0, 3, 4).distance, 5);
  CHECK(std::string(compassKey(Compass::SE)) == "DIR_SE");
  CHECK(panFor(50, 0, 25) == -1.0f);
  CHECK(panFor(50, 50, 25) == 0.0f);
  CHECK(mapArea(0, 0, 128, 128) == Compass::NW);
  CHECK(mapArea(64, 64, 128, 128) == Compass::Here);
  CHECK(mapArea(127, 127, 128, 128) == Compass::SE);
}

static void testNames() {
  CHECK_EQ(prettyTypeName("Terran_Siege_Tank_Tank_Mode"), std::string("Siege Tank Tank Mode"));
  CHECK_EQ(prettyTypeName("Zerg_Larva"), std::string("Larva"));
  CHECK_EQ(prettyTypeName("Resource_Mineral_Field"), std::string("Mineral Field"));
  CHECK_EQ(prettyTypeName("Hero_Jim_Raynor_Marine"), std::string("Jim Raynor Marine (hero)"));
  CHECK_EQ(prettyTypeName("Stim_Packs"), std::string("Stim Packs"));
}

static void testBatcher() {
  EventBatcher b(1000);
  b.add(0, "ready", "Marine");
  b.add(100, "ready", "Marine");
  b.add(200, "ready", "Medic", 5, 6);
  b.add(500, "lost", "SCV");
  CHECK(b.take(900).empty());
  auto out = b.take(1000);
  CHECK_EQ(out.size(), static_cast<size_t>(1));
  CHECK_EQ(out[0].category, std::string("ready"));
  CHECK_EQ(out[0].total(), 3);
  CHECK_EQ(out[0].items[0].count, 2);
  CHECK(out[0].hasLocation && out[0].x == 5);
  out = b.takeAll();
  CHECK_EQ(out.size(), static_cast<size_t>(1));
  CHECK(b.empty());
  for (int i = 0; i < 40; ++i) b.add(0, "spotted", "type" + std::to_string(i));
  out = b.take(5000);
  CHECK_EQ(out[0].total(), 40);
  CHECK_EQ(out[0].items.back().name, std::string("*"));

  Cooldown cd(10000);
  CHECK(cd.allow(0, "a"));
  CHECK(!cd.allow(5000, "a"));
  CHECK(cd.allow(5000, "b"));
  CHECK(cd.allow(10000, "a"));
}

static void testCmdLine() {
  CHECK(quoteArg(u"hello") == u"\"hello\"");
  CHECK(quoteArg(u"say \"hi\"") == u"\"say \\\"hi\\\"\"");
  CHECK(quoteArg(u"C:\\path\\") == u"\"C:\\path\\\\\"");
  CHECK(quoteArg(u"a\\\"b") == u"\"a\\\\\\\"b\"");
  CHECK(quoteArg(u"line\nbreak") == u"\"line break\"");
  CHECK(quoteArg(u"") == u"\"\"");
  CHECK(buildCommandLine({u"spd-say", u"--", u"-rf"}) == u"\"spd-say\" \"--\" \"-rf\"");
}

static void testSonify() {
  CHECK(std::fabs(midiToHz(69) - 440.0) < 1e-9);
  CHECK_EQ(rowToMidi(0, 128), 72);
  CHECK_EQ(rowToMidi(127, 128), 48);
  CHECK_EQ(rowToMidi(-5, 128), 72);
  CHECK_EQ(rowToMidi(500, 128), 48);
  CHECK(rowToHz(0, 128) > rowToHz(64, 128));
}

#ifndef BLINDCRAFT_TEST_DATA
#define BLINDCRAFT_TEST_DATA "tests/data"
#endif

static std::vector<char> readAll(const std::filesystem::path& p) {
  std::ifstream f(p, std::ios::binary);
  return std::vector<char>(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

static void checkIso(const std::string& path, const char* what) {
  namespace fs = std::filesystem;
  IsoImage iso;
  CHECK(iso.open(path));
  if (!iso.isOpen()) {
    std::printf("  (%s image did not open)\n", what);
    return;
  }
  CHECK_EQ(iso.label(), std::string("BROODWAR"));
  CHECK(iso.joliet());
  IsoImage::Entry e;
  CHECK(iso.find("install.exe", e));
  CHECK_EQ(e.size, 300000u);
  CHECK(iso.find("BW.ICO", e));
  CHECK(iso.find("maps\\(2)Lost Temple.scm", e));  // long name with spaces via Joliet
  CHECK(iso.find("Maps/BroodWar/(4)Python 1.3.scx", e));
  CHECK(iso.find("Deep\\A\\B\\C\\readme.txt", e));
  CHECK(!iso.find("nothing.txt", e));
  CHECK(iso.list(20000, 2).size() < iso.list().size());  // depth limit works

  const fs::path out = fs::temp_directory_path() / "bc_iso_extract.bin";
  CHECK(iso.find("INSTALL.EXE", e));
  uint64_t lastDone = 0;
  CHECK(iso.extract(e, out.string(), [&](uint64_t d, uint64_t) { lastDone = d; return true; }));
  CHECK_EQ(lastDone, static_cast<uint64_t>(300000));
  const auto data = readAll(out);
  bool same = data.size() == 300000;
  for (size_t i = 0; same && i < data.size(); ++i) same = static_cast<unsigned char>(data[i]) == (i * 7) % 256;
  CHECK(same);
  // Cancelling leaves nothing behind.
  fs::remove(out);
  CHECK(!iso.extract(e, out.string(), [](uint64_t, uint64_t) { return false; }));
  CHECK(!fs::exists(out));
  CHECK(!fs::exists(fs::path(out.string() + ".part")));
}

static void testIso() {
  namespace fs = std::filesystem;
  const std::string cooked = std::string(BLINDCRAFT_TEST_DATA) + "/test.iso";
  checkIso(cooked, "2048-byte");
  // Turn it into a raw 2352-byte-sector image (as in .bin/.cue rips).
  const auto data = readAll(cooked);
  CHECK(!data.empty() && data.size() % 2048 == 0);
  for (int mode : {1, 2}) {
    const fs::path raw = fs::temp_directory_path() / (mode == 1 ? "bc_raw1.bin" : "bc_raw2.bin");
    std::ofstream f(raw, std::ios::binary);
    const char sync[12] = {0, char(0xFF), char(0xFF), char(0xFF), char(0xFF), char(0xFF),
                           char(0xFF), char(0xFF), char(0xFF), char(0xFF), char(0xFF), 0};
    for (size_t s = 0; s < data.size() / 2048; ++s) {
      std::vector<char> sector(2352, 0);
      std::copy(sync, sync + 12, sector.begin());
      sector[15] = static_cast<char>(mode);
      std::copy(data.begin() + s * 2048, data.begin() + (s + 1) * 2048, sector.begin() + (mode == 1 ? 16 : 24));
      f.write(sector.data(), 2352);
    }
    f.close();
    checkIso(raw.string(), mode == 1 ? "raw mode 1" : "raw mode 2");
    fs::remove(raw);
  }
  IsoImage bad;
  CHECK(!bad.open(std::string(BLINDCRAFT_TEST_DATA) + "/does-not-exist.iso"));
  CHECK(looksLikeDiscImage("StarCraft.ISO") && looksLikeDiscImage("bw.bin") && !looksLikeDiscImage("x.exe"));
}

static std::string chkSection(const char* tag, const std::string& body) {
  std::string s(tag, 4);
  const uint32_t n = static_cast<uint32_t>(body.size());
  for (int i = 0; i < 4; ++i) s.push_back(static_cast<char>((n >> (8 * i)) & 0xFF));
  return s + body;
}

static void testChk() {
  // STR: 2 strings. Offsets are from the start of the section.
  std::string str;
  str += std::string("\x02\x00", 2);           // count = 2
  str += std::string("\x06\x00", 2);           // string 1 at 6
  str += std::string("\x17\x00", 2);           // string 2 at 23
  str += std::string("\x03Lost Temple\x04\x00", 14);  // colour codes around the name
  str += std::string(3, 'x');                  // padding up to offset 23
  str += std::string("A description\0", 14);
  const std::string sprp = std::string("\x01\x00\x02\x00", 4);  // name = 1, description = 2
  std::string ownr(12, '\x00');
  ownr[0] = 6; ownr[1] = 6; ownr[2] = 5; ownr[3] = 6; ownr[4] = 6;  // 4 humans, 1 computer
  const std::string ver = std::string("\xCD\x00", 2);  // 205 = Brood War
  const std::string chk = chkSection("VER ", ver) + chkSection("OWNR", ownr) + chkSection("SPRP", sprp) +
                          chkSection("STR ", str) + chkSection("UNIT", std::string(36, '\x00'));
  ChkInfo info = parseChk(chk);
  CHECK(info.valid);
  CHECK_EQ(info.name, std::string("Lost Temple"));
  CHECK_EQ(info.description, std::string("A description"));
  CHECK_EQ(info.players, 4);
  CHECK(info.broodWar());
  CHECK_EQ(mapFileName(info, "Map 1"), std::string("(4)Lost Temple.scx"));

  // StarCraft version, bad characters, no players.
  ChkInfo sc;
  sc.valid = true;
  sc.version = 59;
  sc.name = "Odd: <name>?";
  CHECK_EQ(mapFileName(sc, "Map 2"), std::string("Odd- -name--.scm"));
  sc.name = "";
  CHECK_EQ(mapFileName(sc, "Map 2"), std::string("Map 2.scm"));
  sc.name = "Caf\xC3\xA9 \xE6\x98\x9F Map";  // "Café 星 Map": accents kept plain, others dropped
  CHECK_EQ(mapFileName(sc, "Map 2"), std::string("Cafe  Map.scm"));

  // Truncated or garbage data must not crash or read out of bounds.
  CHECK(!parseChk("").valid);
  CHECK(!parseChk("STR \xff\xff\xff\x7f").valid);
  const std::string cut = chk.substr(0, chk.size() / 2);
  parseChk(cut);
  std::string badStr = chkSection("SPRP", std::string("\x09\x00", 2)) + chkSection("STR ", std::string("\x01\x00\xff\x7f", 4));
  CHECK(parseChk(badStr).name.empty());
}

static void testIni() {
  const std::string ini =
      "; BWAPI settings\r\n[ai]\r\nai = x.dll\r\n\r\n[Auto_Menu]\r\n; comment\r\nauto_menu = OFF\r\nMAP = old.scm\r\n"
      "\r\n[config]\r\nshared_memory = OFF\r\n";
  const std::string out = iniSet(ini, "auto_menu", {{"auto_menu", "SINGLE_PLAYER"}, {"map", "maps\\a b.scx"}, {"race", "Zerg"}});
  CHECK_EQ(iniGet(out, "auto_menu", "auto_menu"), std::string("SINGLE_PLAYER"));
  CHECK_EQ(iniGet(out, "AUTO_MENU", "map"), std::string("maps\\a b.scx"));
  CHECK_EQ(iniGet(out, "auto_menu", "race"), std::string("Zerg"));
  CHECK_EQ(iniGet(out, "ai", "ai"), std::string("x.dll"));
  CHECK_EQ(iniGet(out, "config", "shared_memory"), std::string("OFF"));
  CHECK(out.find("; comment\r\n") != std::string::npos);  // comments and CRLF kept
  CHECK(out.find("MAP = maps") != std::string::npos);      // key keeps its own spelling
  CHECK(out.find("race = Zerg\r\n\r\n[config]") != std::string::npos);  // new key at the section's end
  CHECK(out.find("\n\n") == out.find("\r\n\r\n") + 1 || out.find("\n\n") == std::string::npos);
  // Missing section is appended; a file that didn't exist starts empty.
  const std::string fresh = iniSet("", "config", {{"shared_memory", "ON"}});
  CHECK_EQ(iniGet(fresh, "config", "shared_memory"), std::string("ON"));
  CHECK_EQ(fresh, std::string("[config]\nshared_memory = ON\n"));
  const std::string both = iniSet(out, "config", {{"shared_memory", "ON"}});
  CHECK_EQ(iniGet(both, "config", "shared_memory"), std::string("ON"));
  CHECK_EQ(iniGet(both, "auto_menu", "race"), std::string("Zerg"));
  CHECK_EQ(iniGet(both, "nope", "x", "def"), std::string("def"));
  // Setting an existing value again changes nothing else.
  CHECK_EQ(iniSet(both, "config", {{"shared_memory", "ON"}}), both);
}

void testCrc32() {
  const char* text = "123456789";
  CHECK_EQ(crc32(text, 9), 0xCBF43926u);
  // In two pieces gives the same result.
  CHECK_EQ(crc32(text + 4, 5, crc32(text, 4)), 0xCBF43926u);
  CHECK_EQ(crc32("", 0), 0u);
}

std::string hexOf(const bc::starkey::Bytes& b) {
  static const char* d = "0123456789abcdef";
  std::string out;
  for (auto c : b) {
    out += d[c >> 4];
    out += d[c & 15];
  }
  return out;
}

void testStarKey() {
  namespace sk = bc::starkey;
  // Known answers, produced by the Python reference that StarCraft 1.16.1's
  // own routines accept (tools/keyfiles, run in CI).
  CHECK_EQ(hexOf(sk::makeGid("1234567890123")),
           std::string("24ff7020f273c07ae490b9a1822c3c1ecab9d764b3751877f6aff8aea5fceb7c527fb680e100c08468d562384ce8c5396f8397026095151acab9d764b3751877d831d7e2000d0000"));
  CHECK_EQ(hexOf(sk::makeCcd("1234567890123")),
           std::string("5e5421b4b958cdf55f099da8d406233cde1bf0589bfd7f043b0940783347ef95ebd710253d2aeb4135c2b5fe9164fe9f5f099da8d406233cde1bf0589bfd7f0470cf665100060000"));
  CHECK_EQ(sk::fileKey().size(), size_t(19));
  CHECK(sk::readGid(sk::makeGid("1234567890123")) == std::optional<std::string>("1234567890123"));
  CHECK(sk::ccdMatches(sk::makeGid("1234567890123"), sk::makeCcd("1234567890123")));
  CHECK(!sk::ccdMatches(sk::makeGid("1234567890123"), sk::makeCcd("1234567890124")));
  CHECK(!sk::readGid(sk::Bytes(64, 0)));  // alpha.17's placeholder
  CHECK(!sk::readGid(sk::Bytes(6, 's')));
  CHECK(sk::decrypt(sk::fileKey(), sk::makeClh("Ann")) == std::optional<std::string>("Ann"));
  // Longer than one block, and exactly one block.
  const std::string longText(150, 'x'), block(64, 'y');
  CHECK(sk::decrypt("k", sk::encrypt("k", longText)) == std::optional<std::string>(longText));
  CHECK(sk::decrypt("k", sk::encrypt("k", block)) == std::optional<std::string>(block));
  // Typed keys.
  CHECK_EQ(sk::normalizeCdKey("1234-56789-0123"), std::string("1234567890123"));
  CHECK_EQ(sk::normalizeCdKey(" abcd efgh jkmn pqrt vwxy 2346 78 "), std::string("ABCDEFGHJKMNPQRTVWXY234678"));
  CHECK_EQ(sk::normalizeCdKey("1234-5678"), std::string());
  CHECK_EQ(sk::normalizeCdKey("1234-56789-012x"), std::string());
  CHECK(sk::cdKeyChecksumOk("ABCDEFGHJKMNPQRTVWXY234678"));
  // A 13-digit key whose check digit fits, and the same with it changed.
  std::string k = "123456789012";
  uint32_t x = 3;
  for (char c : k) x += (2 * x) ^ uint32_t(c - '0');
  CHECK(sk::cdKeyChecksumOk(k + char('0' + x % 10)));
  CHECK(!sk::cdKeyChecksumOk(k + char('0' + (x + 1) % 10)));
}

static void put16(std::string& s, size_t at, unsigned v) {
  s[at] = static_cast<char>(v & 0xFF);
  s[at + 1] = static_cast<char>((v >> 8) & 0xFF);
}
static void put32(std::string& s, size_t at, unsigned v) {
  put16(s, at, v & 0xFFFF);
  put16(s, at + 2, v >> 16);
}

static std::string makeWav(unsigned rate, unsigned bits, unsigned channels, const std::vector<int>& samples) {
  std::string d;
  for (int v : samples) {
    if (bits == 8) d += static_cast<char>(v + 128);
    else { d += static_cast<char>(v & 0xFF); d += static_cast<char>((v >> 8) & 0xFF); }
  }
  std::string w(44, '\0');
  std::memcpy(&w[0], "RIFF", 4);
  put32(w, 4, static_cast<unsigned>(36 + d.size()));
  std::memcpy(&w[8], "WAVEfmt ", 8);
  put32(w, 16, 16);
  put16(w, 20, 1);
  put16(w, 22, channels);
  put32(w, 24, rate);
  put32(w, 28, rate * channels * bits / 8);
  put16(w, 32, channels * bits / 8);
  put16(w, 34, bits);
  std::memcpy(&w[36], "data", 4);
  put32(w, 40, static_cast<unsigned>(d.size()));
  return w + d;
}

void testWav() {
  std::vector<float> out;
  // 16-bit mono at 22050 Hz doubles in length at 44100.
  CHECK(bc::decodeWav(makeWav(22050, 16, 1, {0, 16384, -16384, 0}), 44100, out));
  CHECK_EQ(out.size(), static_cast<size_t>(8));
  CHECK(std::fabs(out[2] - 0.5f) < 0.001f);
  CHECK(std::fabs(out[3]) < 0.001f);  // halfway between 0.5 and -0.5
  // 8-bit stereo is averaged to mono.
  CHECK(bc::decodeWav(makeWav(44100, 8, 2, {64, 0, -64, -64}), 44100, out));
  CHECK_EQ(out.size(), static_cast<size_t>(2));
  CHECK(std::fabs(out[0] - 0.25f) < 0.01f);
  CHECK(std::fabs(out[1] + 0.5f) < 0.01f);
  // Rejected: not RIFF, compressed formats, truncated headers, no data.
  CHECK(!bc::decodeWav("hello", 44100, out));
  std::string adpcm = makeWav(22050, 16, 1, {1, 2});
  put16(adpcm, 20, 2);
  CHECK(!bc::decodeWav(adpcm, 44100, out));
  CHECK(!bc::decodeWav(makeWav(22050, 16, 1, {}), 44100, out));
  CHECK(!bc::decodeWav(makeWav(22050, 16, 1, {1, 2}).substr(0, 30), 44100, out));
  // A data chunk claiming more than the file holds plays what is there.
  std::string longClaim = makeWav(44100, 16, 1, {100, 200, 300});
  put32(longClaim, 40, 1000000);
  CHECK(bc::decodeWav(longClaim, 44100, out));
  CHECK_EQ(out.size(), static_cast<size_t>(3));
}

void testUnitSounds() {
  // A units.dat shaped like 1.16.1's: Marine (0) has 40 HP and yes lines
  // 3..4; a Nexus (154) has a what line 5.
  std::string units(19876, '\0');
  put32(units, 3156, 40u << 8);
  put16(units, 9524 + 0 * 2, 1);  // Marine what 1..2
  put16(units, 9980 + 0 * 2, 2);
  put16(units, 10860 + 0 * 2, 3); // Marine yes 3..4
  put16(units, 11072 + 0 * 2, 4);
  put16(units, 9524 + 154 * 2, 5);
  put16(units, 9980 + 154 * 2, 5);
  std::string sfx(1144 * 9, '\0');
  // Sound ids 1..5 point at tbl lines 1..5 (counted from 1).
  for (unsigned id = 1; id <= 5; ++id) put32(sfx, id * 4, id);
  const std::vector<std::string> lines = {"Terran\\MARINE\\TMaWht00.wav", "Terran\\MARINE\\TMaWht01.wav",
                                          "Terran\\MARINE\\TMaYes00.wav", "Terran\\MARINE\\TMaYes01.wav",
                                          "Protoss\\NEXUS\\PNeWht00.wav"};
  std::string tbl(2 + lines.size() * 2, '\0');
  put16(tbl, 0, static_cast<unsigned>(lines.size()));
  for (size_t i = 0; i < lines.size(); ++i) {
    put16(tbl, 2 + i * 2, static_cast<unsigned>(tbl.size()));
    tbl += lines[i] + '\0';
  }
  // Offsets were written before the strings grew the table: recompute.
  size_t at = 2 + lines.size() * 2;
  for (size_t i = 0; i < lines.size(); ++i) {
    put16(tbl, 2 + i * 2, static_cast<unsigned>(at));
    at += lines[i].size() + 1;
  }
  bc::UnitSounds us;
  std::string err;
  CHECK(us.load(units, sfx, tbl, err));
  CHECK_EQ(us.yes(0).first, 3);
  CHECK_EQ(us.yes(0).last, 4);
  CHECK_EQ(us.what(0).first, 1);
  CHECK_EQ(us.path(3), std::string("sound\\Terran\\MARINE\\TMaYes00.wav"));
  CHECK(us.yes(154).empty());  // buildings have no yes lines
  CHECK_EQ(us.what(154).first, 5);
  CHECK(us.what(500).empty());
  CHECK(us.path(-1).empty());
  CHECK(us.path(99999).empty());
  // Wrong size, wrong layout and mismatched tables are refused.
  CHECK(!us.load(units.substr(1), sfx, tbl, err));
  std::string badHp = units;
  put32(badHp, 3156, 41u << 8);
  CHECK(!us.load(badHp, sfx, tbl, err));
  std::string wrongFolder = sfx;
  put32(wrongFolder, 3 * 4, 5);  // Marine yes points at the Nexus line
  CHECK(!us.load(units, wrongFolder, tbl, err));
  CHECK(!us.loaded());
  CHECK(!us.load(units, sfx, std::string(1, '\0'), err));
  std::string shortTbl = tbl;
  put16(shortTbl, 0, 60000);
  CHECK(!us.load(units, sfx, shortTbl, err));
}

void testMapOverview() {
  // 40x20: a big western land (x 0..24) and an island (x 30..39) split by
  // water at x 25..29. The west has a high-ground plateau in its corner.
  bc::MapGrid g;
  g.width = 40;
  g.height = 20;
  g.walkable.assign(800, 0);
  g.level.assign(800, 0);
  for (int y = 0; y < 20; ++y)
    for (int x = 0; x < 40; ++x) {
      const size_t i = static_cast<size_t>(y * 40 + x);
      if (x < 25 || x >= 30) g.walkable[i] = 1;
      if (x < 8 && y < 8) g.level[i] = 1;
    }
  // A diagonal-only link must still join ground: two tiles touching corners.
  g.walkable[static_cast<size_t>(19 * 40 + 39)] = 0;
  g.starts = {{2, 2}, {33, 10}};
  g.you = 0;
  for (int i = 0; i < 6; ++i) g.minerals.push_back({1 + i, 7});   // your base's minerals
  g.geysers.push_back({6, 1});
  for (int i = 0; i < 5; ++i) g.minerals.push_back({35, 4 + i});  // island start
  for (int i = 0; i < 4; ++i) g.minerals.push_back({15 + i, 15}); // an expansion
  g.minerals.push_back({22, 2});                                   // a lone blocker
  const bc::MapFacts f = bc::analyseMap(g);
  CHECK_EQ(f.lands.size(), static_cast<size_t>(2));
  CHECK_EQ(f.lands[0].tiles, 500);  // west, biggest first
  CHECK_EQ(f.lands[0].starts, 1);
  CHECK_EQ(f.lands[1].starts, 1);
  CHECK_EQ(f.yourLand, 0);
  CHECK_EQ(f.yourLevel, 1);       // your start is on the plateau
  CHECK_EQ(f.centreLevel, 0);
  CHECK(f.centreWalkable);        // the centre (20,10) is western ground
  CHECK_EQ(f.startsOnHigherGround, 1);
  CHECK_EQ(f.bases.size(), static_cast<size_t>(3));  // the blocker is not a base
  int starts = 0, expansions = 0;
  for (const auto& b : f.bases) (b.start >= 0 ? starts : expansions)++;
  CHECK_EQ(starts, 2);
  CHECK_EQ(expansions, 1);
  CHECK_EQ(f.lowPct + f.highPct + f.veryHighPct >= 99, true);
  // Nonsense input gives no facts rather than a crash.
  bc::MapGrid bad;
  bad.width = 10;
  bad.height = 10;
  CHECK(bc::analyseMap(bad).lands.empty());
}

void testMainExits() {
  // 30x20 tiles. A high plateau in the north-west (x < 12, y < 10) with a
  // cliff face (unwalkable) around it, except a ramp 3 tiles wide at
  // x 5..7 on its south side. Everything else is low ground.
  bc::MapGrid g;
  g.width = 30;
  g.height = 20;
  g.level.assign(600, 0);
  g.walkable.assign(600, 1);
  for (int y = 0; y < 10; ++y)
    for (int x = 0; x < 12; ++x) g.level[static_cast<size_t>(y * 30 + x)] = 1;
  std::vector<uint8_t> walk(120 * 80, 1);
  auto block = [&](int tx, int ty) {
    for (int cy = 0; cy < 4; ++cy)
      for (int cx = 0; cx < 4; ++cx) walk[static_cast<size_t>((ty * 4 + cy) * 120 + tx * 4 + cx)] = 0;
  };
  for (int x = 0; x <= 12; ++x)
    if (x < 5 || x > 7) block(x, 10);  // south cliff, ramp gap at 5..7
  for (int y = 0; y <= 10; ++y) block(12, y);  // east cliff
  bc::MainFacts m = bc::analyseMain(g, walk, {2, 2});
  CHECK(m.valid);
  CHECK_EQ(m.level, 1);
  CHECK_EQ(m.exits.size(), static_cast<size_t>(1));
  if (!m.exits.empty()) {
    CHECK_EQ(m.exits[0].width, 3);
    CHECK_EQ(m.exits[0].toLevel, 0);
    CHECK_EQ(m.exits[0].at.x, 6);
    CHECK_EQ(m.exits[0].at.y, 10);
  }
  CHECK(!m.open);
  CHECK_EQ(m.tiles, 120);  // the 12x10 plateau; the ramp row (y 10) is low ground

  // Close the ramp: an island plateau, no way in.
  block(5, 10);
  block(6, 10);
  block(7, 10);
  m = bc::analyseMain(g, walk, {2, 2});
  CHECK(m.exits.empty());

  // Starting on the low ground: a huge open area.
  m = bc::analyseMain(g, walk, {20, 15});
  CHECK_EQ(m.level, 0);
  CHECK(m.open);

  // Wrong sizes give nothing.
  CHECK(!bc::analyseMain(g, std::vector<uint8_t>(5, 1), {2, 2}).valid);
}

void testKeyCombo() {
  bc::KeyCombo k;
  k.vk = 'E';
  k.ctrl = k.shift = true;
  CHECK_EQ(k.name(), std::string("Ctrl+Shift+E"));
  bc::KeyCombo back;
  CHECK(bc::KeyCombo::parse("Ctrl+Shift+E", back));
  CHECK(back == k);
  CHECK(bc::KeyCombo::parse("shift+ctrl+e", back));  // any order, any case
  CHECK(back == k);
  CHECK(bc::KeyCombo::parse("Page Down", back));
  CHECK_EQ(back.vk, 0x22);
  CHECK(bc::KeyCombo::parse("Alt+F12", back));
  CHECK_EQ(back.vk, 0x7B);
  CHECK(back.alt && !back.ctrl);
  CHECK(bc::KeyCombo::parse("Semicolon", back));
  CHECK_EQ(back.name(), std::string("Semicolon"));
  CHECK(bc::KeyCombo::parse("Ctrl+7", back));
  CHECK_EQ(back.vk, '7');
  CHECK(!bc::KeyCombo::parse("F13", back));
  CHECK(!bc::KeyCombo::parse("Ctrl+", back));
  CHECK(!bc::KeyCombo::parse("Hyper+Q", back));
  CHECK(!bc::KeyCombo::parse("", back));
  // Every named key survives a round trip through its code and name.
  for (uint32_t vk = 1; vk < 256; ++vk) {
    for (uint32_t mods = 0; mods < 8; ++mods) {
      const bc::KeyCombo c = bc::KeyCombo::fromCode(vk | (mods << 16));
      if (c.name().empty()) continue;
      bc::KeyCombo r;
      if (!bc::KeyCombo::parse(c.name(), r) || !(r == c)) {
        CHECK(false);
        break;
      }
    }
  }
}

void testPlural() {
  using bc::PluralForm;
  using bc::pluralForm;
  CHECK(pluralForm("", 1) == PluralForm::One);
  CHECK(pluralForm("", 0) == PluralForm::Many);
  CHECK(pluralForm("", 2) == PluralForm::Many);
  CHECK(pluralForm("fr", 0) == PluralForm::One);
  CHECK(pluralForm("fr", 2) == PluralForm::Many);
  // Polish: 1 / 2-4, 22-24 / 5-21, 12-14, 25...
  CHECK(pluralForm("pl", 1) == PluralForm::One);
  CHECK(pluralForm("pl", 3) == PluralForm::Few);
  CHECK(pluralForm("pl", 5) == PluralForm::Many);
  CHECK(pluralForm("pl", 12) == PluralForm::Many);
  CHECK(pluralForm("pl", 21) == PluralForm::Many);
  CHECK(pluralForm("pl", 22) == PluralForm::Few);
  CHECK(pluralForm("pl", 112) == PluralForm::Many);
  // Russian: 1, 21, 101 / 2-4, 22-24 / 0, 5-20, 11-14
  CHECK(pluralForm("ru", 1) == PluralForm::One);
  CHECK(pluralForm("ru", 21) == PluralForm::One);
  CHECK(pluralForm("ru", 11) == PluralForm::Many);
  CHECK(pluralForm("ru", 4) == PluralForm::Few);
  CHECK(pluralForm("ru", 14) == PluralForm::Many);
  CHECK(pluralForm("ru", 0) == PluralForm::Many);
  CHECK(pluralForm("none", 7) == PluralForm::One);
}

#ifndef BLINDCRAFT_LANG_DIR
#define BLINDCRAFT_LANG_DIR "lang"
#endif

// Every language file must parse, name itself, say which plural rule it uses,
// and use exactly the placeholders English uses for each key it translates;
// a dropped {1} would silently lose a number in speech.
void testLangFiles() {
  namespace fs = std::filesystem;
  const auto holes = [](const std::string& s) {
    std::set<std::string> out;
    for (size_t i = 0; i + 2 < s.size(); ++i)
      if (s[i] == '{' && s[i + 1] >= '0' && s[i + 1] <= '9' && s[i + 2] == '}') out.insert(s.substr(i, 3));
    return out;
  };
  bc::LangTable en;
  CHECK(en.loadFile(std::string(BLINDCRAFT_LANG_DIR) + "/en.lang"));
  int files = 0;
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator(BLINDCRAFT_LANG_DIR, ec)) {
    if (entry.path().extension() != ".lang" || entry.path().stem() == "en") continue;
    ++files;
    bc::LangTable t;
    CHECK(t.loadFile(entry.path().string()));
    CHECK(t.has("LANGUAGE_NAME"));
    CHECK(t.has("PLURAL_RULE"));
    for (const auto& [key, text] : t.entries()) {
      const std::string* ref = en.find(key);
      if (!ref || key == "COUNTED") continue;
      if (holes(*ref) != holes(text)) {
        std::printf("  %s: %s placeholders differ\n", entry.path().filename().string().c_str(), key.c_str());
        CHECK(false);
      }
    }
  }
  CHECK(files >= 12);
}

void testJournal() {
  bc::Journal j(3);
  j.add(1000, "0:01", "key", "Ctrl+Q");
  j.add(1500, "0:01", "say", "Probe 3");
  j.add(2000, "0:02", "say", "Probe 3");  // repeat within 2 s: counted
  CHECK(j.size() == 2);
  const std::string t = j.text(3000, 60000);
  CHECK(t.find("0:01 [-2.0s] key: Ctrl+Q\n") != std::string::npos);
  CHECK(t.find("say: Probe 3 (x2)") != std::string::npos);
  j.add(9000, "0:09", "say", "Probe 3");  // too late to count: a new line
  j.add(9100, "0:09", "order", "two\nlines");
  CHECK(j.size() == 3);  // the oldest dropped
  const std::string u = j.text(9200, 1000);  // only the last second
  CHECK(u.find("Ctrl+Q") == std::string::npos);
  CHECK(u.find("order: two / lines") != std::string::npos);
  bc::Journal big;
  big.add(0, "", "say", std::string(5000, 'x'));
  CHECK(big.text(0, 1000).size() < 700);
}

void testMoveSound() {
  using bc::Gait;
  CHECK_EQ(bc::stepIntervalFrames(Gait::Light, 4.0), 10);  // a Marine
  CHECK(bc::stepIntervalFrames(Gait::Skitter, 5.5) < bc::stepIntervalFrames(Gait::Light, 5.5));
  CHECK(bc::stepIntervalFrames(Gait::Heavy, 4.0) > 10);
  CHECK_EQ(bc::stepIntervalFrames(Gait::Light, 0.0), 30);  // clamped, never a division by zero
  CHECK_EQ(bc::stepIntervalFrames(Gait::Skitter, 100.0), 4);
  CHECK(bc::groupGain(0, 0) == 0.0f);
  CHECK(bc::groupGain(6, 0) > bc::groupGain(1, 0));
  CHECK(bc::groupGain(12, 0) == bc::groupGain(6, 0));  // a crowd isn't a roar
  CHECK(bc::groupGain(1, 30) < bc::groupGain(1, 5));
  CHECK(bc::groupGain(1, 1e9) > 0.1f);  // still heard at the edge of the area
  CHECK(bc::humHz(Gait::Air, true, 4) < bc::humHz(Gait::Air, false, 4));  // enemies lower
  CHECK(bc::humHz(Gait::Hover, false, 6) > bc::humHz(Gait::Hover, false, 2));
}

static void testKeyMap() {
  CHECK_EQ(std::string(quickLayerContext(QuickLayer::Actions)), std::string("quick.actions"));
  CHECK_EQ(std::string(quickLayerContext(QuickLayer::Produce)), std::string("quick.produce"));
  CHECK_EQ(std::string(quickLayerContext(QuickLayer::Build)), std::string("quick.build"));
  CHECK_EQ(std::string(quickLayerContext(QuickLayer::BuildAdvanced)), std::string("quick.build_advanced"));
  CHECK_EQ(std::string(quickLayerContext(QuickLayer::None)), std::string(""));

  CHECK(quickLayerFromTriggerId("layer.actions") == QuickLayer::Actions);
  CHECK(quickLayerFromTriggerId("LAYER.PRODUCE") == QuickLayer::Produce);
  CHECK(quickLayerFromTriggerId("layer.build") == QuickLayer::Build);
  CHECK(quickLayerFromTriggerId("layer.build_advanced") == QuickLayer::BuildAdvanced);
  CHECK(quickLayerFromTriggerId("unknown") == QuickLayer::None);

  CHECK(KeyMap::isValidLangCode("en"));
  CHECK(KeyMap::isValidLangCode("es_LA"));
  CHECK(KeyMap::isValidLangCode("pt-BR"));
  CHECK(!KeyMap::isValidLangCode(""));
  CHECK(!KeyMap::isValidLangCode("../en"));
  CHECK(!KeyMap::isValidLangCode("en/es"));
  CHECK(!KeyMap::isValidLangCode("abcdefghijklmnopq"));

  KeyMap km;
  km.loadDefaults();

  auto checkKey = [&](const char* ctx, const char* act, const char* expected) {
    auto got = km.keyFor(ctx, act);
    CHECK(got.has_value());
    if (got) CHECK_EQ(got->name(), std::string(expected));
  };
  checkKey("quick.triggers", "layer.actions", "Alt+A");
  checkKey("quick.triggers", "layer.produce", "Alt+N");
  checkKey("quick.triggers", "layer.build", "Alt+B");
  checkKey("quick.triggers", "layer.build_advanced", "Alt+V");

  // Alt virtual-key extraction for KeyboardHook.
  const auto alts = km.altVksInContext("quick.triggers");
  CHECK(alts['A']);
  CHECK(alts['N']);
  CHECK(alts['B']);
  CHECK(alts['V']);
  CHECK(!alts['Z']);

  // Multiple actions may share one key in a context (different races).
  KeyCombo keyB;
  CHECK(KeyCombo::parse("B", keyB));
  const auto buildB = km.actionsFor("quick.build", keyB);
  CHECK(std::find(buildB.begin(), buildB.end(), "build.terran_barracks") != buildB.end());
  CHECK(std::find(buildB.begin(), buildB.end(), "build.protoss_shield_battery") != buildB.end());

  // Rebinding one action moves it cleanly without removing sibling actions on old key.
  km.parse("\xEF\xBB\xBF[quick.build]\r\nbuild.Terran_Barracks = Q\n"
           "build.Protoss_Nexus = none\n"
           "build.Terran_Bunker = NotARealKeyCombo\n");
  checkKey("quick.build", "build.TERRAN_BARRACKS", "Q");
  const auto buildBAfter = km.actionsFor("quick.build", keyB);
  CHECK(std::find(buildBAfter.begin(), buildBAfter.end(), "build.terran_barracks") == buildBAfter.end());
  CHECK(std::find(buildBAfter.begin(), buildBAfter.end(), "build.protoss_shield_battery") != buildBAfter.end());
  CHECK(!km.keyFor("quick.build", "build.Protoss_Nexus").has_value());
  // Malformed combo leaves existing binding intact.
  checkKey("quick.build", "build.Terran_Bunker", "U");

  // Test ensureUserKeysFile + 4-level cascade on a temporary directory.
  namespace fs = std::filesystem;
  const fs::path tmpDir = fs::temp_directory_path() / "blindcraft_keymap_test";
  std::error_code ec;
  fs::remove_all(tmpDir, ec);
  fs::create_directories(tmpDir / "keymaps", ec);

  const fs::path userKeys = tmpDir / "keys.ini";
  CHECK(KeyMap::ensureUserKeysFile(userKeys.string()));
  CHECK(fs::exists(userKeys));
  {
    std::ifstream in(userKeys);
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(content.find("WARNING") != std::string::npos);
    CHECK(content.find("[quick.triggers]") != std::string::npos);
  }
  // Ensure existing user file is never overwritten.
  {
    std::ofstream out(userKeys, std::ios::binary | std::ios::trunc);
    out << "[quick.triggers]\nlayer.actions = Alt+Q\n[quick.produce]\ntrain.Terran_Marine = X\n";
  }
  CHECK(KeyMap::ensureUserKeysFile(userKeys.string()));
  {
    std::ofstream out(tmpDir / "keymaps" / "en.keys");
    out << "[quick.produce]\ntrain.Terran_Marine = M\ntrain.Terran_Firebat = F\n";
  }
  {
    std::ofstream out(tmpDir / "keymaps" / "es_LA.keys");
    out << "[quick.produce]\ntrain.Terran_Firebat = U\n";
  }

  KeyMap cascaded;
  cascaded.loadCascade((tmpDir / "keymaps").string(), "es_LA", userKeys.string());
  // User override beats language and English.
  auto trigAct = cascaded.keyFor("quick.triggers", "layer.actions");
  CHECK(trigAct && trigAct->name() == "Alt+Q");
  auto marine = cascaded.keyFor("quick.produce", "train.Terran_Marine");
  CHECK(marine && marine->name() == "X");
  // Active language beats English.
  auto firebat = cascaded.keyFor("quick.produce", "train.Terran_Firebat");
  CHECK(firebat && firebat->name() == "U");
  // Unmodified keys still come from defaults/English.
  auto zealot = cascaded.keyFor("quick.produce", "train.Protoss_Zealot");
  CHECK(zealot && zealot->name() == "Z");

  fs::remove_all(tmpDir, ec);
}

#ifndef BLINDCRAFT_KEYMAPS_DIR
#define BLINDCRAFT_KEYMAPS_DIR "keymaps"
#endif

static void testKeyMapFiles() {
  namespace fs = std::filesystem;
  // Every .lang file should have a matching .keys file in keymaps/.
  std::vector<std::string> langs;
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator(BLINDCRAFT_LANG_DIR, ec)) {
    if (entry.path().extension() != ".lang") continue;
    const std::string code = entry.path().stem().string();
    langs.push_back(code);
    const fs::path kmFile = fs::path(BLINDCRAFT_KEYMAPS_DIR) / (code + ".keys");
    if (!fs::exists(kmFile)) {
      std::printf("  missing keymap file: %s\n", kmFile.string().c_str());
      CHECK(false);
    }
  }
  CHECK(langs.size() >= 13);

  // Groups of mutually simultaneous orders that must never share a key.
  struct Group {
    const char* context;
    const char* name;
    std::vector<const char*> actions;
  };
  const std::vector<Group> groups = {
      {"quick.triggers", "triggers",
       {"layer.actions", "layer.produce", "layer.build", "layer.build_advanced"}},
      {"quick.build", "Terran basic build",
       {"build.Terran_Command_Center", "build.Terran_Supply_Depot", "build.Terran_Refinery",
        "build.Terran_Barracks", "build.Terran_Engineering_Bay", "build.Terran_Missile_Turret",
        "build.Terran_Academy", "build.Terran_Bunker"}},
      {"quick.build", "Zerg basic build",
       {"build.Zerg_Hatchery", "build.Zerg_Creep_Colony", "build.Zerg_Extractor",
        "build.Zerg_Spawning_Pool", "build.Zerg_Evolution_Chamber", "build.Zerg_Hydralisk_Den"}},
      {"quick.build", "Protoss basic build",
       {"build.Protoss_Nexus", "build.Protoss_Pylon", "build.Protoss_Assimilator",
        "build.Protoss_Gateway", "build.Protoss_Forge", "build.Protoss_Photon_Cannon",
        "build.Protoss_Cybernetics_Core", "build.Protoss_Shield_Battery"}},
      {"quick.build_advanced", "Terran advanced build",
       {"build.Terran_Factory", "build.Terran_Starport", "build.Terran_Science_Facility", "build.Terran_Armory"}},
      {"quick.build_advanced", "Zerg advanced build",
       {"build.Zerg_Spire", "build.Zerg_Queens_Nest", "build.Zerg_Nydus_Canal",
        "build.Zerg_Ultralisk_Cavern", "build.Zerg_Defiler_Mound"}},
      {"quick.build_advanced", "Protoss advanced build",
       {"build.Protoss_Robotics_Facility", "build.Protoss_Stargate", "build.Protoss_Citadel_of_Adun",
        "build.Protoss_Robotics_Support_Bay", "build.Protoss_Fleet_Beacon", "build.Protoss_Templar_Archives",
        "build.Protoss_Observatory", "build.Protoss_Arbiter_Tribunal"}},
      {"quick.produce", "Command Center",
       {"train.Terran_SCV", "addon.Terran_Comsat_Station", "addon.Terran_Nuclear_Silo"}},
      {"quick.produce", "Barracks",
       {"train.Terran_Marine", "train.Terran_Firebat", "train.Terran_Medic", "train.Terran_Ghost"}},
      {"quick.produce", "Factory",
       {"train.Terran_Vulture", "train.Terran_Siege_Tank_Tank_Mode", "train.Terran_Goliath",
        "addon.Terran_Machine_Shop"}},
      {"quick.produce", "Starport",
       {"train.Terran_Wraith", "train.Terran_Dropship", "train.Terran_Science_Vessel",
        "train.Terran_Battlecruiser", "train.Terran_Valkyrie", "addon.Terran_Control_Tower"}},
      {"quick.produce", "Science Facility",
       {"addon.Terran_Covert_Ops", "addon.Terran_Physics_Lab", "research.EMP_Shockwave",
        "research.Irradiate", "upgrade.Titan_Reactor"}},
      {"quick.produce", "Academy",
       {"upgrade.U_238_Shells", "research.Stim_Packs", "research.Restoration",
        "research.Optical_Flare", "upgrade.Caduceus_Reactor"}},
      {"quick.produce", "Engineering Bay",
       {"upgrade.Terran_Infantry_Weapons", "upgrade.Terran_Infantry_Armor"}},
      {"quick.produce", "Armory",
       {"upgrade.Terran_Vehicle_Weapons", "upgrade.Terran_Vehicle_Plating",
        "upgrade.Terran_Ship_Weapons", "upgrade.Terran_Ship_Plating"}},
      {"quick.produce", "Machine Shop",
       {"upgrade.Ion_Thrusters", "research.Spider_Mines", "research.Tank_Siege_Mode", "upgrade.Charon_Boosters"}},
      {"quick.produce", "Covert Ops",
       {"research.Lockdown", "research.Personnel_Cloaking", "upgrade.Ocular_Implants", "upgrade.Moebius_Reactor"}},
      {"quick.produce", "Control Tower",
       {"research.Cloaking_Field", "upgrade.Apollo_Reactor"}},
      {"quick.produce", "Physics Lab",
       {"research.Yamato_Gun", "upgrade.Colossus_Reactor"}},
      {"quick.produce", "Hatchery/Lair/Hive",
       {"train.Zerg_Drone", "train.Zerg_Zergling", "train.Zerg_Overlord", "train.Zerg_Hydralisk",
        "train.Zerg_Mutalisk", "train.Zerg_Scourge", "train.Zerg_Queen", "train.Zerg_Ultralisk",
        "train.Zerg_Defiler", "morph.Zerg_Lair", "morph.Zerg_Hive", "research.Burrowing",
        "upgrade.Ventral_Sacs", "upgrade.Antennae", "upgrade.Pneumatized_Carapace"}},
      {"quick.produce", "Creep Colony",
       {"morph.Zerg_Sunken_Colony", "morph.Zerg_Spore_Colony"}},
      {"quick.produce", "Spawning Pool",
       {"upgrade.Metabolic_Boost", "upgrade.Adrenal_Glands"}},
      {"quick.produce", "Evolution Chamber",
       {"upgrade.Zerg_Melee_Attacks", "upgrade.Zerg_Missile_Attacks", "upgrade.Zerg_Carapace"}},
      {"quick.produce", "Hydralisk Den",
       {"upgrade.Muscular_Augments", "upgrade.Grooved_Spines", "research.Lurker_Aspect"}},
      {"quick.produce", "Spire",
       {"upgrade.Zerg_Flyer_Attacks", "upgrade.Zerg_Flyer_Carapace", "morph.Zerg_Greater_Spire"}},
      {"quick.produce", "Queens Nest",
       {"research.Spawn_Broodlings", "research.Ensnare", "upgrade.Gamete_Meiosis"}},
      {"quick.produce", "Ultralisk Cavern",
       {"upgrade.Anabolic_Synthesis", "upgrade.Chitinous_Plating"}},
      {"quick.produce", "Defiler Mound",
       {"research.Plague", "research.Consume", "upgrade.Metasynaptic_Node"}},
      {"quick.produce", "Mutalisk morphs",
       {"morph.Zerg_Guardian", "morph.Zerg_Devourer"}},
      {"quick.produce", "Infested Command Center",
       {"train.Zerg_Infested_Terran"}},
      {"quick.produce", "Gateway",
       {"train.Protoss_Zealot", "train.Protoss_Dragoon", "train.Protoss_High_Templar", "train.Protoss_Dark_Templar"}},
      {"quick.produce", "Robotics Facility",
       {"train.Protoss_Shuttle", "train.Protoss_Reaver", "train.Protoss_Observer"}},
      {"quick.produce", "Stargate",
       {"train.Protoss_Scout", "train.Protoss_Carrier", "train.Protoss_Arbiter", "train.Protoss_Corsair"}},
      {"quick.produce", "Forge",
       {"upgrade.Protoss_Ground_Weapons", "upgrade.Protoss_Ground_Armor", "upgrade.Protoss_Plasma_Shields"}},
      {"quick.produce", "Cybernetics Core",
       {"upgrade.Protoss_Air_Weapons", "upgrade.Protoss_Air_Armor", "upgrade.Singularity_Charge"}},
      {"quick.produce", "Robotics Support Bay",
       {"upgrade.Scarab_Damage", "upgrade.Reaver_Capacity", "upgrade.Gravitic_Drive"}},
      {"quick.produce", "Observatory",
       {"upgrade.Gravitic_Boosters", "upgrade.Sensor_Array"}},
      {"quick.produce", "Fleet Beacon",
       {"upgrade.Apial_Sensors", "upgrade.Gravitic_Thrusters", "upgrade.Carrier_Capacity",
        "research.Disruption_Web", "upgrade.Argus_Jewel"}},
      {"quick.produce", "Templar Archives",
       {"research.Psionic_Storm", "research.Hallucination", "upgrade.Khaydarin_Amulet",
        "research.Mind_Control", "research.Maelstrom", "upgrade.Argus_Talisman"}},
      {"quick.produce", "Arbiter Tribunal",
       {"research.Recall", "research.Stasis_Field", "upgrade.Khaydarin_Core"}},
      {"quick.actions", "SCV actions",
       {"act.move", "act.attack", "act.patrol", "act.hold", "act.stop", "act.smart",
        "act.return_cargo", "act.repair", "act.get_in"}},
      {"quick.actions", "Drone actions",
       {"act.move", "act.attack", "act.patrol", "act.hold", "act.stop", "act.smart",
        "act.return_cargo", "act.burrow", "act.get_in"}},
      {"quick.actions", "Ghost actions",
       {"act.move", "act.attack", "act.patrol", "act.hold", "act.stop", "act.smart",
        "act.get_in", "act.cloak", "tech.Lockdown", "tech.Nuclear_Strike"}},
      {"quick.actions", "Medic actions",
       {"act.move", "act.attack", "act.patrol", "act.hold", "act.stop", "act.smart",
        "act.get_in", "tech.Healing", "tech.Restoration", "tech.Optical_Flare"}},
      {"quick.actions", "Science Vessel actions",
       {"act.move", "act.attack", "act.patrol", "act.hold", "act.stop", "act.smart",
        "tech.Defensive_Matrix", "tech.EMP_Shockwave", "tech.Irradiate"}},
      {"quick.actions", "Queen actions",
       {"act.move", "act.attack", "act.patrol", "act.hold", "act.stop", "act.smart",
        "tech.Parasite", "tech.Spawn_Broodlings", "tech.Ensnare", "tech.Infestation"}},
      {"quick.actions", "Defiler actions",
       {"act.move", "act.attack", "act.patrol", "act.hold", "act.stop", "act.smart",
        "act.get_in", "act.burrow", "tech.Dark_Swarm", "tech.Plague", "tech.Consume"}},
      {"quick.actions", "High Templar actions",
       {"act.move", "act.attack", "act.patrol", "act.hold", "act.stop", "act.smart",
        "act.get_in", "tech.Psionic_Storm", "tech.Hallucination", "tech.Archon_Warp"}},
      {"quick.actions", "Dark Archon actions",
       {"act.move", "act.attack", "act.patrol", "act.hold", "act.stop", "act.smart",
        "act.get_in", "tech.Feedback", "tech.Mind_Control", "tech.Maelstrom"}},
      {"quick.actions", "Arbiter actions",
       {"act.move", "act.attack", "act.patrol", "act.hold", "act.stop", "act.smart",
        "tech.Recall", "tech.Stasis_Field"}},
      {"quick.actions", "Corsair actions",
       {"act.move", "act.attack", "act.patrol", "act.hold", "act.stop", "act.smart",
        "tech.Disruption_Web"}},
      {"quick.actions", "Transport actions",
       {"act.move", "act.attack", "act.patrol", "act.hold", "act.stop", "act.smart",
        "act.load_target", "act.load_here", "act.unload_all", "act.unload_there"}},
      {"quick.actions", "Bunker actions",
       {"act.stop", "act.smart", "act.load_target", "act.load_here", "act.unload_all", "act.cancel"}},
      {"quick.actions", "Comsat actions",
       {"act.stop", "act.smart", "act.cancel", "tech.Scanner_Sweep"}},
  };

  for (const std::string& lang : langs) {
    KeyMap km;
    km.loadCascade(BLINDCRAFT_KEYMAPS_DIR, lang, "");
    for (const auto& g : groups) {
      std::set<uint32_t> seen;
      for (const char* act : g.actions) {
        auto k = km.keyFor(g.context, act);
        if (!k) {
          std::printf("  %s [%s] %s missing key for %s\n", lang.c_str(), g.context, g.name, act);
          CHECK(false);
          continue;
        }
        if (!seen.insert(k->code()).second) {
          std::printf("  %s [%s] %s collision on %s for %s\n", lang.c_str(), g.context, g.name,
                      k->name().c_str(), act);
          CHECK(false);
        }
      }
    }
  }
}

// Informative (non-failing) balance audit for lang/*.lang files.
// Warns whenever any language file misses keys present in en.lang or differs
// in entry count, listing missing keys so translators can spot gaps quickly.
static void testLangBalance() {
  namespace fs = std::filesystem;
  bc::LangTable en;
  if (!en.loadFile((fs::path(BLINDCRAFT_LANG_DIR) / "en.lang").string())) return;

  std::vector<fs::path> files;
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator(BLINDCRAFT_LANG_DIR, ec))
    if (entry.path().extension() == ".lang" && entry.path().stem() != "en")
      files.push_back(entry.path());
  std::sort(files.begin(), files.end());

  size_t balanced = 0;
  for (const auto& path : files) {
    bc::LangTable t;
    if (!t.loadFile(path.string())) continue;
    std::vector<std::string> missing;
    std::vector<std::string> extra;
    for (const auto& [k, v] : en.entries()) {
      (void)v;
      if (!t.has(k)) missing.push_back(k);
    }
    for (const auto& [k, v] : t.entries()) {
      (void)v;
      if (!en.has(k)) extra.push_back(k);
    }
    if (missing.empty() && extra.empty()) {
      ++balanced;
      continue;
    }
    const char* level = missing.empty() ? "INFO" : "WARN";
    std::printf("%s [lang balance] %s: %zu entries (en.lang has %zu), missing %zu, extra %zu\n",
                level, path.filename().string().c_str(), t.size(), en.size(), missing.size(), extra.size());
    for (size_t i = 0; i < missing.size() && i < 10; ++i)
      std::printf("  missing: %s\n", missing[i].c_str());
    if (missing.size() > 10)
      std::printf("  ... and %zu more missing keys\n", missing.size() - 10);
  }
  std::printf("INFO [lang balance] checked %zu language files against en.lang (%zu exact match)\n",
              files.size(), balanced);
}

// Informative (non-failing) balance audit for keymaps/*.keys files.
// Verifies en.keys matches built-in defaults and reports explicit coverage vs
// inherited keys for every other language keymap without failing the test run.
static void testKeyMapBalance() {
  namespace fs = std::filesystem;
  KeyMap defaults;
  defaults.loadDefaults();
  const auto defKeys = defaults.allActionKeys();

  KeyMap en;
  if (!en.loadFile((fs::path(BLINDCRAFT_KEYMAPS_DIR) / "en.keys").string())) return;
  const auto enKeys = en.allActionKeys();

  if (enKeys != defKeys) {
    size_t missing = 0, extra = 0;
    for (const auto& k : defKeys)
      if (!enKeys.count(k)) ++missing;
    for (const auto& k : enKeys)
      if (!defKeys.count(k)) ++extra;
    std::printf("WARN [keymap balance] en.keys: %zu entries (defaults have %zu), missing %zu, extra %zu\n",
                enKeys.size(), defKeys.size(), missing, extra);
  }

  std::vector<fs::path> files;
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator(BLINDCRAFT_KEYMAPS_DIR, ec))
    if (entry.path().extension() == ".keys" && entry.path().stem() != "en")
      files.push_back(entry.path());
  std::sort(files.begin(), files.end());

  size_t full = 0, inheriting = 0;
  for (const auto& path : files) {
    KeyMap km;
    if (!km.loadFile(path.string())) continue;
    const auto keys = km.allActionKeys();
    if (keys.empty()) {
      ++inheriting;
      std::printf("INFO [keymap balance] %s: 0 explicit overrides (inherits all %zu keys from en.keys)\n",
                  path.filename().string().c_str(), enKeys.size());
      continue;
    }
    std::vector<std::pair<std::string, std::string>> missing;
    std::vector<std::pair<std::string, std::string>> extra;
    for (const auto& k : enKeys)
      if (!keys.count(k)) missing.push_back(k);
    for (const auto& k : keys)
      if (!enKeys.count(k)) extra.push_back(k);
    if (missing.empty() && extra.empty()) {
      ++full;
      continue;
    }
    std::printf("WARN [keymap balance] %s: %zu entries (en.keys has %zu), missing %zu, extra %zu\n",
                path.filename().string().c_str(), keys.size(), enKeys.size(), missing.size(), extra.size());
    for (size_t i = 0; i < missing.size() && i < 10; ++i)
      std::printf("  missing: [%s] %s\n", missing[i].first.c_str(), missing[i].second.c_str());
    if (missing.size() > 10)
      std::printf("  ... and %zu more missing entries\n", missing.size() - 10);
    for (size_t i = 0; i < extra.size() && i < 10; ++i)
      std::printf("  extra: [%s] %s\n", extra[i].first.c_str(), extra[i].second.c_str());
    if (extra.size() > 10)
      std::printf("  ... and %zu more extra entries\n", extra.size() - 10);
  }
  std::printf("INFO [keymap balance] checked %zu keymap files against en.keys (%zu full parity, %zu pure inheritance)\n",
              files.size(), full, inheriting);
}

int main() {
  testText();
  testLang();
  testConfig();
  testDirection();
  testNames();
  testBatcher();
  testCmdLine();
  testSonify();
  testIso();
  testChk();
  testIni();
  testCrc32();
  testStarKey();
  testWav();
  testUnitSounds();
  testMapOverview();
  testMainExits();
  testKeyCombo();
  testKeyMap();
  testKeyMapFiles();
  testPlural();
  testLangFiles();
  testJournal();
  testMoveSound();
  testLangBalance();
  testKeyMapBalance();
  std::printf("%d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
