// Logik der Kasse. Ohne Arduino-Funktionen, damit sie auch auf dem PC getestet werden kann.
// "now" ist die Zeit in Sekunden seit 1970 (UTC).
#pragma once
#include <algorithm>
#include "Common.h"
#include "config.h"
#include "pages.h"

namespace park {

struct FeeStep {
  i64 maxMinutes;
  i64 rappen;
};

static const FeeStep FEE_STEPS[] = {
    {60, 200},
    {180, 350},
    {240, 500},
    {300, 600},
    {360, 700},
};
static const size_t FEE_STEP_COUNT = sizeof(FEE_STEPS) / sizeof(FEE_STEPS[0]);
static const i64 MINUTES_PER_HOUR = 60;
static const i64 RAPPEN_PER_EXTRA_HOUR = 100;

inline i64 feeRappen(i64 minutes) {
  for (size_t i = 0; i < FEE_STEP_COUNT; i++)
    if (minutes <= FEE_STEPS[i].maxMinutes) return FEE_STEPS[i].rappen;

  const FeeStep& last = FEE_STEPS[FEE_STEP_COUNT - 1];
  i64 startedHours = (minutes - last.maxMinutes + MINUTES_PER_HOUR - 1) / MINUTES_PER_HOUR;
  return last.rappen + startedHours * RAPPEN_PER_EXTRA_HOUR;
}

// Die Schranken warten nur 3 s auf die Kasse. Kommt eine Anfrage spaeter an, ist die Schranke
// schon zu geblieben, also wird sie verworfen (ts = Uhrzeit der Schranken).
static const i64 STALE_SECONDS = 2;

struct Vehicle {
  bool used;
  char key[10];
  char plate[12];
  i64 entry;       // Einfahrtszeit (Sekunden seit 1970)
  bool paid;
  i64 paidRappen;
};

class KasseApp {
 public:
  static const int MAX_VEHICLES = 60;
  static const i64 MAX_TEST_MINUTES = 99999;

  KasseApp() { reset(); }
  void reset() {
    for (int i = 0; i < MAX_VEHICLES; i++) v_[i].used = false;
  }

  int count() const {
    int n = 0;
    for (int i = 0; i < MAX_VEHICLES; i++) n += v_[i].used ? 1 : 0;
    return n;
  }

  Response handle(const Request& rq, i64 now) {
    const std::string& p = rq.path;
    if (p == "/" || p == "/index.html" || p == "/automat") {
      Response r;
      r.type = "text/html; charset=utf-8";
      r.body = KASSE_HTML;
      return r;
    }
    if (p == "/favicon.ico") {
      Response r;
      r.status = 204;
      r.type = "text/plain";
      return r;
    }
    if (p == "/api/ping") return ping(now);
    if (p == "/api/list") return list(now);
    if (p == "/api/fee") return fee(rq, now);
    if (p == "/api/pay") return pay(rq, now);
    if (p == "/api/entry") return entry(rq, now);
    if (p == "/api/exit") return exitCar(rq, now);
    if (p == "/api/testfield") return testfield(rq, now);
    Response r;
    r.status = 404;
    r.type = "text/plain; charset=utf-8";
    r.body = "Nicht gefunden";
    return r;
  }

 private:
  Vehicle v_[MAX_VEHICLES];

  Vehicle* find(const char* key) {
    for (int i = 0; i < MAX_VEHICLES; i++)
      if (v_[i].used && strcmp(v_[i].key, key) == 0) return &v_[i];
    return 0;
  }

  static i64 minutesOf(const Vehicle& v, i64 now) {
    i64 s = now - v.entry;
    return s < 0 ? 0 : s / 60;  // Sekunden werden abgeschnitten
  }
  static i64 openOf(const Vehicle& v, i64 now) {
    return v.paid ? 0 : feeRappen(minutesOf(v, now));
  }

