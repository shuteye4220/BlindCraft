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
#include <limits>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "core/ActionRegistry.h"
#include "core/ChatPending.h"
#include "core/ChkInfo.h"
#include "core/Triggers.h"
#include "core/CmdLine.h"
#include "core/Config.h"
#include "core/Direction.h"
#include "core/EventBatcher.h"
#include "core/GameSetupRules.h"
#include "core/Crc32.h"
#include "core/StarKey.h"
#include "core/Journal.h"
#include "core/KeyCombo.h"
#include "core/KeyMap.h"
#include "core/KeyPress.h"
#include "core/MapOverview.h"
#include "core/MenuCombo.h"
#include "core/MenuCursor.h"
#include "core/AutoMenuRecovery.h"
#include "core/MenuFocusAttempt.h"
#include "core/MenuHistory.h"
#include "core/MenuLayout.h"
#include "core/NativeKeyPolicy.h"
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
  CHECK_EQ(back.vk, bc::vkey::PageDown);
  CHECK(bc::KeyCombo::parse("Alt+F12", back));
  CHECK_EQ(back.vk, bc::vkey::F12);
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

  // Verify centralized key classification helpers owned by KeyCombo.
  CHECK(bc::isModifierKey(bc::vkey::Shift));
  CHECK(bc::isModifierKey(bc::vkey::LControl));
  CHECK(bc::isModifierKey(bc::vkey::RMenu));
  CHECK(bc::isModifierKey(bc::vkey::LWin));
  CHECK(bc::isModifierKey(bc::vkey::Capital));
  CHECK(!bc::isModifierKey('A'));
  CHECK(!bc::isModifierKey(bc::vkey::Escape));
  CHECK(!bc::isModifierKey(bc::vkey::F1));

  CHECK(bc::isOsAltReserved(bc::vkey::Tab));
  CHECK(bc::isOsAltReserved(bc::vkey::F4));
  CHECK(!bc::isOsAltReserved('A'));
  CHECK(!bc::isOsAltReserved(bc::vkey::F1));

  CHECK(bc::isClassicChatKey(bc::KeyCombo{bc::vkey::Return, false, true, false}));
  CHECK(!bc::isClassicChatKey(bc::KeyCombo{bc::vkey::Return, false, false, false}));
  CHECK(!bc::isClassicChatKey(bc::KeyCombo{bc::vkey::Return, true, true, false}));
  CHECK(!bc::isClassicChatKey(bc::KeyCombo{bc::vkey::Return, false, true, true}));
  CHECK(!bc::isClassicChatKey(bc::KeyCombo{'A', false, true, false}));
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

