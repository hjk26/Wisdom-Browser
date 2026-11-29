// Unit tests for the parts that need no display: JSON, tracking-parameter stripping, blocker rules.
#include "../src/shield.h"
#include "../src/wisdom.h"
#include <cstdio>
#include <cstring>
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main() {
  using namespace W;
  // JSON round trip, unicode, escapes
  bool ok; J j = J::parse("{\"a\":[1,2.5,true,null,\"x\\u00e9\\n\"],\"b\":{\"c\":\"\\ud83d\\ude00\"}}", &ok);
  CHECK(ok); CHECK(j.find("a") && j.find("a")->a.size() == 5);
  CHECK(j.find("a")->a[4].s == "x\xC3\xA9\n");
  CHECK(j.find("b")->str("c") == "\xF0\x9F\x98\x80");
  bool ok2; J k = J::parse(j.dump(), &ok2); CHECK(ok2); CHECK(k.dump() == j.dump());
  J::parse("{\"a\":", &ok); CHECK(!ok);
  J::parse("[1,2,]", &ok); CHECK(!ok);
  J::parse("{} x", &ok); CHECK(!ok);
  // tracking parameters
  CHECK(stripTrackingParams("https://a.com/p?utm_source=x&id=5&fbclid=abc#f") == "https://a.com/p?id=5#f");
  CHECK(stripTrackingParams("https://a.com/p?id=5") == "https://a.com/p?id=5");
  CHECK(stripTrackingParams("https://a.com/?utm_medium=z") == "https://a.com/");
  // blocker rules must be valid JSON with only valid escapes
  std::string r = shieldRulesJson({"example.com"}, true, "");
  J rules = J::parse(r, &ok); CHECK(ok); CHECK(rules.a.size() > 100);
  for (size_t i = 0; i + 1 < r.size(); i++) if (r[i] == '\\') { CHECK(strchr("\"\\/bfnrtu", r[i + 1])); i++; }
  CHECK(shieldDomainCount() > 200);
  // URL helpers
  CHECK(hostOf("https://User@Example.COM:8080/x") == "example.com");
  CHECK(baseDomain("a.b.example.co.uk") == "example.co.uk");
  CHECK(urlDecode(urlEncode("a b&c=é")) == "a b&c=é");
  if (fails) { printf("%d failure(s)\n", fails); return 1; }
  puts("all tests passed"); return 0;
}