  static Response fail(const char* code, const std::string& msg) {
    JObj o;
    o.boolean("ok", false).str("code", code).str("message", msg);
    return jsonResponse(o);
  }
  static bool isStale(const Request& rq, i64 now) {
    if (!rq.has("ts") || !timeIsValid(now)) return false;
    std::string t = rq.arg("ts");
    char* end = 0;
    long long ts = strtoll(t.c_str(), &end, 10);
    if (t.empty() || *end != 0) return true;
    long long d = now - ts;
    return d > STALE_SECONDS || d < -STALE_SECONDS;
  }
  static Response staleReply() {
    return fail("stale", "Anfrage zu alt und verworfen – bitte erneut versuchen.");
  }

  static Response unknownPlate() {
    return fail("unknown", "Kennzeichen unbekannt – Fahrzeug steht nicht im Parkhaus.");
  }

  static bool readPlate(const Request& rq, Plate& pl, Response& bad) {
    pl = parsePlate(rq.arg("plate").c_str());
    if (pl.status != PLATE_OK) {
      bad = fail("invalid", plateMessage(pl));
      return false;
    }
    return true;
  }

  static std::string vehicleJson(const Vehicle& v, i64 now) {
    i64 min = minutesOf(v, now);
    JObj o;
    o.str("plate", v.plate)
        .num("entry", v.entry)
        .num("minutes", min)
        .num("fee", feeRappen(min))
        .boolean("paid", v.paid)
        .num("paidAmount", v.paid ? v.paidRappen : 0)
        .num("open", openOf(v, now));
    return o.done();
  }

  Response ping(i64 now) {
    JObj o;
    o.boolean("ok", true)
        .str("service", "kasse")
        .num("now", now)
        .boolean("timeValid", timeIsValid(now))
        .boolean("testfield", TESTFIELD_ENABLED != 0)
        .num("count", count());
    return jsonResponse(o);
  }

  Response list(i64 now) {
    std::vector<int> idx;
    for (int i = 0; i < MAX_VEHICLES; i++)
      if (v_[i].used) idx.push_back(i);
    for (size_t a = 0; a < idx.size(); a++)
      for (size_t b = a + 1; b < idx.size(); b++)
        if (v_[idx[b]].entry < v_[idx[a]].entry) std::swap(idx[a], idx[b]);
    std::string arr = "[";
    for (size_t i = 0; i < idx.size(); i++) {
      if (i) arr += ',';
      arr += vehicleJson(v_[idx[i]], now);
    }
    arr += "]";
    JObj o;
    o.boolean("ok", true).num("now", now).num("count", (i64)idx.size()).raw("vehicles", arr);
    return jsonResponse(o);
  }

  // US-3
  Response fee(const Request& rq, i64 now) {
    Plate pl;
    Response bad;
    if (!readPlate(rq, pl, bad)) return bad;
    Vehicle* v = find(pl.key);
    if (!v) return unknownPlate();
    i64 min = minutesOf(*v, now);
    JObj o;
    o.boolean("ok", true)
        .str("plate", v->plate)
        .num("entry", v->entry)
        .num("now", now)
        .num("minutes", min)
        .num("fee", feeRappen(min))
        .boolean("paid", v->paid)
        .num("paidAmount", v->paid ? v->paidRappen : 0)
        .num("open", openOf(*v, now));
    return jsonResponse(o);
  }

  // US-4. 'amount' ist der Betrag, den der Kunde gesehen hat (die Gebuehr kann inzwischen gestiegen sein).
  Response pay(const Request& rq, i64 now) {
    Plate pl;
    Response bad;
    if (!readPlate(rq, pl, bad)) return bad;
    Vehicle* v = find(pl.key);
    if (!v) return unknownPlate();
    if (v->paid)
      return fail("already_paid", "Bereits bezahlt (" + chf(v->paidRappen) + ") – keine zweite Zahlung möglich.");
    i64 current = feeRappen(minutesOf(*v, now));
    if (rq.has("amount")) {
      std::string a = rq.arg("amount");
      char* end = 0;
      long long want = strtoll(a.c_str(), &end, 10);
      if (a.empty() || *end != 0 || want != current)
        return fail("fee_changed", "Die Gebühr hat sich geändert, jetzt " + chf(current) + " – bitte erneut abfragen.");
    }
    v->paid = true;
    v->paidRappen = current;
    JObj o;
    o.boolean("ok", true)
        .str("plate", v->plate)
        .num("paidAmount", current)
        .num("minutes", minutesOf(*v, now))
        .str("message", "Zahlung bestätigt: " + chf(current) + ".");
    return jsonResponse(o);
  }