static void testGameSetupScreenTranslations() {
  const std::filesystem::path dir(BLINDCRAFT_LANG_DIR);
  const char* locales[] = {"en", "de_DE", "es_ES", "es_LA", "fr_FR", "it_IT", "ja_JP", "ko_KR",
                           "pl_PL", "pt_BR", "ru_RU", "zh_CN", "zh_TW"};
  const char* required[] = {
      "screen.Create", "screen.CreateMulti", "SCREEN_COMBO", "SCREEN_HELP_COMBO", "SCREEN_COMBO_FAILED",
      "SCREEN_HELP_FOCUS_PENDING", "SCREEN_FOCUS_UNAVAILABLE", "SCREEN_FIELD_GAME_TYPE",
      "SCREEN_FIELD_GAME_TYPE_EXTRA", "SCREEN_FIELD_PLAYER_SLOT", "SCREEN_FIELD_OWN_RACE",
      "SCREEN_FIELD_PLAYER_RACE", "SETUP_DESC_CUSTOM_UMS", "SETUP_DESC_HOST_TYPE",
      "SETUP_TYPE_NORMALIZED", "SETUP_EXTRA_NORMALIZED", "SETUP_AUTO_MENU_STALLED", "GM_STARCRAFT_MENU",
      "SCREEN_LOBBY_HISTORY", "SCREEN_HELP_LOBBY_HISTORY", "SCREEN_HELP_LOBBY_EDIT"};
  bc::LangTable en;
  CHECK(en.loadFile((dir / "en.lang").string()));
  for (std::string_view locale : locales) {
    bc::LangTable lang;
    CHECK(lang.loadFile((dir / (std::string(locale) + ".lang")).string()));
    const auto require = [&](const std::string& key) {
      const auto* text = lang.find(key);
      if (text && !text->empty()) return;
      std::printf("  %.*s missing or empty game setup screen key %s\n", static_cast<int>(locale.size()),
                  locale.data(), key.c_str());
      CHECK(false);
    };
    // testLangFiles checks placeholder parity for all entries that exist.
    for (const auto* key : required) require(key);
    if (locale == "es_ES" || locale == "es_LA") {
      for (const auto& entry : en.entries()) {
        const auto& key = entry.first;
        if (key.compare(0, 7, "SCREEN_") == 0 || key.compare(0, 7, "screen.") == 0) require(key);
      }
    }
  }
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

  // Extraction for KeyboardHook keeps the exact combinations.
  const auto alts = km.altKeyMasksInContext("quick.triggers");
  for (char vk : std::string("ANBV"))
    CHECK(alts[static_cast<unsigned char>(vk)] == altModifierBit(false, false));
  CHECK(alts['Z'] == 0);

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
    CHECK(content.find("Key bindings menu") != std::string::npos);
    CHECK(content.find("[classic]") != std::string::npos);
    CHECK(content.find("[classic.navigate]") != std::string::npos);
    CHECK(content.find("[classic.select]") != std::string::npos);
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

static void testKeyAlternatives() {
  auto combo = [](const char* name) {
    KeyCombo key;
    CHECK(KeyCombo::parse(name, key));
    return key;
  };
  constexpr const char* id = "units.square_both";
  const auto primary = combo("Shift+S"), alt = combo("Alt+S"), extra = combo("Ctrl+Alt+Q");
  const auto comma = combo("Comma");
  const std::vector<KeyCombo> standard{primary, alt};
  const std::vector<std::string> action{id};
  KeyMap base;
  base.loadDefaults();
  CHECK(base.keysFor(kContextRts, id) == standard);
  for (const KeyCombo& key : standard) {
    const auto names = base.actionsFor(kContextRts, key);
    CHECK(names == action);
    if (names == action) {
      const auto* info = actionByConfigKey(kContextRts, names.front());
      CHECK(info && info->id == ActionId::RtsUnitsSquareBoth);
    }
  }
  CHECK(base.actionsFor(kContextRts, combo("Ctrl+Alt+S")) == std::vector<std::string>{"units.all_both"});
  CHECK(base.actionsFor(kContextRts, combo("Ctrl+Shift+S")) == std::vector<std::string>{"units.all_both"});
  CHECK(base.actionsFor(kContextRts, combo("Shift+Alt+S")).empty());
  CHECK(base.altKeyMasksInContext(kContextRts)['S'] == (altModifierBit(false, false) | altModifierBit(true, false)));
  CHECK(base.actionsFor(kContextRts, combo("Shift+Alt+G")) == std::vector<std::string>{"order.repeat_queue"});
  CHECK(base.altKeyMasksInContext(kContextRts)['G'] == (altModifierBit(false, false) | altModifierBit(false, true)));
  const std::pair<const char*, std::pair<const char*, const char*>> kindMapPairs[] = {
      {"kind1.map", {"Ctrl+R", "Ctrl+F"}},       {"kind2.map", {"Ctrl+T", "Ctrl+G"}},
      {"kind3.map", {"Ctrl+Y", "Ctrl+H"}},       {"kind4.map", {"Ctrl+U", "Ctrl+J"}},
      {"kind5.map", {"Ctrl+I", "Ctrl+K"}},       {"kind6.map", {"Ctrl+O", "Ctrl+L"}},
      {"kind7.map", {"Ctrl+P", "Ctrl+Semicolon"}},
  };
  for (const auto& entry : kindMapPairs) {
    const std::vector<KeyCombo> expected{combo(entry.second.first), combo(entry.second.second)};
    CHECK(base.keysFor(kContextRts, entry.first) == expected);
  }

  // Defensive deduplication, vk == 0 filtering, and unbind() cleanup via public API.
  {
    KeyMap defensive;
    defensive.parse("[rts]\ntest.action = Shift+S, Shift+S, Alt+S\n");
    CHECK(defensive.keysFor(kContextRts, "test.action") == standard);
    defensive.replaceKey(kContextRts, "test.action", std::nullopt, KeyCombo{});
    defensive.replaceKey(kContextRts, "test.action", std::nullopt, primary);
    CHECK(defensive.keysFor(kContextRts, "test.action") == standard);
    CHECK(defensive.actionsFor(kContextRts, primary) == std::vector<std::string>{"test.action"});
    defensive.unbind(kContextRts, "test.action");
    CHECK(defensive.keysFor(kContextRts, "test.action").empty());
    CHECK(defensive.actionsFor(kContextRts, primary).empty());
    CHECK(defensive.actionsFor(kContextRts, alt).empty());
  }

  // An existing personal binding to the new default alias stays the latest
  // candidate for fixed-context dispatch.
  KeyMap existing = base;
  CHECK_EQ(existing.parse("[rts]\nunits.here = Alt+S\n"), size_t{1});
  const std::vector<std::string> candidates{id, "units.here"};
  CHECK(existing.actionsFor(kContextRts, alt) == candidates);

  KeyMap mine = base;
  CHECK_EQ(mine.parse("[rts]\nunits.square_both = Shift+S, Ctrl+Alt+Q, control+alt+q, Comma\n"), size_t{1});
  const std::vector<KeyCombo> customized{primary, extra, comma};
  CHECK(mine.keysFor(kContextRts, id) == customized);
  CHECK(mine.actionsFor(kContextRts, alt).empty());
  CHECK(mine.actionsFor(kContextRts, extra) == action);
  CHECK(mine.actionsFor(kContextRts, combo("Alt+Q")).empty());
  CHECK(mine.altKeyMasksInContext(kContextRts)['Q'] == altModifierBit(true, false));
  CHECK_EQ(mine.parse("[rts]\nunits.square_both = Shift+S, bogus\nunits.square_both = Alt+S,\n"), size_t{0});
  CHECK(mine.keysFor(kContextRts, id) == customized);

  const std::string changed = mine.overridesText(base);
  CHECK(changed.find("units.square_both = Shift+S, Ctrl+Alt+Q, Comma\n") != std::string::npos);
  KeyMap reloaded = base;
  CHECK_EQ(reloaded.parse(changed), size_t{1});
  CHECK(reloaded.keysFor(kContextRts, id) == customized);
  CHECK(reloaded.actionsFor(kContextRts, extra) == action);

  // The editor swaps just the conflicting shortcut and keeps the other ones.
  const auto letterS = combo("S");
  reloaded.replaceKey(kContextRts, id, extra, letterS);
  reloaded.replaceKey(kContextRts, "soldiers.square", letterS, extra);
  const std::vector<KeyCombo> swapped{primary, letterS, comma};
  CHECK(reloaded.keysFor(kContextRts, id) == swapped);
  CHECK(reloaded.actionsFor(kContextRts, letterS) == action);
  CHECK(reloaded.keyFor(kContextRts, "soldiers.square") == extra);

  CHECK_EQ(reloaded.parse("[rts]\nunits.square_both = Alt+S\n"), size_t{1});
  CHECK(reloaded.actionsFor(kContextRts, primary).empty());
  CHECK(reloaded.actionsFor(kContextRts, alt) == action);
  CHECK_EQ(reloaded.parse("[rts]\nunits.square_both = none\n"), size_t{1});
  CHECK(reloaded.keysFor(kContextRts, id).empty());
  CHECK(reloaded.actionsFor(kContextRts, alt).empty());
  CHECK(reloaded.overridesText(base).find("units.square_both = none\n") != std::string::npos);

  for (const char* context : {kContextRts, kContextClassic}) {
    KeyMap bound;
    for (bool ctrl : {false, true}) {
      for (bool shift : {false, true}) {
        bound.bind(context, "test", KeyCombo{'Q', ctrl, shift, true});
        const auto mask = bound.altKeyMasksInContext(context)['Q'];
        for (bool eventCtrl : {false, true})
          for (bool eventShift : {false, true})
            CHECK(((mask & altModifierBit(eventCtrl, eventShift)) != 0) ==
                  (ctrl == eventCtrl && shift == eventShift));
      }
    }
  }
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
        const auto keys = km.keysFor(g.context, act);
        if (keys.empty()) {
          std::printf("  %s [%s] %s missing key for %s\n", lang.c_str(), g.context, g.name, act);
          CHECK(false);
          continue;
        }
        for (const KeyCombo& k : keys) {
          if (!seen.insert(k.code()).second) {
            std::printf("  %s [%s] %s collision on %s for %s\n", lang.c_str(), g.context, g.name,
                        k.name().c_str(), act);
            CHECK(false);
          }
        }
      }
    }

    // Verify ActionRegistry completeness, zero collisions across active
    // combined context pairs, and zero reserved system keys for every language.
    auto checkNoCollisions = [&](const char* label, const std::vector<const char*>& contexts) {
      std::map<uint32_t, std::string> used;
      for (const char* ctx : contexts) {
        for (const ActionInfo* info : actionsInContext(ctx)) {
          const auto keys = km.keysFor(ctx, info->configKey);
          if (keys.empty()) {
            std::printf("  %s [%s] missing ActionRegistry key %s\n", lang.c_str(), ctx, info->configKey);
            CHECK(false);
            continue;
          }
          for (const KeyCombo& k : keys) {
            if (isReservedSystemKey(k)) {
              std::printf("  %s [%s] %s uses reserved system key %s\n", lang.c_str(), ctx, info->configKey,
                          k.name().c_str());
              CHECK(false);
            }
            auto it = used.find(k.code());
            if (it != used.end()) {
              std::printf("  %s (%s) collision on %s between %s and [%s] %s\n", lang.c_str(), label,
                          k.name().c_str(), it->second.c_str(), ctx, info->configKey);
              CHECK(false);
            } else {
              used.emplace(k.code(), std::string("[") + ctx + "] " + info->configKey);
            }
          }
        }
      }
    };
    checkNoCollisions("rts + quick.triggers", {kContextRts, kContextQuickTriggers});
    checkNoCollisions("classic + classic.navigate", {kContextClassic, kContextClassicNavigate});
    checkNoCollisions("classic + classic.select", {kContextClassic, kContextClassicSelect});
  }

  // Verify exact 1-to-1 parity (both action IDs and exact KeyCombos) between
  // KeyMap::loadDefaults() and keymaps/en.keys, and full coverage of ActionRegistry.
  KeyMap defaults;
  defaults.loadDefaults();
  KeyMap en;
  CHECK(en.loadFile((fs::path(BLINDCRAFT_KEYMAPS_DIR) / "en.keys").string()));
  CHECK(defaults.allActionKeys() == en.allActionKeys());
  CHECK(defaults.overridesText(en).empty());
  CHECK(en.overridesText(defaults).empty());

  // Every registered action in ActionRegistry must be present in loadDefaults()
  // and en.keys, parse cleanly round-trip, and never use a reserved system key.
  const auto& registered = allActions();
  CHECK_EQ(registered.size(), static_cast<size_t>(255));
  for (const ActionInfo& info : registered) {
    const auto defKeys = defaults.keysFor(info.context, info.configKey);
    const auto enKeys = en.keysFor(info.context, info.configKey);
    CHECK(!defKeys.empty());
    CHECK(defKeys == enKeys);
    for (const KeyCombo& defKey : defKeys) {
      CHECK(!isReservedSystemKey(defKey));
      KeyCombo roundTrip;
      CHECK(KeyCombo::parse(defKey.name(), roundTrip));
      CHECK(roundTrip == defKey);
    }
  }

  // Every action in the 5 fixed contexts of loadDefaults() must be registered
  // in ActionRegistry (catches typos or orphaned keys).
  for (const char* ctx :
       {kContextRts, kContextQuickTriggers, kContextClassic, kContextClassicNavigate, kContextClassicSelect}) {
    for (const std::string& act : defaults.actions(ctx)) {
      if (!actionByConfigKey(ctx, act)) {
        std::printf("  unregistered action in loadDefaults() [%s] %s\n", ctx, act.c_str());
        CHECK(false);
      }
    }
  }

  // Verify unified multi-shortcut actions and second-row Ctrl mirrors (Story 011).
  auto checkMulti = [&](const char* ctx, const char* act, std::initializer_list<const char*> expectedNames) {
    const auto got = defaults.keysFor(ctx, act);
    CHECK_EQ(got.size(), expectedNames.size());
    size_t idx = 0;
    for (const char* name : expectedNames) {
      if (idx < got.size()) CHECK_EQ(got[idx].name(), std::string(name));
      ++idx;
    }
  };
  checkMulti(kContextRts, "target.useful_prev", {"Ctrl+Shift+Tab"});
  checkMulti(kContextRts, "units.map_back", {"Ctrl+Shift+Q"});
  checkMulti(kContextRts, "buildings.production_back", {"Shift+W"});
  checkMulti(kContextRts, "buildings.idle_back", {"Alt+Shift+W"});
  checkMulti(kContextRts, "buildings.all_back", {"Ctrl+Shift+W"});
  checkMulti(kContextRts, "workers.idle", {"Alt+E", "Apostrophe"});
  checkMulti(kContextRts, "workers.idle_back", {"Alt+Shift+E", "Shift+Apostrophe"});
  checkMulti(kContextRts, "workers.all", {"Ctrl+E", "Ctrl+D"});
  checkMulti(kContextRts, "workers.all_idle", {"Ctrl+Alt+E", "Ctrl+Alt+D", "Ctrl+Apostrophe"});
  checkMulti(kContextRts, "info.repeat", {"F2", "F6"});
  checkMulti(kContextRts, "info.previous", {"F5", "Shift+F2"});
  checkMulti(kContextRts, "settings.volume_up", {"Home", "Keypad Plus"});
  checkMulti(kContextRts, "settings.volume_down", {"End", "Keypad Minus"});
  checkMulti(kContextRts, "kind1.map", {"Ctrl+R", "Ctrl+F"});
  checkMulti(kContextRts, "kind2.map", {"Ctrl+T", "Ctrl+G"});
  checkMulti(kContextRts, "kind3.map", {"Ctrl+Y", "Ctrl+H"});
  checkMulti(kContextRts, "kind4.map", {"Ctrl+U", "Ctrl+J"});
  checkMulti(kContextRts, "kind5.map", {"Ctrl+I", "Ctrl+K"});
  checkMulti(kContextRts, "kind6.map", {"Ctrl+O", "Ctrl+L"});
  checkMulti(kContextRts, "kind7.map", {"Ctrl+P", "Ctrl+Semicolon"});
  checkMulti(kContextClassic, "classic.help", {"F1", "H"});
  checkMulti(kContextClassic, "classic.pause", {"Pause", "Ctrl+Enter"});
  checkMulti(kContextClassic, "classic.faster", {"Ctrl+Equals", "Ctrl+Keypad Plus"});
  checkMulti(kContextClassic, "classic.slower", {"Ctrl+Minus", "Ctrl+Keypad Minus"});
}

