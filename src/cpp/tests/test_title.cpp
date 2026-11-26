// Unit tests: title resolution (synthetic configs).

#include <cstdio>

#include "sb/title.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

namespace {

std::vector<std::uint8_t> bytes_of(const std::string& s) {
  return std::vector<std::uint8_t>(s.begin(), s.end());
}

}  // namespace

int main() {
  // decode_text: UTF-8 passthrough, BOM LE/BE, strict failures.
  {
    auto u = sb::title::decode_text(
        reinterpret_cast<const std::uint8_t*>("abc"), 3);
    CHECK(u.has_value() && u.value() == "abc");
    const std::uint8_t le[] = {0xFF, 0xFE, 'A', 0, 'B', 0};
    auto d = sb::title::decode_text(le, sizeof(le));
    CHECK(d.has_value() && d.value() == "AB");
    const std::uint8_t be[] = {0xFE, 0xFF, 0, 'A', 0, 'B'};
    auto e = sb::title::decode_text(be, sizeof(be));
    CHECK(e.has_value() && e.value() == "AB");
    const std::uint8_t odd[] = {0xFF, 0xFE, 'A'};
    CHECK(!sb::title::decode_text(odd, sizeof(odd)).has_value());
    const std::uint8_t bad[] = {0xC3, 0x28};
    CHECK(!sb::title::decode_text(bad, sizeof(bad)).has_value());
  }
  // Comments stripped; unterminated swallows the rest.
  CHECK(sb::title::without_comments("a<!--x-->b") == "ab");
  CHECK(sb::title::without_comments("a<!--x") == "a");
  // xml_attrs: tag boundaries + whitespace-boundary attr names.
  {
    const std::string xml =
        "<Executable Name=\"a.exe\"/><ExecutableList Name=\"no\"/>"
        "<Identity Name=\"id-1\"/>";
    auto ex = sb::title::xml_attrs(xml, "Executable", "Name");
    CHECK(ex.size() == 1 && ex[0] == "a.exe");
    auto id = sb::title::xml_attrs(xml, "Identity", "Name");
    CHECK(id.size() == 1 && id[0] == "id-1");
    // DisplayName must not match a Name= query.
    const std::string t =
        "<ShellVisuals DefaultDisplayName=\"Shown\"/>";
    CHECK(sb::title::xml_attrs(t, "ShellVisuals", "Name").empty());
  }
  // xml_unescape: five named + numeric; unknown stays.
  CHECK(sb::title::xml_unescape("Ratchet &amp; Clank") == "Ratchet & Clank");
  CHECK(sb::title::xml_unescape("a&#39;b") == "a'b");
  CHECK(sb::title::xml_unescape("a&#x27;b") == "a'b");
  CHECK(sb::title::xml_unescape("a&lt;b&gt;c&quot;d&apos;e") ==
        "a<b>c\"d'e");
  CHECK(sb::title::xml_unescape("a &bogus; b") == "a &bogus; b");
  CHECK(sb::title::xml_unescape("a & b") == "a & b");
  // display_name + read_game_config on decoded text.
  {
    const std::string xml =
        "<Identity Name=\"pub.game\"/>"
        "<Executable Name=\"game.exe\"/>"
        "<ShellVisuals DefaultDisplayName=\"My Game\"/>";
    auto n = sb::title::display_name_from_config(xml);
    CHECK(n.has_value() && n.value() == "My Game");
    auto cfg = sb::title::read_game_config(xml);
    CHECK(cfg.first.size() == 1 && cfg.first[0] == "game.exe");
    CHECK(cfg.second.has_value() && cfg.second.value() == "pub.game");
    CHECK(!sb::title::display_name_from_config(
                  "<ShellVisuals DefaultDisplayName=\"ms-resource:x\"/>")
               .has_value());
    CHECK(!sb::title::display_name_from_config("<Game/>").has_value());
  }
  // decode_game_config end to end (comment hides the fake exe).
  {
    const std::string raw =
        "<!--<Executable Name=\"fake.exe\"/>-->"
        "<Executable Name=\"real.exe\"/>";
    auto v = bytes_of(raw);
    auto cfg = sb::title::decode_game_config(v.data(), v.size());
    CHECK(cfg.has_value());
    auto ex = sb::title::xml_attrs(cfg.value(), "Executable", "Name");
    CHECK(ex.size() == 1 && ex[0] == "real.exe");
  }
  // sanitize_title.
  CHECK(sb::title::sanitize_title("My Game!") == "My_Game_");
  CHECK(sb::title::sanitize_title("") == "title");
  CHECK(sb::title::sanitize_title("a.b-c_d") == "a.b-c_d");
  // decide_pick: 1 wins; 0 and N error with the documented shapes.
  {
    auto one = sb::title::decide_pick("R", {"g.exe"}, {});
    CHECK(one.ok && one.exe == "g.exe");
    auto none = sb::title::decide_pick("R", {}, {});
    CHECK(!none.ok && none.error.find("no game .exe") != std::string::npos);
    auto many = sb::title::decide_pick("R", {"a.exe", "b.exe"}, {});
    CHECK(!many.ok && many.error.find("several .exe") != std::string::npos);
    auto deep = sb::title::decide_pick("R", {}, {"d.exe"});
    CHECK(deep.ok && deep.exe == "d.exe");
    auto cfg = sb::title::decide_config_exe("R", {"g.exe"}, {"g.exe"});
    CHECK(cfg.ok);
    auto miss = sb::title::decide_config_exe("R", {"g.exe"}, {});
    CHECK(!miss.ok &&
          miss.error.find("MicrosoftGame.config names") != std::string::npos);
  }
  std::printf("test_title: PASS\n");
  return 0;
}
