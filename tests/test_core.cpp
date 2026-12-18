// BlindCraft - unit tests for the portable core. Runs on any OS:
//   cmake -S . -B build-tests -DBLINDCRAFT_TESTS_ONLY=ON && cmake --build build-tests
//   ctest --test-dir build-tests
// SPDX-License-Identifier: MIT
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#include "core/ChkInfo.h"
#include "core/CmdLine.h"
#include "core/Config.h"
#include "core/Direction.h"
#include "core/EventBatcher.h"
#include "core/Crc32.h"
#include "core/StarKey.h"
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
  std::printf("%d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
