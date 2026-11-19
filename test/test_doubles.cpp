#include <stdio.h>
#include <climits>
#include <vector>
#include "../kasse/KasseCore.h"
#include "../schranken/SchrankenCore.h"

using namespace park;

static int g_pass = 0, g_fail = 0;
#define CHECK(id, cond)                                                              \
  do {                                                                               \
    if (cond) g_pass++;                                                              \
    else { g_fail++; printf("  FAIL %-6s %s   (Zeile %d)\n", id, #cond, __LINE__); } \
  } while (0)

static bool has(const std::string& s, const char* n) { return s.find(n) != std::string::npos; }

struct DummyBarrier : BarrierDriver {
  void set(int, bool) override {}
};

struct StubKasseLink : KasseLink {
  KasseReply reply;
  explicit StubKasseLink(bool reachable, int status = 200, const std::string& body = "") {
    reply.reachable = reachable;
    reply.status = status;
    reply.body = body;
  }
  KasseReply post(const std::string&) override { return reply; }
  std::string host() const override { return "stub"; }
  void setHost(const std::string&) override {}
};

struct MockBarrier : BarrierDriver {
  std::vector<std::pair<int, bool> > calls;
  void set(int which, bool open) override { calls.push_back(std::make_pair(which, open)); }
  bool openedAny() const {
    for (size_t i = 0; i < calls.size(); i++)
      if (calls[i].second) return true;
    return false;
  }
};

struct MockKasseLink : StubKasseLink {
  std::vector<std::string> paths;
  MockKasseLink(bool reachable, int status = 200, const std::string& body = "")
      : StubKasseLink(reachable, status, body) {}
  KasseReply post(const std::string& pq) override {
    paths.push_back(pq);
    return reply;
  }
};

struct FakeKasseLink : KasseLink {
  KasseApp kasse;
  i64* now;
  explicit FakeKasseLink(i64* clock) : now(clock) {}
  KasseReply post(const std::string& pq) override {
    Request r;
    r.method = "POST";
    size_t q = pq.find('?');
    r.path = pq.substr(0, q);
    std::string s = q == std::string::npos ? "" : pq.substr(q + 1);
    while (!s.empty()) {
      size_t amp = s.find('&');
      std::string kv = s.substr(0, amp);
      size_t eq = kv.find('=');
      r.args.push_back(std::make_pair(kv.substr(0, eq), eq == std::string::npos ? "" : kv.substr(eq + 1)));
      s = amp == std::string::npos ? "" : s.substr(amp + 1);
    }
    Response res = kasse.handle(r, *now);
    KasseReply k;
    k.reachable = true;
    k.status = res.status;
    k.body = res.body;
    return k;
  }
  std::string host() const override { return "fake"; }
  void setHost(const std::string&) override {}
};

struct SpyKasseLink : KasseLink {
  KasseLink* inner;
  std::vector<std::string> paths;
  explicit SpyKasseLink(KasseLink* in) : inner(in) {}
  KasseReply post(const std::string& pq) override {
    paths.push_back(pq);
    return inner->post(pq);
  }
  std::string host() const override { return inner->host(); }
  void setHost(const std::string& h) override { inner->setHost(h); }
};

static const i64 T0 = 1790000000LL;
static const unsigned long OPEN_MS = 5000;

static Request req(const char* path, const std::string& plate) {
  Request r;
  r.method = "POST";
  r.path = path;
  r.args.push_back(std::make_pair(std::string("plate"), plate));
  return r;
}
static Request req2(const char* path, const char* k1, const std::string& v1, const char* k2, const std::string& v2) {
  Request r = req(path, v1);
  r.args[0].first = k1;
  r.args.push_back(std::make_pair(std::string(k2), v2));
  return r;
}
static bool okOf(const std::string& body) {
  bool ok = false;
  jsonGetBool(body, "ok", ok);
  return ok;
}

static void testStubs() {
  printf("[Stub: feste Antworten der Kasse]\n");
  {
    StubKasseLink kasse(true, 200, "{\"ok\":true}");
    MockBarrier barrier;
    SchrankenApp app(&kasse, &barrier, OPEN_MS);
    std::string b = app.handle(req("/api/entry", "TI 2468"), 0, T0).body;
    CHECK("TC-01", okOf(b) && app.isOpen(0) && barrier.calls.size() == 1 && barrier.calls[0] == std::make_pair(0, true));
  }
  {
    StubKasseLink kasse(true, 200, "{\"ok\":false,\"code\":\"duplicate\",\"message\":\"Fahrzeug steht schon im Parkhaus.\"}");
    MockBarrier barrier;
    SchrankenApp app(&kasse, &barrier, OPEN_MS);
    std::string b = app.handle(req("/api/entry", "TI 2468"), 0, T0).body;
    CHECK("TC-07", !okOf(b) && has(b, "schon im Parkhaus") && barrier.calls.empty());
  }
  {
    StubKasseLink kasse(true, 200, "{\"ok\":false,\"code\":\"unpaid\",\"message\":\"Gebühr offen: CHF 3.50\"}");
    MockBarrier barrier;
    SchrankenApp app(&kasse, &barrier, OPEN_MS);
    std::string b = app.handle(req("/api/exit", "SZ 3300"), 0, T0).body;
    CHECK("TC-30", !okOf(b) && has(b, "CHF 3.50") && has(b, "unpaid") && !barrier.openedAny());
  }
  {
    StubKasseLink kasse(true, 200, "{\"ok\":true}");
    MockBarrier barrier;
    SchrankenApp app(&kasse, &barrier, OPEN_MS);
    std::string b = app.handle(req("/api/exit", "VS 864209"), 0, T0).body;
    CHECK("TC-31", okOf(b) && barrier.calls.size() == 1 && barrier.calls[0] == std::make_pair(1, true));
  }
  {
    StubKasseLink kasse(false);
    MockBarrier barrier;
    SchrankenApp app(&kasse, &barrier, OPEN_MS);
    std::string e = app.handle(req("/api/entry", "NW 12"), 0, T0).body;
    std::string x = app.handle(req("/api/exit", "VS 864209"), 0, T0).body;
    CHECK("TC-40", !okOf(e) && has(e, "\"code\":\"connection\"") && has(e, "Verbindungsfehler"));
    CHECK("TC-39", !okOf(x) && has(x, "\"code\":\"connection\"") && !has(x, "Gebühr offen"));
    CHECK("TC-39", !barrier.openedAny());
  }
  {
    StubKasseLink kasse(true, 500, "{}");
    MockBarrier barrier;
    SchrankenApp app(&kasse, &barrier, OPEN_MS);
    std::string b = app.handle(req("/api/exit", "TI 2468"), 0, T0).body;
    CHECK("US-6", !okOf(b) && has(b, "connection") && !barrier.openedAny());
  }
  {
    // gleiche SchrankenApp: erst ist die Kasse weg, dann wieder da (kein Neustart)
    StubKasseLink kasse(false);
    MockBarrier barrier;
    SchrankenApp app(&kasse, &barrier, OPEN_MS);
    std::string e = app.handle(req("/api/exit", "VS 864209"), 0, T0).body;
    CHECK("TC-41", has(e, "\"code\":\"connection\"") && barrier.calls.empty());
    kasse.reply.reachable = true;
    kasse.reply.body = "{\"ok\":true}";
    std::string x = app.handle(req("/api/exit", "VS 864209"), 1000, T0).body;
    CHECK("TC-41", okOf(x) && barrier.calls.size() == 1 && barrier.calls[0] == std::make_pair(1, true));
  }
}

static void testMocks() {
  printf("[Mock: Aufrufe pruefen]\n");
  const char* bad[] = {"2468", "T 2468", "TI 7654321", "TI", "TI-2468", ""};
  for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
    MockKasseLink kasse(true, 200, "{\"ok\":true}");
    MockBarrier barrier;
    SchrankenApp app(&kasse, &barrier, OPEN_MS);
    std::string b = app.handle(req("/api/entry", bad[i]), 0, T0).body;
    CHECK("TC-09-14", !okOf(b) && has(b, "invalid") && kasse.paths.empty() && barrier.calls.empty());
  }
  {
    MockKasseLink kasse(true, 200, "{\"ok\":true}");
    DummyBarrier barrier;
    SchrankenApp app(&kasse, &barrier, OPEN_MS);
    app.handle(req("/api/entry", "  gr  100 "), 0, T0);
    CHECK("TC-06", kasse.paths.size() == 1 && kasse.paths[0] == "/api/entry?plate=GR100&ts=1790000000");
  }
  {
    StubKasseLink kasse(true);
    MockBarrier barrier;
    SchrankenApp app(&kasse, &barrier, OPEN_MS);
    app.begin();
    CHECK("START", barrier.calls.size() == 2 && !barrier.openedAny());
  }
}

static void testFakeTime() {
  printf("[Fake-Zeit: Schranke schliesst]\n");
  {
    StubKasseLink kasse(true, 200, "{\"ok\":true}");
    MockBarrier barrier;
    SchrankenApp app(&kasse, &barrier, OPEN_MS);
    unsigned long ms = 1000;
    app.handle(req("/api/entry", "TI 2468"), ms, T0);
    app.tick(ms + OPEN_MS - 1);
    CHECK("TC-02", app.isOpen(0) && barrier.calls.size() == 1);
    app.tick(ms + OPEN_MS);
    CHECK("TC-02", !app.isOpen(0) && barrier.calls.size() == 2 && barrier.calls[1] == std::make_pair(0, false));
    CHECK("TC-02", OPEN_MS <= 10000);
  }
  {
    StubKasseLink kasse(true, 200, "{\"ok\":true}");
    MockBarrier barrier;
    SchrankenApp app(&kasse, &barrier, OPEN_MS);
    unsigned long ms = 2000;
    app.handle(req("/api/exit", "VS 864209"), ms, T0);
    app.tick(ms + OPEN_MS - 1);
    CHECK("TC-32", app.isOpen(1) && !app.isOpen(0));
    app.tick(ms + OPEN_MS);
    CHECK("TC-32", !app.isOpen(1) && barrier.calls.size() == 2 && barrier.calls[1] == std::make_pair(1, false));
  }
  {
    StubKasseLink kasse(true, 200, "{\"ok\":true}");
    MockBarrier barrier;
    SchrankenApp app(&kasse, &barrier, OPEN_MS);
    unsigned long ms = ULONG_MAX - 1000;
    app.handle(req("/api/exit", "TI 2468"), ms, T0);
    app.tick(ms + OPEN_MS);
    CHECK("MILLIS", !app.isOpen(1));
  }
  {
    KasseApp kasse;
    i64 now = T0;
    kasse.handle(req("/api/entry", "TI 2468"), now);
    now += 60 * 60;
    i64 fee = 0;
    jsonGetNum(kasse.handle(req("/api/fee", "TI 2468"), now).body, "fee", fee);
    CHECK("TC-17", fee == 200);
    now += 60;
    jsonGetNum(kasse.handle(req("/api/fee", "TI 2468"), now).body, "fee", fee);
    CHECK("TC-18", fee == 350);
  }
}

static void testFakeAndSpy() {
  printf("[Fake-Kasse + Spy: ganzer Ablauf]\n");
  i64 now = T0;
  FakeKasseLink fake(&now);
  SpyKasseLink spy(&fake);
  MockBarrier barrier;
  SchrankenApp app(&spy, &barrier, OPEN_MS);

  CHECK("TC-01", okOf(app.handle(req("/api/entry", "TI 2468"), 0, now).body));
  CHECK("TC-01", fake.kasse.count() == 1);
  now += 90 * 60;
  std::string x = app.handle(req("/api/exit", "TI 2468"), 10000, now).body;
  CHECK("TC-30", !okOf(x) && has(x, "CHF 3.50") && fake.kasse.count() == 1);
  CHECK("TC-25", okOf(fake.kasse.handle(req2("/api/pay", "plate", "TI 2468", "amount", "350"), now).body));
  x = app.handle(req("/api/exit", "TI 2468"), 20000, now).body;
  CHECK("TC-31", okOf(x) && fake.kasse.count() == 0);

  CHECK("SPY", spy.paths.size() == 3);
  for (size_t i = 0; i < spy.paths.size(); i++) CHECK("SPY", has(spy.paths[i], "&ts="));
  CHECK("SPY", barrier.calls.size() == 2 && barrier.calls[0].first == 0 && barrier.calls[1].first == 1);
}

static void testDummy() {
  printf("[Dummy: Schranke wird nicht gebraucht]\n");
  StubKasseLink kasse(true, 200, "{\"ok\":true,\"count\":3}");
  DummyBarrier barrier;
  SchrankenApp app(&kasse, &barrier, OPEN_MS);
  CHECK("DUMMY", app.handle(req("/nix", ""), 0, T0).status == 404);
  std::string b = app.handle(req("/api/kasse", ""), 0, T0).body;
  CHECK("PING", okOf(b) && has(b, "\"connected\":true"));
}

int main() {
  testStubs();
  testMocks();
  testFakeTime();
  testFakeAndSpy();
  testDummy();
  printf("\nErgebnis: %d bestanden, %d fehlgeschlagen\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
