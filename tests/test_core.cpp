// BlindCraft - unit tests for the portable core. Runs on any OS:
//   cmake -S . -B build-tests -DBLINDCRAFT_TESTS_ONLY=ON && cmake --build build-tests
//   ctest --test-dir build-tests
// SPDX-License-Identifier: MIT
#include <cmath>
#include <cstdio>
#include <string>

#include "core/CmdLine.h"
#include "core/Config.h"
#include "core/Direction.h"
#include "core/EventBatcher.h"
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

int main() {
  testText();
  testLang();
  testConfig();
  testDirection();
  testNames();
  testBatcher();
  testCmdLine();
  testSonify();
  std::printf("%d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