  // US-1, US-2
  Response entry(const Request& rq, i64 now) {
    Plate pl;
    Response bad;
    if (!readPlate(rq, pl, bad)) return bad;
    if (isStale(rq, now)) return staleReply();
    if (!timeIsValid(now)) return fail("time", "Die Uhrzeit der Kasse ist noch nicht gestellt (NTP) – keine Einfahrt möglich.");
    if (find(pl.key)) return fail("duplicate", "Fahrzeug steht schon im Parkhaus.");
    Vehicle* slot = 0;
    for (int i = 0; i < MAX_VEHICLES; i++)
      if (!v_[i].used) { slot = &v_[i]; break; }
    if (!slot) return fail("full", "Die Kasse kann keine weiteren Fahrzeuge speichern.");
    slot->used = true;
    snprintf(slot->key, sizeof(slot->key), "%s", pl.key);
    snprintf(slot->plate, sizeof(slot->plate), "%s", pl.display);
    slot->entry = now;
    slot->paid = false;
    slot->paidRappen = 0;
    JObj o;
    o.boolean("ok", true)
        .str("plate", slot->plate)
        .num("entry", now)
        .str("message", "Einfahrt registriert.");
    return jsonResponse(o);
  }

  // US-5
  Response exitCar(const Request& rq, i64 now) {
    Plate pl;
    Response bad;
    if (!readPlate(rq, pl, bad)) return bad;
    if (isStale(rq, now)) return staleReply();
    Vehicle* v = find(pl.key);
    if (!v) return unknownPlate();
    if (!v->paid) {
      i64 open = openOf(*v, now);
      JObj o;
      o.boolean("ok", false)
          .str("code", "unpaid")
          .num("open", open)
          .str("message", "Gebühr offen: " + chf(open) + " – bitte zuerst an der Kasse oder am Automaten bezahlen.");
      return jsonResponse(o);
    }
    JObj o;
    o.boolean("ok", true)
        .str("plate", v->plate)
        .num("paidAmount", v->paidRappen)
        .str("message", "Ausfahrt frei.");
    v->used = false;
    return jsonResponse(o);
  }

  Response testfield(const Request& rq, i64 now) {
    if (!TESTFIELD_ENABLED) {
      Response r;
      r.status = 404;
      r.type = "text/plain; charset=utf-8";
      r.body = "Nicht gefunden";
      return r;
    }
    Plate pl;
    Response bad;
    if (!readPlate(rq, pl, bad)) return bad;
    std::string m = rq.arg("minutes");
    bool digits = !m.empty() && m.size() <= 6;
    for (size_t i = 0; i < m.size(); i++)
      if (m[i] < '0' || m[i] > '9') digits = false;
    long long minutes = digits ? atoll(m.c_str()) : -1;
    if (minutes < 0 || minutes > MAX_TEST_MINUTES)
      return fail("invalid", "Minuten müssen eine ganze Zahl von 0 bis 99999 sein.");
    if (!timeIsValid(now)) return fail("time", "Die Uhrzeit der Kasse ist noch nicht gestellt (NTP).");
    Vehicle* v = find(pl.key);
    if (!v) return unknownPlate();
    v->entry = now - minutes * 60;
    JObj o;
    o.boolean("ok", true)
        .str("plate", v->plate)
        .num("entry", v->entry)
        .num("minutes", minutes)
        .str("message", "Aufenthalt gesetzt: " + itos(minutes) + " Minuten. Bitte innert 30 Sekunden abfragen.");
    return jsonResponse(o);
  }
};

}  // namespace park