// Verifies the declarative ActionRegistry catalog: exact per-context counts,
// ActionId and (context, configKey) uniqueness, case-insensitive lookups,
// reserved system-key rules, replay/follow metadata, and complete localization
// coverage (including placeholder parity and the KeyBindings UI keys across
// every shipped lang/*.lang file).
static void testActionRegistry() {
  namespace fs = std::filesystem;

  const auto& actions = allActions();
  CHECK_EQ(actions.size(), static_cast<size_t>(255));

  // Verify exact counts per fixed context and case-insensitive context lookup.
  const auto rtsActions = actionsInContext(kContextRts);
  const auto quickActions = actionsInContext(kContextQuickTriggers);
  const auto classicActions = actionsInContext(kContextClassic);
  const auto navActions = actionsInContext(kContextClassicNavigate);
  const auto selectActions = actionsInContext(kContextClassicSelect);

  CHECK_EQ(rtsActions.size(), static_cast<size_t>(150));
  CHECK_EQ(quickActions.size(), static_cast<size_t>(4));
  CHECK_EQ(classicActions.size(), static_cast<size_t>(77));
  CHECK_EQ(navActions.size(), static_cast<size_t>(18));
  CHECK_EQ(selectActions.size(), static_cast<size_t>(6));
  CHECK_EQ(rtsActions.size() + quickActions.size() + classicActions.size() + navActions.size() + selectActions.size(),
           actions.size());

  CHECK(actionsInContext("RTS") == rtsActions);
  CHECK(actionsInContext("Quick.Triggers") == quickActions);
  CHECK(actionsInContext("CLASSIC.NAVIGATE") == navActions);
  CHECK(actionsInContext("nonexistent.context").empty());
  CHECK(actionsInContext("").empty());

  // Verify structural invariants, uniqueness, and O(1) index consistency.
  std::set<uint16_t> seenIds;
  std::set<std::pair<std::string, std::string>> seenConfigKeys;
  for (const ActionInfo& info : actions) {
    CHECK(info.id != ActionId::None);
    CHECK(seenIds.insert(static_cast<uint16_t>(info.id)).second);
    CHECK(info.configKey != nullptr && info.configKey[0] != '\0');
    CHECK(info.context != nullptr && info.context[0] != '\0');
    CHECK(info.labelLangKey != nullptr && info.labelLangKey[0] != '\0');
    CHECK(info.labelArg != nullptr);
    CHECK(seenConfigKeys.emplace(toLower(info.context), toLower(info.configKey)).second);
    CHECK(actionById(info.id) == &info);
    CHECK(actionByConfigKey(info.context, info.configKey) == &info);
  }

  // Negative and case-insensitive lookup checks.
  CHECK(actionById(ActionId::None) == nullptr);
  CHECK(actionById(static_cast<ActionId>(0xFFFFu)) == nullptr);

  const ActionInfo* unitsHere = actionByConfigKey("RTS", "UNITS.HERE");
  CHECK(unitsHere != nullptr && unitsHere->id == ActionId::RtsUnitsHere);
  const ActionInfo* navNorth = actionByConfigKey("CLASSIC.NAVIGATE", "NAV.NORTH");
  CHECK(navNorth != nullptr && navNorth->id == ActionId::ClassicNavNorth);
  const ActionInfo* quickLayer = actionByConfigKey("Quick.Triggers", "LAYER.ACTIONS");
  CHECK(quickLayer != nullptr && quickLayer->id == ActionId::QuickLayerActions);
  const ActionInfo* classicToggle = actionByConfigKey("Classic", "CLASSIC.TOGGLE_MODE");
  CHECK(classicToggle != nullptr && classicToggle->id == ActionId::ClassicToggleMode);
  const ActionInfo* selectAdd = actionByConfigKey("CLASSIC.SELECT", "SELECT.ADD_CATEGORY");
  CHECK(selectAdd != nullptr && selectAdd->id == ActionId::ClassicSelectAddCategory);

  CHECK(actionByConfigKey(kContextRts, "does.not.exist") == nullptr);
  CHECK(actionByConfigKey("unknown", "units.here") == nullptr);
  CHECK(actionByConfigKey(kContextRts, "nav.north") == nullptr);
  CHECK(actionByConfigKey("", "") == nullptr);

  // Reserved system keys: verify exact contract of isReservedSystemKey().
  auto parseKey = [](const char* text) {
    KeyCombo combo;
    CHECK(KeyCombo::parse(text, combo));
    return combo;
  };

  // Single-key reservations are reserved regardless of modifier state.
  for (const char* reserved : {"F10", "F11", "F7", "Escape", "Ctrl+F10", "Shift+Escape", "Alt+F11", "Ctrl+Shift+F7"})
    CHECK(isReservedSystemKey(parseKey(reserved)));
  // PrintScreen (bc::vkey::Snapshot) has no textual keyName, test directly.
  CHECK(isReservedSystemKey(KeyCombo{bc::vkey::Snapshot, false, false, false}));
  CHECK(isReservedSystemKey(KeyCombo{bc::vkey::Snapshot, false, false, true}));

  // Alt+Tab, Alt+F4, Ctrl+Shift+F1, Ctrl+Shift+F2 (including extra modifiers).
  for (const char* reserved : {"Alt+Tab", "Alt+F4", "Ctrl+Alt+Tab", "Alt+Shift+F4", "Ctrl+Shift+F1", "Ctrl+Shift+F2",
                               "Ctrl+Alt+Shift+F1"})
    CHECK(isReservedSystemKey(parseKey(reserved)));

  // Normal gameplay shortcuts must never be flagged as reserved.
  for (const char* allowed : {"Q", "Tab", "F1", "F2", "F4", "Alt+A", "Alt+N", "Alt+B", "Alt+V", "Ctrl+F1", "Shift+F1",
                              "Alt+F1", "Shift+F2", "Ctrl+F2", "Ctrl+F4", "Ctrl+Tab", "Shift+Tab", "Ctrl+Shift+F12",
                              "Space", "Enter"})
    CHECK(!isReservedSystemKey(parseKey(allowed)));
  CHECK(!isReservedSystemKey(KeyCombo{}));

  // Declarative metadata spot-checks (replay safety and unit-follow interruption).
  auto checkMeta = [](ActionId id, bool expectedReplay, bool expectedBreaksFollow) {
    const ActionInfo* info = actionById(id);
    CHECK(info != nullptr);
    if (!info) return;
    CHECK_EQ(info->allowedInReplay, expectedReplay);
    CHECK_EQ(info->breaksFollow, expectedBreaksFollow);
  };
  checkMeta(ActionId::RtsOrderGo, false, false);
  checkMeta(ActionId::QuickLayerActions, false, false);
  checkMeta(ActionId::ClassicActionMenu, false, false);
  checkMeta(ActionId::RtsMapNorth, true, true);
  checkMeta(ActionId::RtsSettingsPause, true, false);
  checkMeta(ActionId::ClassicNavNorth, true, false);
  checkMeta(ActionId::ClassicPause, true, false);
  checkMeta(ActionId::RtsOrderNext, false, true);
  checkMeta(ActionId::RtsBuildFind, false, true);
  checkMeta(ActionId::RtsInfoStatusFollow, true, false);

  // Full localization integrity check against lang/en.lang: every action label
  // key (and translated labelArg) must exist, and {0} presence must match
  // whether labelArg is populated.
  LangTable en;
  CHECK(en.loadFile((fs::path(BLINDCRAFT_LANG_DIR) / "en.lang").string()));
  for (const ActionInfo& info : actions) {
    const std::string* label = en.find(info.labelLangKey);
    if (!label) {
      std::printf("  en.lang missing labelLangKey %s (for [%s] %s)\n", info.labelLangKey, info.context, info.configKey);
      CHECK(false);
      continue;
    }
    const bool hasPlaceholder = label->find("{0}") != std::string::npos;
    const bool hasArg = info.labelArg[0] != '\0';
    if (hasArg) {
      if (!hasPlaceholder) {
        std::printf("  en.lang key %s missing {0} placeholder for labelArg %s\n", info.labelLangKey, info.labelArg);
        CHECK(false);
      }
      if (info.labelArgIsLangKey && !en.has(info.labelArg)) {
        std::printf("  en.lang missing labelArg translation key %s (for [%s] %s)\n", info.labelArg, info.context,
                    info.configKey);
        CHECK(false);
      }
    } else if (hasPlaceholder) {
      std::printf("  en.lang key %s has unexpected {0} placeholder (empty labelArg for [%s] %s)\n", info.labelLangKey,
                  info.context, info.configKey);
      CHECK(false);
    }
  }

  // Verify the KeyBindings UI and new RTS action keys exist in en.lang and across all 13 lang/*.lang files.
  const char* const kNewKbKeys[] = {
      "KB_PAGE_NAVIGATE", "KB_PAGE_SELECT", "KB_CHANGE_KEY",       "KB_ADD_KEY",  "KB_CLEAR_KEYS",
      "KB_PRESS_ADD",     "KB_CLEARED",     "KB_ADDED",            "KB_SET_DISPLACED",
      "KB_S_ALL_BOTH",    "KB_REPEAT_ORDER_QUEUE", "KB_READ_FAILED", "QUICK_AMBIGUOUS",
      "KB_TARGET_USEFUL_PREV", "KB_Q_MAP_BACK", "KB_W_BACK", "KB_W_IDLE_BACK", "KB_W_ALL_BACK", "KB_E_IDLE_BACK",
  };
  for (const char* key : kNewKbKeys) CHECK(en.has(key));

  int langFilesChecked = 0;
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator(BLINDCRAFT_LANG_DIR, ec)) {
    if (entry.path().extension() != ".lang") continue;
    ++langFilesChecked;
    LangTable table;
    CHECK(table.loadFile(entry.path().string()));
    for (const char* key : kNewKbKeys) {
      if (!table.has(key)) {
        std::printf("  %s missing KeyBindings UI key %s\n", entry.path().filename().string().c_str(), key);
        CHECK(false);
      }
    }
  }
  CHECK(langFilesChecked >= 13);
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
// Verifies exact 1-to-1 parity between KeyMap::loadDefaults() and en.keys,
// and audits non-English keymaps section-by-section so sections intentionally
// omitted (inherited cleanly from en.keys) are reported as INFO while any
// touched section with missing or extra keys triggers a WARN.
static void testKeyMapBalance() {
  namespace fs = std::filesystem;
  KeyMap defaults;
  defaults.loadDefaults();
  const auto defKeys = defaults.allActionKeys();

  KeyMap en;
  if (!en.loadFile((fs::path(BLINDCRAFT_KEYMAPS_DIR) / "en.keys").string())) return;
  const auto enKeys = en.allActionKeys();

  if (enKeys != defKeys || !en.overridesText(defaults).empty()) {
    size_t missing = 0, extra = 0, diffKey = 0;
    for (const auto& k : defKeys) {
      if (!enKeys.count(k)) {
        ++missing;
      } else {
        if (defaults.keysFor(k.first, k.second) != en.keysFor(k.first, k.second)) ++diffKey;
      }
    }
    for (const auto& k : enKeys)
      if (!defKeys.count(k)) ++extra;
    std::printf("WARN [keymap balance] en.keys: %zu entries (defaults have %zu), missing %zu, extra %zu, diff %zu\n",
                enKeys.size(), defKeys.size(), missing, extra, diffKey);
  } else {
    std::printf("INFO [keymap balance] en.keys: %zu entries (exact 1-to-1 match with built-in defaults)\n",
                enKeys.size());
  }

  auto groupBySection = [](const std::set<std::pair<std::string, std::string>>& pairs) {
    std::map<std::string, std::set<std::string>> bySec;
    for (const auto& p : pairs) bySec[p.first].insert(p.second);
    return bySec;
  };
  auto joinSections = [](const std::vector<std::string>& secs) {
    std::string out;
    for (size_t i = 0; i < secs.size(); ++i) {
      if (i > 0) out += ", ";
      out += "[" + secs[i] + "]";
    }
    return out;
  };
  const auto enBySec = groupBySection(enKeys);

  std::vector<fs::path> files;
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator(BLINDCRAFT_KEYMAPS_DIR, ec))
    if (entry.path().extension() == ".keys" && entry.path().stem() != "en")
      files.push_back(entry.path());
  std::sort(files.begin(), files.end());

  size_t full = 0, cleanSectionOverrides = 0, inheriting = 0;
  for (const auto& path : files) {
    KeyMap km;
    if (!km.loadFile(path.string())) continue;
    const auto keys = km.allActionKeys();
    if (keys.empty()) {
      ++inheriting;
      std::printf("INFO [keymap balance] %s: 0 explicit overrides (inherits all %zu sections / %zu keys from en.keys)\n",
                  path.filename().string().c_str(), enBySec.size(), enKeys.size());
      continue;
    }

    const auto fileBySec = groupBySection(keys);
    std::vector<std::string> touchedSections;
    std::vector<std::string> inheritedSections;
    std::vector<std::pair<std::string, std::string>> missing;
    std::vector<std::pair<std::string, std::string>> extra;

    for (const auto& [sec, enActs] : enBySec) {
      auto it = fileBySec.find(sec);
      if (it == fileBySec.end()) {
        inheritedSections.push_back(sec);
        continue;
      }
      touchedSections.push_back(sec);
      for (const std::string& act : enActs)
        if (!it->second.count(act)) missing.emplace_back(sec, act);
      for (const std::string& act : it->second)
        if (!enActs.count(act)) extra.emplace_back(sec, act);
    }
    for (const auto& [sec, fileActs] : fileBySec) {
      if (enBySec.count(sec)) continue;
      touchedSections.push_back(sec);
      for (const std::string& act : fileActs) extra.emplace_back(sec, act);
    }

    if (missing.empty() && extra.empty()) {
      if (inheritedSections.empty()) {
        ++full;
        std::printf("INFO [keymap balance] %s: full parity (%zu entries across all %zu sections)\n",
                    path.filename().string().c_str(), keys.size(), enBySec.size());
      } else {
        ++cleanSectionOverrides;
        std::printf("INFO [keymap balance] %s: %zu explicit entries in %s; inherits %s from en.keys\n",
                    path.filename().string().c_str(), keys.size(), joinSections(touchedSections).c_str(),
                    joinSections(inheritedSections).c_str());
      }
      continue;
    }

    std::printf("WARN [keymap balance] %s: %zu explicit entries in %zu touched section(s), missing %zu, extra %zu "
                "(inherits %zu untouched section(s) from en.keys)\n",
                path.filename().string().c_str(), keys.size(), touchedSections.size(), missing.size(),
                extra.size(), inheritedSections.size());
    for (size_t i = 0; i < missing.size() && i < 10; ++i)
      std::printf("  missing: [%s] %s\n", missing[i].first.c_str(), missing[i].second.c_str());
    if (missing.size() > 10)
      std::printf("  ... and %zu more missing entries\n", missing.size() - 10);
    for (size_t i = 0; i < extra.size() && i < 10; ++i)
      std::printf("  extra: [%s] %s\n", extra[i].first.c_str(), extra[i].second.c_str());
    if (extra.size() > 10)
      std::printf("  ... and %zu more extra entries\n", extra.size() - 10);
  }
  std::printf("INFO [keymap balance] checked %zu keymap files against en.keys "
              "(%zu full parity, %zu clean section overrides, %zu pure inheritance)\n",
              files.size(), full, cleanSectionOverrides, inheriting);
}

