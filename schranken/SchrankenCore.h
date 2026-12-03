// Logik der Schranken, ohne Arduino-Funktionen. Servos und Netzwerk kommen ueber
// KasseLink und BarrierDriver dazu (schranken.ino).
#pragma once
#include "Common.h"
#include "config.h"
#include "pages.h"

namespace park {

// reachable=false: keine Antwort (Pico aus, WLAN weg, Zeitlimit)
struct KasseReply {
  bool reachable;
  int status;
  std::string body;
  KasseReply() : reachable(false), status(0) {}
};

class KasseLink {
 public:
  virtual ~KasseLink() {}
  virtual KasseReply post(const std::string& pathAndQuery) = 0;
  virtual std::string host() const = 0;
  virtual void setHost(const std::string& h) = 0;
};

enum GateId { GATE_ENTRY = 0, GATE_EXIT, GATE_COUNT };

class BarrierDriver {
 public:
  virtual ~BarrierDriver() {}
  virtual void set(int which, bool open) = 0;  // which: GateId
};

inline bool validHost(const std::string& h) {
  if (h.empty() || h.size() > 40) return false;
  if (h[0] == '.' || h[0] == '-') return false;
  for (size_t i = 0; i < h.size(); i++) {
    char c = h[i];
    bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-';
    if (!ok) return false;
  }
  return true;
}

class SchrankenApp {
 public:
  enum KasseState { K_UNKNOWN = 0, K_OK, K_ERROR };

  SchrankenApp(KasseLink* link, BarrierDriver* drv, unsigned long openMs)
      : link_(link), drv_(drv), openMs_(openMs), kasse_(K_UNKNOWN) {}

  void begin() {
    for (int i = 0; i < GATE_COUNT; i++) closeBarrier(i);
  }

  // aus loop() aufrufen
  void tick(unsigned long nowMs) {
    for (int i = 0; i < GATE_COUNT; i++) {
      bool expired = (unsigned long)(nowMs - gates_[i].openedAt) >= openMs_;
      if (gates_[i].open && expired) closeBarrier(i);
    }
  }

  bool isOpen(int which) const { return gates_[which].open; }

  Response handle(const Request& rq, unsigned long nowMs, i64 nowEpoch) {
    const std::string& p = rq.path;
    if (p == "/" || p == "/index.html") return htmlResponse(SCHRANKEN_HTML);
    if (p == "/favicon.ico") return noContent();
    if (p == "/api/state") return state(nowEpoch);
    if (p == "/api/entry") return pass(GATE_ENTRY, rq, nowMs, nowEpoch);
    if (p == "/api/exit") return pass(GATE_EXIT, rq, nowMs, nowEpoch);
    if (p == "/api/config") return config(rq);
    if (p == "/api/kasse") return kasseCheck();
    return notFound();
  }

 private:
  struct Gate {
    bool open = false;
    unsigned long openedAt = 0;
  };

  KasseLink* link_;
  BarrierDriver* drv_;
  unsigned long openMs_;
  Gate gates_[GATE_COUNT];
  KasseState kasse_;

  static const char* kasseStateName(KasseState s) {
    return s == K_OK ? "ok" : (s == K_ERROR ? "error" : "unknown");
  }

  void openBarrier(int which, unsigned long nowMs) {
    gates_[which].open = true;
    gates_[which].openedAt = nowMs;
    drv_->set(which, true);
  }

  void closeBarrier(int which) {
    gates_[which].open = false;
    drv_->set(which, false);
  }

  Response result(int which, bool ok, const char* code, const std::string& msg, const std::string& plate) {
    JObj o;
    o.boolean("ok", ok).str("code", code).str("message", msg).str("plate", plate);
    o.str("barrier", isOpen(which) ? "open" : "closed");
    return jsonResponse(o);
  }

