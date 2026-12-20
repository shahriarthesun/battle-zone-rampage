#include "TestFramework.hpp"

#include "core/Json.hpp"
#include "core/Rng.hpp"
#include "core/Settings.hpp"
#include "sim/Tuning.hpp"

#include <cstdio>

using namespace bzr;

TEST_CASE("json: parses nested documents") {
    auto r = json::parse(R"({"a": [1, 2.5, -3e2], "b": {"c": "x\"y\u00e9"}, "t": true, "n": null})");
    REQUIRE(r.ok);
    REQUIRE(r.value["a"].size() == 3);
    REQUIRE_NEAR(r.value["a"][1].asNumber(), 2.5, 1e-9);
    REQUIRE_NEAR(r.value["a"][2].asNumber(), -300.0, 1e-9);
    REQUIRE(r.value["b"]["c"].asString() == "x\"y\xC3\xA9");
    REQUIRE(r.value["t"].asBool());
    REQUIRE(r.value["n"].isNull());
    REQUIRE(r.value["missing"].isNull());
}

TEST_CASE("json: rejects malformed input with a position") {
    for (const char* bad : {"{", "[1,]", "{\"a\" 1}", "tru", "\"abc", "01", "[1 2]", "{\"a\":1}x"}) {
        auto r = json::parse(bad);
        REQUIRE_MSG(!r.ok, bad);
        REQUIRE(!r.error.empty());
    }
}

TEST_CASE("json: round-trips through dump") {
    auto r = json::parse(R"({"k":[1,{"x":"y"}],"f":0.25})");
    REQUIRE(r.ok);
    auto again = json::parse(r.value.dump(2));
    REQUIRE(again.ok);
    REQUIRE(again.value["k"][1]["x"].asString() == "y");
    REQUIRE_NEAR(again.value["f"].asNumber(), 0.25, 1e-9);
}

TEST_CASE("json: deep nesting is bounded") {
    std::string deep(5000, '[');
    auto r = json::parse(deep);
    REQUIRE(!r.ok);
}

TEST_CASE("rng: deterministic and in range") {
    Rng a(42), b(42);
    for (int i = 0; i < 1000; ++i) {
        const float x = a.uniform();
        REQUIRE(x >= 0.f && x < 1.f);
        REQUIRE(x == b.uniform());
        const int k = a.rangeInt(-3, 3);
        b.rangeInt(-3, 3);
        REQUIRE(k >= -3 && k <= 3);
    }
}

TEST_CASE("settings: save/load round trip and clamping") {
    Settings s;
    s.playerName = "  Tester=Name  ";
    s.musicVolume = 33;
    s.fpsLimit = 144;
    s.bindings["jump"] = 57;
    s.clampValues();
    REQUIRE(s.playerName == "TesterName");
    const char* path = "test_settings.cfg";
    REQUIRE(s.save(path));
    Settings t;
    REQUIRE(t.load(path));
    REQUIRE(t.playerName == "TesterName");
    REQUIRE(t.musicVolume == 33);
    REQUIRE(t.fpsLimit == 144);
    REQUIRE(t.bindings["jump"] == 57);
    std::remove(path);

    Settings bad;
    bad.masterVolume = 900;
    bad.character = -5;
    bad.clampValues();
    REQUIRE(bad.masterVolume == 100);
    REQUIRE(bad.character == 0);
}

TEST_CASE("tuning: hash is stable and sensitive") {
    sim::Tuning a, b;
    REQUIRE(a.hash() == b.hash());
    b.move.gravity += 1.f;
    REQUIRE(a.hash() != b.hash());
}