void testKeyOverrides() {
  using bc::KeyMap;
  KeyMap base;
  base.parse("[rts]\nunits.here = Q\nunits.map = Ctrl+Q\n[quick.build]\nbuild.terran_barracks = B\n");
  KeyMap mine = base;
  CHECK(mine.overridesText(base).empty());  // nothing changed, nothing written
  bc::KeyCombo k;
  CHECK(bc::KeyCombo::parse("Ctrl+Q", k));
  mine.bind("rts", "units.here", k);
  mine.unbind("rts", "units.map");
  CHECK(bc::KeyCombo::parse("X", k));
  mine.bind("quick.build", "build.terran_bunker", k);
  const std::string text = mine.overridesText(base);
  CHECK(text.find("[rts]\nunits.here = Ctrl+Q\nunits.map = none\n") != std::string::npos);
  CHECK(text.find("[quick.build]\nbuild.terran_bunker = X\n") != std::string::npos);
  CHECK(text.find("barracks") == std::string::npos);
  // Written out and read back over the base, it gives the same keys.
  KeyMap again = base;
  again.parse(text);
  CHECK(again.overridesText(mine).empty());
  CHECK(mine.overridesText(again).empty());
  const auto ids = mine.actions("rts");
  CHECK(ids.size() == 1 && ids[0] == "units.here");
  KeyMap merged;
  merged.merge(mine);
  CHECK(merged.keyFor("quick.build", "build.terran_bunker").has_value());
  CHECK(KeyMap::userKeysFile("keys", "en") == "keys/en.ini");
  CHECK(KeyMap::userKeysFile("keys", "../x").empty());
  CHECK(KeyMap::userFileHeader("English").find("for English") != std::string::npos);
}