  Response state(i64 nowEpoch) {
    JObj o;
    o.boolean("ok", true)
        .boolean("entryOpen", isOpen(GATE_ENTRY))
        .boolean("exitOpen", isOpen(GATE_EXIT))
        .str("kasse", link_->host())
        .str("kasseState", kasseStateName(kasse_))
        .num("now", nowEpoch)
        .boolean("timeValid", timeIsValid(nowEpoch))
        .num("openMs", (i64)openMs_);
    return jsonResponse(o);
  }

  static std::string requestPath(int which, const Plate& pl, i64 nowEpoch) {
    std::string path = which == GATE_ENTRY ? "/api/entry" : "/api/exit";
    path += std::string("?plate=") + pl.key;
    // die Kasse verwirft Anfragen, die zu spaet ankommen
    if (timeIsValid(nowEpoch)) path += "&ts=" + itos(nowEpoch);
    return path;
  }

  Response connectionError(int which, const Plate& pl, const char* reason) {
    kasse_ = K_ERROR;
    std::string msg = std::string("Verbindungsfehler: ") + reason + " – Schranke bleibt geschlossen.";
    return result(which, false, "connection", msg, pl.display);
  }

  Response acceptCar(int which, const Plate& pl, unsigned long nowMs) {
    openBarrier(which, nowMs);
    std::string msg = which == GATE_ENTRY ? "Einfahrt frei: " : "Ausfahrt frei: ";
    msg += std::string(pl.display) + " – Schranke öffnet.";
    return result(which, true, "ok", msg, pl.display);
  }

  // doppelt, unbekannt, Gebuehr offen, ...
  Response rejectCar(int which, const Plate& pl, const KasseReply& kr) {
    std::string code, msg;
    if (!jsonGetString(kr.body, "code", code)) code = "rejected";
    if (!jsonGetString(kr.body, "message", msg)) msg = "Abgewiesen.";
    return result(which, false, code.c_str(), msg, pl.display);
  }

  Response pass(int which, const Request& rq, unsigned long nowMs, i64 nowEpoch) {
    Plate pl = parsePlate(rq.arg("plate").c_str());
    if (pl.status != PLATE_OK) return result(which, false, "invalid", plateMessage(pl), "");

    KasseReply kr = link_->post(requestPath(which, pl, nowEpoch));
    if (!kr.reachable) return connectionError(which, pl, "Die Kasse antwortet nicht");

    bool ok = false;
    bool validReply = kr.status == 200 && jsonGetBool(kr.body, "ok", ok);
    if (!validReply) return connectionError(which, pl, "Ungültige Antwort der Kasse");

    kasse_ = K_OK;
    return ok ? acceptCar(which, pl, nowMs) : rejectCar(which, pl, kr);
  }

  Response config(const Request& rq) {
    std::string h = rq.arg("kasse");
    if (!validHost(h)) {
      JObj o;
      o.boolean("ok", false).str("code", "invalid").str("message", "Ungültige Adresse. Beispiel: 192.168.1.50");
      return jsonResponse(o);
    }
    link_->setHost(h);
    kasse_ = K_UNKNOWN;
    JObj o;
    o.boolean("ok", true).str("kasse", h).str("message", "Kasse-Adresse gespeichert: " + h);
    return jsonResponse(o);
  }

  Response kasseCheck() {
    KasseReply kr = link_->post("/api/ping");
    bool ok = false;
    if (kr.reachable && kr.status == 200 && jsonGetBool(kr.body, "ok", ok) && ok) {
      kasse_ = K_OK;
      i64 count = 0;
      jsonGetNum(kr.body, "count", count);
      JObj o;
      o.boolean("ok", true)
          .boolean("connected", true)
          .str("kasse", link_->host())
          .num("count", count)
          .str("message", "Kasse erreichbar (" + link_->host() + ").");
      return jsonResponse(o);
    }
    kasse_ = K_ERROR;
    JObj o;
    o.boolean("ok", false)
        .boolean("connected", false)
        .str("kasse", link_->host())
        .str("message", "Verbindungsfehler: Die Kasse (" + link_->host() + ") antwortet nicht.");
    return jsonResponse(o);
  }
};

}  // namespace park