// A small scenario.chk with one trigger: "when you have 3 Supply Depots and
// switch 5 is set, show this text and win".
static void testTriggers() {
  auto le32 = [](std::string& d, uint32_t v) {
    for (int i = 0; i < 4; ++i) d.push_back(static_cast<char>((v >> (8 * i)) & 0xFF));
  };
  auto section = [&](const char* tag, const std::string& body) {
    std::string d(tag, 4);
    le32(d, static_cast<uint32_t>(body.size()));
    return d + body;
  };
  // STR: 2 strings; offsets after the 2-byte count and 2 offsets.
  std::string str;
  const std::string s1 = "Mine\x04rals", s2 = "TIP\r\nAfter receiving a transmission";
  str.push_back(2);
  str.push_back(0);
  const uint16_t o1 = 6, o2 = static_cast<uint16_t>(6 + s1.size() + 1);
  str.push_back(static_cast<char>(o1)); str.push_back(0);
  str.push_back(static_cast<char>(o2)); str.push_back(0);
  str += s1 + '\0' + s2 + '\0';
  std::string mrgn;
  le32(mrgn, 64); le32(mrgn, 96); le32(mrgn, 128); le32(mrgn, 160);
  mrgn.push_back(1); mrgn.push_back(0); mrgn.push_back(0); mrgn.push_back(0);
  std::string forc(8, '\0');
  forc[1] = 2;
  std::string trig(2400, '\0');
  auto put32 = [&](size_t at, uint32_t v) { for (int i = 0; i < 4; ++i) trig[at + i] = static_cast<char>((v >> (8 * i)) & 0xFF); };
  // condition 0: Command, current player, 3 Supply Depots (unit 109), at least
  put32(4, 13); put32(8, 3); trig[12] = 109; trig[14] = 0; trig[15] = 2;
  // condition 1: switch 5 set
  trig[20 + 14] = 2; trig[20 + 15] = 11; trig[20 + 16] = 5;
  // condition 2: disabled Never (skipped)
  trig[40 + 15] = 23; trig[40 + 17] = 0x02;
  // action 0: display text string 2; action 1: victory
  put32(320 + 4, 2); trig[320 + 26] = 9;
  trig[352 + 26] = 1;
  trig[2372 + 18 + 2] = 1;  // runs for force 3
  const std::string chk = section("VER ", std::string("\xCD\x00", 2)) + section("STR ", str) +
                          section("MRGN", mrgn) + section("FORC", forc) + section("TRIG", trig) +
                          section("TRIG", std::string(10, '\0'));  // a stray piece: ignored
  const bc::MissionScript m = bc::parseMissionScript(chk);
  CHECK(m.triggers.size() == 1);
  if (m.triggers.size() != 1) return;
  const bc::Trigger& t = m.triggers[0];
  CHECK(t.conditions.size() == 2);
  CHECK(t.conditions[0].type == bc::CondType::Command && t.conditions[0].unit == 109 && t.conditions[0].number == 3);
  CHECK(t.conditions[1].type == bc::CondType::Switch && t.conditions[1].resource == 5);
  CHECK(t.actions.size() == 2 && t.actions[0].type == bc::ActType::DisplayText && t.actions[1].type == bc::ActType::Victory);
  CHECK(m.runsFor(t, 1) && !m.runsFor(t, 0) && !m.runsFor(t, 12) && !m.runsFor(t, -1));
  CHECK(m.groupHas(bc::PlayerGroup::CurrentPlayer, 0) && m.groupHas(1, 1) && !m.groupHas(2, 1));
  CHECK(m.groupHas(bc::PlayerGroup::Force1 + 2, 1) && !m.groupHas(bc::PlayerGroup::Force1, 1));
  CHECK(m.locations.size() == 1 && m.locations[0].left == 64 && m.locations[0].bottom == 160 && m.locations[0].name == 1);
  CHECK(m.string(2) == s2 && m.string(1) == s1 && m.string(0).empty() && m.string(3).empty());
  CHECK(bc::matchKey("TIP\nAfter, receiving!") == "tipafterreceiving");
  CHECK(bc::matchKey(m.string(2)).find(bc::matchKey("after receiving a")) != std::string::npos);
  CHECK(std::string(bc::condTypeName(250)) == "Unknown" && std::string(bc::actTypeName(1)) == "Victory");
  // Truncated and garbage input must not crash or read past the end.
  for (size_t cut = 0; cut < chk.size(); cut += 97) (void)bc::parseMissionScript(chk.substr(0, cut));
  bc::MissionScript bad;
  bad.str = std::string("\xFF\xFF\xF0\xFF", 4);
  CHECK(bad.string(1).empty() && bad.string(65535).empty());
}

void testKeyRegressionPolicies() {
  using bc::KeyCombo;
  using bc::KeyMap;
  using bc::KeyPresses;
  using Repeat = KeyPresses::Repeat;
  constexpr auto m = static_cast<uint8_t>('M');
  const KeyCombo altM{m, false, false, true}, plainM{m}, ctrlAltM{m, true, false, true};
  KeyPresses held;
  CHECK(held.repeat(m, altM.code(), 1, true) == Repeat::Fresh);
  held.begin(m, true, true, altM.code(), 1);
  CHECK(held.repeat(m, altM.code(), 1, true) == Repeat::Dispatch);
  CHECK(held.repeat(m, plainM.code(), 1, true) == Repeat::Suppress);
  CHECK(held.repeat(m, altM.code(), 1, true) == Repeat::Suppress);
  CHECK(held.release(m));
  held.begin(m, true, true, altM.code(), 1);
  CHECK(held.repeat(m, ctrlAltM.code(), 1, true) == Repeat::Suppress);
  CHECK(held.release(m));
  held.begin(m, true, true, plainM.code(), 1);
  CHECK(held.repeat(m, plainM.code(), 2, true) == Repeat::Suppress);
  CHECK(held.release(m));
  held.begin(m, false, false, plainM.code(), 1);
  CHECK(held.repeat(m, altM.code(), 2, true) == Repeat::Pass);
  CHECK(!held.release(m));

  KeyMap base, mine;
  const KeyCombo a{'A'}, b{'B'}, c{'C'};
  base.parse("[classic]\nalpha = A\nzeta = B\n[quick.actions]\nact.stop = C\n");
  mine = base;
  KeyMap::ActionKeys personal;
  mine.parse("[classic]\nzeta = A\nalpha = A\n[unbound]\nkeep = none\n", &personal);
  CHECK(mine.actionsFor("classic", a) == (std::vector<std::string>{"zeta", "alpha"}));
  auto reloaded = base;
  reloaded.parse(mine.overridesText(base));
  CHECK(reloaded.actionsFor("classic", a) == mine.actionsFor("classic", a));
  CHECK(mine.overridesText(base, personal).find("keep = none") != std::string::npos);
  mine.parse("[classic]\nowner = B\n");
  const auto displaced = mine.rebind("classic", "owner", b, a);
  CHECK(displaced.size() == 2);
  CHECK(mine.actionsFor("classic", b) == std::vector<std::string>{"alpha"});
  CHECK(mine.actionsFor("classic", a) == std::vector<std::string>{"owner"});
  mine.parse("[classic.navigate]\nnav = A\n[classic.select]\nsel = A\n");
  mine.bind("classic", "owner", c);
  CHECK(mine.rebind("classic", "owner", c, a).size() == 2);
  CHECK(mine.keyFor("classic.navigate", "nav") == c);
  CHECK(mine.keyFor("classic.select", "sel") == c);
  CHECK(mine.rebind("quick.actions", "act.hold", std::nullopt, c).empty());
  const auto wanted = mine.actionsFor("quick.actions", c);
  CHECK(wanted.size() == 2);
  CHECK(bc::matchQuickOrder(wanted, {"act.hold"}).index == 0);
  CHECK(!bc::matchQuickOrder(wanted, {"act.stop", "act.stop"}).ambiguous);
  CHECK(bc::matchQuickOrder(wanted, {"act.stop", "act.hold"}).ambiguous);
  CHECK(bc::matchQuickOrder(wanted, {"act.move"}).index == 1);

  base.loadDefaults();
  mine = base;
  personal.clear();
  mine.parse("[rts]\nunits.square_both = none\n", &personal);
  CHECK(mine.migrateLegacyRts("Ctrl+Q=Q;Q=Ctrl+Q", base, personal));
  CHECK(mine.keyFor("rts", "units.here") == (KeyCombo{'Q', true}));
  CHECK(mine.keyFor("rts", "units.map") == (KeyCombo{'Q'}));
  CHECK(!mine.keyFor("rts", "units.square_both"));
  reloaded = base;
  reloaded.parse(mine.overridesText(base, personal), &personal);
  CHECK(reloaded.migrateLegacyRts("Ctrl+Q=Q;Q=Ctrl+Q", base, personal));
  CHECK(reloaded.overridesText(mine).empty());
  mine = base;
  personal.clear();
  mine.parse("[rts]\nunits.here = none\n", &personal);
  const auto before = mine.overridesText(base, personal);
  CHECK(!mine.migrateLegacyRts("Ctrl+Q=Q;Q=Ctrl+Q", base, personal));
  CHECK(!mine.migrateLegacyRts("Ctrl+Q=Q;invalid", base, personal));
  CHECK(mine.overridesText(base, personal) == before);
}

void testPersonalKeyFileSafety() {
  namespace fs = std::filesystem;
  using bc::KeyMap;
  using Status = KeyMap::FileSnapshot::Status;
  const auto dir = fs::temp_directory_path() / "blindcraft-key-file-safety";
  fs::remove_all(dir);
  const auto file = dir / "keys.ini";
  const auto path = file.u8string();
  auto loaded = KeyMap::readFile(path);
  CHECK(loaded.status == Status::Missing);
  CHECK(KeyMap::savePersonalFile(path, loaded, "[classic]\nfirst = A\n"));
  CHECK(loaded.status == Status::Read);
  CHECK(KeyMap::savePersonalFile(path, loaded, "[classic]\nfirst = B\n"));

  const auto overwrite = [&](const std::string& text) {
    std::ofstream f(file, std::ios::binary | std::ios::trunc);
    f.write(text.data(), static_cast<std::streamsize>(text.size()));
  };
  overwrite("external edit");
  CHECK(!KeyMap::savePersonalFile(path, loaded, "not allowed"));
  CHECK(KeyMap::readFile(path).text == "external edit");
  const std::string oversized(512 * 1024 + 1, 'x');
  overwrite(oversized);
  loaded = KeyMap::readFile(path);
  CHECK(loaded.status == Status::Error);
  CHECK(!KeyMap::savePersonalFile(path, loaded, "not allowed"));
  CHECK(!KeyMap::ensureUserKeysFile(path));
  {
    std::ifstream f(file, std::ios::binary);
    CHECK(std::string(std::istreambuf_iterator<char>(f), {}) == oversized);
  }
  // A file that was unreadable at load time is protected even if it becomes
  // readable before the editor attempts to replace it.
  overwrite("recovered personal file");
  CHECK(!KeyMap::savePersonalFile(path, loaded, "not allowed"));
  CHECK(KeyMap::readFile(path).text == "recovered personal file");
  CHECK(KeyMap::readFile(dir.u8string()).status == Status::Error);
  fs::remove_all(dir);
}

// Regression tests for the Sound RTS F7 pending-chat confirmation state machine
// (focus check before Enter, StarCraft memory verification, timeout, Escape,
// focus loss, and match exit).
void testPendingChatOpener() {
  using bc::PendingChatOpener;
  using D = PendingChatOpener::Decision;

  PendingChatOpener opener(1000);
  CHECK(!opener.active());
  CHECK(opener.poll(100, true, true, true, true) == D::None);

  // Focus lost before Enter: never send Enter, never confirm open.
  CHECK(opener.begin(1000, false, false) == D::Cancel);
  CHECK(!opener.active());

  // Unreadable StarCraft memory (std::nullopt): cannot verify chat opened.
  CHECK(opener.begin(1000, true, std::nullopt) == D::Cancel);
  CHECK(!opener.active());

  // Chat already open in StarCraft: confirm without sending Enter (which would close it).
  CHECK(opener.begin(1000, true, true) == D::ConfirmOpen);
  CHECK(!opener.active());

  // Normal path: Enter sent -> wait while false -> confirm when StarCraft sets 0x0068C144 != 0.
  CHECK(opener.begin(2000, true, false) == D::SendEnter);
  CHECK(opener.active());
  CHECK(opener.poll(2050, true, true, true, false) == D::None);
  CHECK(opener.active());
  CHECK(opener.poll(2100, true, true, true, true) == D::ConfirmOpen);
  CHECK(!opener.active());

  // Timeout without confirmation: cancel without announcing CHAT_OPEN.
  CHECK(opener.begin(3000, true, false) == D::SendEnter);
  CHECK(opener.poll(3999, true, true, true, false) == D::None);
  CHECK(opener.poll(4000, true, true, true, false) == D::Cancel);
  CHECK(!opener.active());

  // Focus lost after Enter while waiting: cancel immediately.
  CHECK(opener.begin(5000, true, false) == D::SendEnter);
  CHECK(opener.poll(5050, true, true, false, false) == D::Cancel);
  CHECK(!opener.active());

  // Match ended while waiting: cancel immediately.
  CHECK(opener.begin(6000, true, false) == D::SendEnter);
  CHECK(opener.poll(6050, false, true, true, false) == D::Cancel);
  CHECK(!opener.active());

  // Hook cancelled pending (e.g. player pressed Escape): abort cleanly.
  CHECK(opener.begin(7000, true, false) == D::SendEnter);
  CHECK(opener.poll(7050, true, false, true, true) == D::Cancel);
  CHECK(!opener.active());

  // Memory becomes unreadable mid-wait: cancel rather than assuming open.
  CHECK(opener.begin(8000, true, false) == D::SendEnter);
  CHECK(opener.poll(8050, true, true, true, std::nullopt) == D::Cancel);
  CHECK(!opener.active());
}

static void testGameSetupRules() {
  using namespace GameSetupRules;
  const auto custom = allowedTypes(Mode::Custom);
  const auto host = allowedTypes(Mode::Host);
  CHECK((custom == std::vector<std::string_view>{"MELEE", "FREE_FOR_ALL", "USE_MAP_SETTINGS"}));
  CHECK((host == std::vector<std::string_view>{"MELEE", "FREE_FOR_ALL", "ONE_ON_ONE", "USE_MAP_SETTINGS",
                                               "TOP_VS_BOTTOM", "TEAM_MELEE"}));
  for (const auto type : host) {
    const auto lan = normalize(Mode::Host, type, "");
    CHECK(lan.gameType == type && lan.gameTypeExtra.empty() && !lan.typeCorrected && !lan.extraCorrected);
    const auto solo = normalize(Mode::Custom, type, "legacy");
    const bool valid = std::find(custom.begin(), custom.end(), type) != custom.end();
    CHECK(solo.gameType == (valid ? type : "MELEE") && solo.typeCorrected == !valid);
    CHECK(solo.gameTypeExtra.empty() && solo.extraCorrected);
  }
  for (const auto mode : {Mode::Custom, Mode::Host}) {
    for (const auto* type : {"", "melee", "UNKNOWN"}) {
      const auto fallback = normalize(mode, type, "2", "2");
      CHECK(fallback.gameType == "MELEE" && fallback.typeCorrected);
      CHECK(fallback.gameTypeExtra.empty() && fallback.extraCorrected);
    }
    const auto empty = normalize(mode, "", "");
    CHECK(empty.typeCorrected && !empty.extraCorrected);
  }
  const auto staleSplit = normalize(Mode::Host, "TOP_VS_BOTTOM", "1 vs 1");
  CHECK(!staleSplit.typeCorrected && staleSplit.extraCorrected && staleSplit.gameTypeExtra.empty());
  const auto otherMap = normalize(Mode::Host, "TOP_VS_BOTTOM", "1 vs 1", "2 vs 2");
  CHECK(otherMap.extraCorrected && otherMap.gameTypeExtra.empty());
  const auto split = normalize(Mode::Host, "TOP_VS_BOTTOM", "2 vs 2", "2 vs 2");
  CHECK(!split.typeCorrected && !split.extraCorrected && split.gameTypeExtra == "2 vs 2");
  const auto teams = normalize(Mode::Host, "TEAM_MELEE", "3", "3");
  CHECK(!teams.extraCorrected && teams.gameTypeExtra == "3");
  CHECK(normalize(Mode::Host, "TEAM_MELEE", "3").gameTypeExtra.empty());
  CHECK(normalize(Mode::Host, "MELEE", "3", "3").gameTypeExtra.empty());
  CHECK(normalize(Mode::Custom, "MELEE", "3", "3").gameTypeExtra.empty());
}

static void testMenuLayout() {
  const auto usable = [](size_t i) { return i != 1 && i != 3; };
  const int forwardTwice[] = {1, 1}, mixed[] = {1, -1}, backwardsTwice[] = {-1, -1};
  CHECK(bc::moveCursor(5, 0, forwardTwice, usable).index == 4);
  CHECK(bc::moveCursor(5, 0, mixed, usable).index == 0);
  CHECK(bc::moveCursor(5, 0, backwardsTwice, usable).index == 2);
  const auto wrapped = bc::moveCursor(5, 2, forwardTwice, usable);
  CHECK(wrapped.index == 0 && wrapped.wrapped);
  using namespace MenuLayout;
  // Unified StarCraft 1.16.1 native screen schema helpers.
  CHECK(campaignButton(0) == 0 && campaignButton(7) == 0);
  CHECK(campaignButton(1) == 7 && campaignButton(3) == 6 && campaignButton(6) == 8);
  CHECK(campaignOf(bc::Screen::Campaign, 7) == 1 && campaignOf(bc::Screen::Campaign, 8) == 2 &&
        campaignOf(bc::Screen::Campaign, 6) == 3);
  CHECK(campaignOf(bc::Screen::ExpansionCampaign, 6) == 4 && campaignOf(bc::Screen::ExpansionCampaign, 7) == 5 &&
        campaignOf(bc::Screen::ExpansionCampaign, 8) == 6);
  CHECK(campaignOf(bc::Screen::Campaign, 10) == 0);
  CHECK(isBriefingScreen(bc::Screen::BriefingTerran) && isBriefingScreen(bc::Screen::BriefingZerg) &&
        isBriefingScreen(bc::Screen::BriefingProtoss) && !isBriefingScreen(bc::Screen::Create));
  CHECK(isCreateScreen(bc::Screen::Create, "") && isCreateScreen(bc::Screen::CreateMulti, "") &&
        isCreateScreen(bc::Screen::Unknown, kCreateDialog) && isCreateScreen(bc::Screen::Unknown, kCreateMultiDialog) &&
        !isCreateScreen(bc::Screen::Lobby, kLobby));
  CHECK(isLobbyScreen(bc::Screen::Lobby, kLobby) && !isLobbyScreen(bc::Screen::Create, kLobby));
  CHECK(isInMatchHudDialog("StatData") && isInMatchHudDialog("Minimap") && isInMatchHudDialog("TextBox") &&
        !isInMatchHudDialog("MainMenu") && !isInMatchHudDialog("Create"));
  const auto mid = rectCenter({100, 40, 300, 90});
  CHECK(mid && mid->x == 200 && mid->y == 65);
  CHECK(!rectCenter({300, 40, 100, 90}));
  Rows rows{{100, 40, 300, 90}, 0, 10, 5, 12};
  const auto first = rowCenter(rows, 0);
  CHECK(first && first->x == 200 && first->y == 45);
  const auto last = rowCenter(rows, 4);
  CHECK(last && last->x == 200 && last->y == 85);
  CHECK(!rowCenter(rows, -1));
  CHECK(!rowCenter(rows, 5));

  rows.firstShown = 9;
  CHECK(!rowCenter(rows, 8));
  const auto scrolled = rowCenter(rows, 11);
  CHECK(scrolled && scrolled->x == 200 && scrolled->y == 65);
  CHECK(!rowCenter(rows, 12));  // within the viewport but past the entries
  CHECK(!rowCenter({{100, 40, 300, 61}, 0, 10, 5, 12}, 2));  // row exceeds the list's height
  CHECK(!rowCenter({{100, 40, 300, 90}, -1, 10, 5, 12}, 0));
  CHECK(!rowCenter({{100, 40, 300, 90}, 0, 0, 5, 12}, 0));
  CHECK(!rowCenter({{100, 40, 300, 90}, 0, 10, 0, 12}, 0));
  CHECK(!rowCenter({{300, 40, 100, 90}, 0, 10, 5, 12}, 0));
  CHECK(!rowCenter({{640, 0, 650, 10}, 0, 10, 1, 1}, 0));
  CHECK(!rowCenter({{0, -10, 10, 0}, 0, 10, 1, 1}, 0));
  CHECK(!rowCenter({{0, 480, 10, 481}, 0, 1, 1, 1}, 0));
  const auto edge = rowCenter({{639, 479, 640, 480}, 0, 1, 1, 1}, 0);
  CHECK(edge && edge->x == 639 && edge->y == 479);
  const int max = std::numeric_limits<int>::max();
  CHECK(!rowCenter({{0, 0, 640, 480}, 0, max, max, max}, max - 1));

  const Rect control{100, 100, 180, 120};
  const std::vector<StaticLabel> labels = {{{35, 101, 80, 118}, "Farther left"},
                                           {{20, 76, 98, 98}, "Wrong column"},
                                           {{100, 55, 180, 68}, "Farther above"},
                                           {{60, 100, 94, 120}, "Nearest left"},
                                           {{103, 84, 170, 92}, "Above"},
                                           {{90, 99, 99, 120}, " \t"}};
  const auto game = labelFor(DialogKind::CreateGame, 17, control, labels);
  CHECK(game && game->key == "SCREEN_FIELD_GAME_TYPE" && game->player == 0 && game->text.empty());
  const auto extra = labelFor(DialogKind::CreateGame, 18, control, {});
  CHECK(extra && extra->key == "SCREEN_FIELD_GAME_TYPE_EXTRA");
  const auto ownRace = labelFor(DialogKind::CreateGame, 28, control, {});
  CHECK(ownRace && ownRace->key == "SCREEN_FIELD_OWN_RACE" && ownRace->player == 0);
  for (int player = 2; player <= 8; ++player) {
    const auto slot = labelFor(DialogKind::CreateGame, 19 + player, control, {});
    CHECK(slot && slot->key == "SCREEN_FIELD_PLAYER_SLOT" && slot->player == player);
    const auto race = labelFor(DialogKind::CreateGame, 27 + player, control, {});
    CHECK(race && race->key == "SCREEN_FIELD_PLAYER_RACE" && race->player == player);
  }
  CHECK(!labelFor(DialogKind::CreateGame, 20, control, {}));
  CHECK(!labelFor(DialogKind::CreateGame, 36, control, {}));
  const auto nearest = labelFor(DialogKind::Other, 17, control, labels);
  CHECK(nearest && nearest->text == "Nearest left" && nearest->key.empty());
  // Returned text is usable even after the native dialog snapshot is gone.
  const auto above = labelFor(DialogKind::Other, 1, control, {{{103, 84, 170, 92}, std::string("Above")}});
  CHECK(above && above->text == "Above");
  CHECK(!labelFor(DialogKind::Other, 17, control, {{{0, 100, 10, 120}, "Too far"}}));
  CHECK(!labelFor(DialogKind::Other, 17, control, {{{101, 121, 180, 129}, "Below"}}));
  CHECK(!labelFor(DialogKind::Other, 17, control, {{{-10, 101, 99, 120}, "Off screen"}}));
  CHECK(!labelFor(DialogKind::Other, 17, {100, 100, 100, 120}, labels));
}

static void testMenuCombo() {
  using Action = MenuCombo::Action;
  using namespace MenuLayout;
  const auto down = rowCenter({comboEntries({100, 100, 200, 160}, 20, false), 0, 20, 2, 2}, 0);
  const auto up = rowCenter({comboEntries({100, 100, 200, 160}, 20, true), 0, 20, 2, 2}, 1);
  CHECK(down && down->y == 130);
  CHECK(up && up->y == 130);
  CHECK(!rowCenter({comboEntries({100, 100, 200, 120}, 20, false), 0, 20, 1, 2}, 0));
  const auto scrollUp = comboScrollPoint({100, 100, 200, 160}, 20, false, true);
  const auto scrollDown = comboScrollPoint({100, 100, 200, 160}, 20, true, false);
  CHECK(scrollUp && scrollUp->y == 119);
  CHECK(scrollDown && scrollDown->y == 160);
  CHECK(!comboScrollPoint({100, 0, 200, 60}, 20, true, true));
  CHECK(!comboScrollPoint({100, 420, 200, 480}, 20, false, false));

  const MenuCombo::Popup visible{0, 4, 4, 0, true};
  MenuCombo direct(2, 0, 100);
  CHECK(direct.observe(120, 0, {}) == Action::Wait);  // parent still present, no popup yet
  CHECK(direct.observe(190, {}, visible) == Action::Move);
  CHECK(direct.observe(200, {}, visible) == Action::Wait);  // not highlighted yet
  CHECK(direct.observe(220, {}, MenuCombo::Popup{0, 4, 4, 2, true}) == Action::Release);
  CHECK(!direct.closing());
  direct.released();
  CHECK(direct.closing());
  direct.cancel();  // too late: the release is already in StarCraft's queue
  CHECK(direct.destination() == 2);
  CHECK(direct.observe(230, {}, visible) == Action::Wait);  // don't release twice
  CHECK(direct.observe(250, {}, {}) == Action::Wait);  // short gap before parent is seen
  CHECK(direct.observe(260, 0, {}) == Action::Wait);  // lobby closed before applying the change
  CHECK(direct.observe(270, -1, {}) == Action::Wait);  // no committed value for a frame
  CHECK(direct.observe(280, 2, {}) == Action::Done);

  MenuCombo scrolling(4, 0, 100);
  CHECK(scrolling.observe(190, {}, MenuCombo::Popup{0, 2, 6, 0, false}) == Action::ScrollDown);
  CHECK(scrolling.observe(210, {}, MenuCombo::Popup{0, 2, 6, 1, false}) == Action::Wait);
  CHECK(scrolling.observe(250, {}, MenuCombo::Popup{2, 2, 6, 3, false}) == Action::ScrollDown);
  CHECK(scrolling.observe(300, {}, MenuCombo::Popup{4, 2, 6, 5, false}) == Action::Wait);  // unsafe geometry
  CHECK(scrolling.observe(320, {}, MenuCombo::Popup{4, 2, 6, 5, true}) == Action::Move);
  CHECK(scrolling.observe(350, {}, MenuCombo::Popup{4, 2, 6, 4, true}) == Action::Release);
  scrolling.released();
  CHECK(scrolling.observe(400, 3, {}) == Action::Wait);
  CHECK(scrolling.observe(1600, 3, {}) == Action::Failed);  // game never applied the requested row

  MenuCombo backwards(0, 4, 100);
  CHECK(backwards.observe(190, {}, MenuCombo::Popup{3, 2, 6, 4, false}) == Action::ScrollUp);
  CHECK(backwards.observe(210, {}, MenuCombo::Popup{0, 2, 6, 1, true}) == Action::Move);
  backwards.cancel();  // a pointer move toward the target may already be queued
  CHECK(backwards.destination() == 4);
  CHECK(backwards.observe(250, {}, MenuCombo::Popup{0, 2, 6, 0, false}) == Action::ScrollDown);
  CHECK(backwards.observe(300, {}, MenuCombo::Popup{3, 2, 6, 3, true}) == Action::Move);
  CHECK(backwards.observe(350, {}, MenuCombo::Popup{3, 2, 6, 4, true}) == Action::Release);
  backwards.released();
  CHECK(backwards.observe(400, 4, {}) == Action::Cancelled);

  MenuCombo queuedCancel(2, 0, 100);
  CHECK(queuedCancel.observe(190, {}, visible) == Action::Move);
  CHECK(queuedCancel.observe(220, {}, MenuCombo::Popup{0, 4, 4, 2, true}) == Action::Release);
  queuedCancel.cancel();  // release planned, but Escape/Tab arrived before posting it
  CHECK(queuedCancel.destination() == 0);
  CHECK(queuedCancel.observe(250, {}, visible) == Action::Move);
  CHECK(queuedCancel.observe(280, {}, visible) == Action::Release);
  queuedCancel.released();
  CHECK(queuedCancel.observe(300, 0, {}) == Action::Cancelled);

  MenuCombo cancelledOpening(2, 0, 100);
  cancelledOpening.cancel();
  CHECK(cancelledOpening.observe(1599, 0, {}) == Action::Wait);
  CHECK(cancelledOpening.observe(1600, 0, {}) == Action::Cancelled);

  MenuCombo latePopup(2, 0, 100);
  CHECK(latePopup.observe(1599, 0, {}) == Action::Wait);
  CHECK(latePopup.observe(1600, {}, visible) == Action::Failed);

  MenuCombo stalled(4, 0, 100);
  CHECK(stalled.observe(150, {}, MenuCombo::Popup{0, 2, 6, 0, false}) == Action::ScrollDown);
  CHECK(stalled.observe(1600, {}, MenuCombo::Popup{0, 2, 6, 0, false}) == Action::Failed);
}

static void testMenuFocusAttempt() {
  MenuFocusAttempt attempt;
  CHECK(attempt.canStart());
  attempt.begin(100, true);  // click posted and released, no activeControl yet
  CHECK(!attempt.canStart() && !attempt.timedOut(599));
  attempt.reset();  // window lost before confirmation, no click is still held
  CHECK(attempt.canStart() && !attempt.timedOut(700));
  attempt.begin(800, true);
  CHECK(!attempt.timedOut(1299));
  CHECK(attempt.timedOut(1300));
  CHECK(!attempt.canStart() && !attempt.timedOut(1400));
  attempt.reset();
  attempt.begin(1500, false);  // target was not safely clickable
  CHECK(!attempt.canStart() && !attempt.timedOut(2100));
}

static void testMenuHistory() {
  MenuHistory history;
  history.move(true);
  CHECK(!history.position());
  history.update({"a", "b", "b", "c"});
  CHECK(history.position() == 3 && history.row(3) == "c");
  history.move(true);
  CHECK(history.position() == 2);
  history.update({"b", "b", "c", "d"});
  CHECK(history.position() == 1 && history.row(1) == "b");
  history.update({"b", "b", "c", "d", "e"});
  CHECK(history.position() == 1);
  history.move(true);
  history.move(true);
  CHECK(history.position() == 0);
  history.update({"c", "d", "e", "f"});
  CHECK(history.position() == 0 && history.row(0) == "c");
  for (int i = 0; i < 5; ++i) history.move(false);
  CHECK(history.position() == 3);
  history.update({"d", "e", "f", "g"});
  CHECK(history.position() == 3 && history.row(3) == "g");
  history.update({});
  CHECK(!history.position());
  history.update({"new"});
  history.move(true);
  history.move(false);
  CHECK(history.position() == 0 && history.size() == 1);
}

static void testAutoMenuRecovery() {
  AutoMenuRecovery recovery;
  constexpr auto create = bc::Screen::Create, createMulti = bc::Screen::CreateMulti;
  CHECK(!recovery.observe(100, create));
  CHECK(!recovery.observe(3099, create));
  CHECK(recovery.observe(3100, create));
  CHECK(recovery.observe(3500, create));
  CHECK(!recovery.observe(3501, createMulti));
  CHECK(!recovery.observe(6500, createMulti));
  CHECK(recovery.observe(6501, createMulti));
  CHECK(!recovery.observe(7000, {}));  // exited creation, including a normal LAN lobby
  CHECK(!recovery.observe(17000, {}));
  CHECK(!recovery.observe(17001, create));
  recovery.reset();
  CHECK(!recovery.observe(22000, create));
}

static void testNativeKeyPolicy() {
  using P = bc::NativeKeyPolicy;
  using D = bc::NativeKeyDecision;
  const P presets[] = {
      P::none(),
      P::buttons(),
      P::typing(),
      P::focusBlocked(),
      P::arrowsAndActivate(),
      P::arrowsAndCancelEscape(),
      P::arrowsAndBlockEscape(),
      P::scopedVerticalMenuOnly(),
      P::scopedPageNavMenuOnly(),
  };
  // Pack/unpack must round-trip losslessly for every preset.
  for (const P p : presets) CHECK(P::unpack(p.pack()) == p);
  CHECK(!P::none().active);
  CHECK(classifyNativeKey(bc::vkey::Down, false, false, P::none()) == D::Pass);

  // Buttons vs Typing vs ArrowsAndActivate.
  CHECK(classifyNativeKey(bc::vkey::Down, false, false, P::buttons()) == D::Forward);
  CHECK(classifyNativeKey(bc::vkey::Left, false, false, P::buttons()) == D::Pass);
  CHECK(classifyNativeKey(bc::vkey::Left, false, false, P::arrowsAndActivate()) == D::Forward);
  CHECK(classifyNativeKey(bc::vkey::Down, false, false, P::typing()) == D::Pass);
  CHECK(classifyNativeKey(bc::vkey::Tab, false, true, P::typing()) == D::Forward);
  CHECK(classifyNativeKey(bc::vkey::F2, true, true, P::buttons()) == D::Pass);

  // Escape policies for open vs closing popups.
  CHECK(classifyNativeKey(bc::vkey::Escape, false, false, P::arrowsAndActivate()) == D::Pass);
  CHECK(classifyNativeKey(bc::vkey::Escape, false, false, P::arrowsAndCancelEscape()) == D::ForwardOnce);
  CHECK(classifyNativeKey(bc::vkey::Escape, false, false, P::arrowsAndBlockEscape()) == D::Block);
  CHECK(classifyNativeKey(bc::vkey::Escape, true, false, P::arrowsAndBlockEscape()) == D::Pass);

  // FocusBlocked keeps Escape, F9, F10, Snapshot, Ctrl+Shift+F2, Tab, F1, F2 and blocks edits.
  CHECK(classifyNativeKey('A', false, false, P::focusBlocked()) == D::Block);
  CHECK(classifyNativeKey(bc::vkey::Return, false, false, P::focusBlocked()) == D::Block);
  CHECK(classifyNativeKey(bc::vkey::Tab, false, true, P::focusBlocked()) == D::Forward);
  CHECK(classifyNativeKey(bc::vkey::Escape, false, false, P::focusBlocked()) == D::Pass);
  CHECK(classifyNativeKey(bc::vkey::F9, false, false, P::focusBlocked()) == D::Pass);
  CHECK(classifyNativeKey(bc::vkey::F10, false, false, P::focusBlocked()) == D::Pass);
  CHECK(classifyNativeKey(bc::vkey::F2, true, true, P::focusBlocked()) == D::Pass);

  // Menu-only scoped vertical & page navigation policies.
  CHECK(P::scopedVerticalMenuOnly().menuOnly && P::scopedPageNavMenuOnly().menuOnly);
  CHECK(classifyNativeKey(bc::vkey::Up, false, false, P::scopedVerticalMenuOnly()) == D::ForwardScoped);
  CHECK(classifyNativeKey(bc::vkey::PageUp, false, false, P::scopedVerticalMenuOnly()) == D::Pass);
  CHECK(classifyNativeKey(bc::vkey::Return, false, false, P::scopedVerticalMenuOnly()) == D::Pass);
  CHECK(classifyNativeKey(bc::vkey::Tab, false, false, P::scopedVerticalMenuOnly()) == D::Forward);
  CHECK(classifyNativeKey(bc::vkey::PageUp, false, false, P::scopedPageNavMenuOnly()) == D::ForwardScoped);
  CHECK(classifyNativeKey(bc::vkey::Up, false, false, P::scopedPageNavMenuOnly()) == D::Pass);
  CHECK(classifyNativeKey('A', false, false, P::scopedPageNavMenuOnly()) == D::Pass);
}

int main() {
  testText();
  testLang();
  testConfig();
  testGameSetupRules();
  testMenuLayout();
  testNativeKeyPolicy();
  testMenuCombo();
  testMenuFocusAttempt();
  testMenuHistory();
  testAutoMenuRecovery();
  testDirection();
  testNames();
  testBatcher();
  testCmdLine();
  testSonify();
  testIso();
  testChk();
  testTriggers();
  testIni();
  testCrc32();
  testStarKey();
  testWav();
  testUnitSounds();
  testMapOverview();
  testMainExits();
  testKeyCombo();
  testKeyMap();
  testKeyAlternatives();
  testKeyMapFiles();
  testActionRegistry();
  testPlural();
  testLangFiles();
  testGameSetupScreenTranslations();
  testJournal();
  testMoveSound();
  testKeyOverrides();
  testKeyRegressionPolicies();
  testPersonalKeyFileSafety();
  testPendingChatOpener();
  testLangBalance();
  testKeyMapBalance();
  std::printf("%d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
