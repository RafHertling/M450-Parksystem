# Parksystem

Modul 450, Klasse INA24BL

## Gruppenmitglieder

- Aleksander
- Rafael Hertling

## Umsetzung

Das Parkhaus hat eine Einfahrts- und eine Ausfahrtsschranke. Es läuft auf zwei Raspberry Pi Pico W, programmiert mit Arduino (arduino-pico Core von Earle Philhower). Beide Picos sind im gleichen WLAN und reden per HTTP miteinander.

**Pico 1, Kasse** (`kasse/`)
Zeigt die Kasse unter `/` und den Automaten unter `/automat` an. Der Automat ist die gleiche Seite in einem zweiten Fenster. Die Kasse speichert Kennzeichen, Einfahrtszeit und ob bezahlt wurde, und rechnet die Gebühr aus.

**Pico 2, Schranken** (`schranken/`)
Statt einer Kamera tippt man das Kennzeichen auf einer Webseite ein. Der Pico steuert die zwei Schranken (Servos an GP8 und GP9) und fragt bei jeder Ein- und Ausfahrt die Kasse.

Ablauf: Einfahrt, die Kasse speichert Kennzeichen und Zeit. Dann an der Kasse oder am Automaten bezahlen. Bei der Ausfahrt prüft die Kasse, ob bezahlt ist, und trägt das Auto aus. Erst dann geht die Schranke auf.

Ein paar Entscheidungen:

- Wenn die Kasse nicht antwortet (Kabel gezogen, WLAN weg), bleiben beide Schranken zu und es kommt nach etwa 3 Sekunden ein Verbindungsfehler.
- Die Schranken schicken ihre Uhrzeit mit. Kommt eine Anfrage zu spät bei der Kasse an, wird sie ignoriert. Sonst könnte ein Auto eingetragen sein, obwohl die Schranke zu geblieben ist.
- Beim Bezahlen wird geprüft, ob der Betrag noch stimmt. Die Gebühr kann zwischen Abfragen und Bezahlen eine Stufe höher springen.
- Die Daten sind nur im RAM. Nach einem Neustart der Kasse sind sie weg.

Tarif (ganze Minuten):

| Aufenthalt | Gebühr |
|---|---|
| 0 bis 60 Min. | CHF 2.00 |
| 61 bis 180 Min. | CHF 3.50 |
| 181 bis 240 Min. | CHF 5.00 |
| 241 bis 300 Min. | CHF 6.00 |
| 301 bis 360 Min. | CHF 7.00 |
| ab 361 Min. | CHF 1.00 mehr pro angefangene Stunde |

Kennzeichen sind zwei Buchstaben und ein bis sechs Ziffern, z. B. `TI 2468`. Gross- und Kleinschreibung und Leerzeichen sind egal.

## Umgesetzte UserStories

| US | Titel | Was gemacht wurde |
|---|---|---|
| US-1 | Einfahrt registrieren | Schranke geht nach der Eingabe auf und nach 5 s wieder zu. Die Kasse speichert Kennzeichen und Einfahrtszeit (NTP). |
| US-2 | Fehlerhafte Einfahrt abweisen | Ungültige, leere und doppelte Kennzeichen werden mit einer Begründung abgewiesen. Die Schranke bleibt zu. |
| US-3 | Gebühr berechnen | Kasse und Automat zeigen Einfahrtszeit, Aufenthalt und Gebühr an. |
| US-4 | Gebühr bezahlen | Bezahlen an der Kasse oder am Automaten. Eine zweite Zahlung geht nicht. |
| US-5 | Ausfahrt nur nach Bezahlung | Die Ausfahrtsschranke geht nur auf, wenn bezahlt ist. Sonst wird der offene Betrag angezeigt. |
| US-6 | Betrieb bei gestörter Verbindung | Ohne Kasse bleiben beide Schranken zu und es wird ein Verbindungsfehler angezeigt. Danach geht es ohne Neustart weiter. |

Für die Tests gibt es auf der Kasse ein Testfeld. Damit kann man die Einfahrtszeit zurückstellen und die Tarifstufen prüfen, ohne Stunden zu warten. Nach der Abnahme `TESTFIELD_ENABLED` in `kasse/config.h` auf 0 setzen.

## Test Doubles (Auftrag A02-01)

Ziel: Die Logik ohne Picos, Servos, WLAN und Warten testen. Die ganze Logik steckt in `KasseCore.h` und `SchrankenCore.h`. Diese Dateien rufen keine Arduino-Funktionen auf. Alles, was Hardware oder Umgebung ist, bekommen sie von aussen:

- `SchrankenApp(KasseLink*, BarrierDriver*, openMs)` – Kasse und Schranken als Schnittstellen über den Konstruktor (Constructor Injection)
- Die Zeit (`millis()` und Uhrzeit per NTP) wird bei jedem Aufruf als Parameter übergeben: `handle(request, nowMs, nowEpoch)` und `tick(nowMs)` (Method Injection). Eine eigene Uhr-Klasse haben wir bewusst nicht gebaut: Die Logik braucht von der Zeit nur einen Zahlenwert, und als Parameter kann der Test jeden Zeitpunkt direkt vorgeben.
- Echte Umsetzungen in den Sketches: `ServoBarriers` (Servo an GP8/GP9) und `KasseHttp` (HTTP über WLAN) in `schranken.ino`, `millis()` und `time()` in beiden `.ino`

```
schranken.ino ──> SchrankenApp ──> KasseLink      <── KasseHttp (echt) | Stub / Mock / Fake / Spy (Test)
                       │
                       └─────────> BarrierDriver  <── ServoBarriers (echt) | Mock / Dummy (Test)
```

### Abhängigkeiten

| Abhängigkeit | Warum nicht im Test? | Was braucht die Logik? | Test Double | Begründung |
|---|---|---|---|---|
| Schranke (Servo, `Servo.write()`) | Braucht Hardware, Ergebnis muss man von Auge prüfen | Schranke `which` öffnen oder schliessen | **Mock** (`MockBarrier`), **Dummy** (`DummyBarrier`) | Wir wollen prüfen, *ob* und *welche* Schranke angesteuert wurde. Der Mock merkt sich jeden Aufruf. Wo die Schranke egal ist, reicht ein Dummy. |
| Zeit (`millis()`, NTP-Uhrzeit) | Nicht deterministisch, Tarifstufen bräuchten Stunden Warten | aktuelle ms und Sekunden seit 1970 | **Fake** (Variable, die der Test vorstellt) | Ein einfacher Zähler ersetzt die Uhr. So kann man 61 Minuten in einer Zeile "warten" und auch den Überlauf von `millis()` testen. |
| Kommunikation zur Kasse (WLAN/HTTP) | Langsam, braucht zweiten Pico, Fehler (Kabel ziehen) schwer zu erzeugen | Anfrage schicken, Antwort oder "nicht erreichbar" zurück | **Stub** (`StubKasseLink`), **Mock** (`MockKasseLink`), **Fake** (`FakeKasseLink`), **Spy** (`SpyKasseLink`) | Stub: feste Antwort (bezahlt, offen, doppelt, keine Verbindung, Status 500) ohne Kassen-Logik. Mock: prüft, dass bei ungültigem Kennzeichen gar nicht gefragt wird und was geschickt wird. Fake: echte Kassen-Logik direkt aufgerufen, ohne Netzwerk, für den ganzen Ablauf. Spy: umhüllt den Fake und zeichnet die Anfragen auf. Ein Spy umhüllt normalerweise die produktive Implementierung. Die echte `KasseHttp` braucht aber WLAN, darum umhüllt er hier den Fake, der die echte Kassen-Logik ohne Netzwerk ausführt. |
| Kamera / Weboberfläche (Kennzeichen eingeben) | Man müsste im Browser tippen | Ein Kennzeichen als Text | kein Double nötig | Die Webseite ruft nur `handle()` mit einem `Request` auf. Im Test bauen wir den `Request` direkt. |
| Speicherung der Fahrzeuge | – | Fahrzeuge hinzufügen, finden, entfernen | kein Double nötig | Die Daten liegen nur im RAM (Array in `KasseApp`). Das ist schnell und deterministisch, darum testen wir mit der echten Speicherung. |

### Automatisierte Testfälle

`test/run_tests.sh` führt alles aus. Nur die Logik-Tests (nur g++ nötig):

```
cd test
mkdir -p build
g++ -std=c++17 -I../kasse -I../schranken test_doubles.cpp -o build/test_doubles && ./build/test_doubles
g++ -std=c++17 -I../kasse -I../schranken test_core.cpp -o build/test_core && ./build/test_core
```

`test/test_doubles.cpp` (Schranken-Logik mit Test Doubles):

| Test | Test Double | Testkonzept |
|---|---|---|
| Kasse sagt ok → Einfahrtsschranke öffnet | Stub + Mock | TC-01 |
| Kasse meldet doppelt → Schranke bleibt zu | Stub + Mock | TC-07 |
| Gebühr offen → Ausfahrt bleibt zu, Betrag wird angezeigt | Stub + Mock | TC-30 |
| Bezahlt → Ausfahrtsschranke öffnet | Stub + Mock | TC-31 |
| Kasse nicht erreichbar → Verbindungsfehler, beide Schranken zu | Stub + Mock | TC-39, TC-40 |
| Status 500 / kaputte Antwort → Verbindungsfehler | Stub + Mock | US-6 |
| Ungültige Kennzeichen → Kasse wird nicht gefragt, Schranke nicht bewegt | Mock | TC-09 bis TC-14 |
| Kennzeichen wird normalisiert mit Zeitstempel geschickt | Mock + Dummy | TC-06 |
| Einfahrtsschranke schliesst nach 5 s (≤ 10 s), auch bei `millis()`-Überlauf | Fake-Zeit + Mock | TC-02 |
| Ausfahrtsschranke schliesst nach 5 s, Einfahrt bleibt unberührt | Fake-Zeit + Mock | TC-32 |
| Gebühr nach 60 und 61 Minuten | Fake-Zeit | TC-17, TC-18 |
| Einfahrt → Ausfahrt abgewiesen → bezahlen → Ausfahrt | Fake + Spy + Mock | TC-01, TC-30, TC-25, TC-31 |
| Kasse erst nicht erreichbar, dann wieder da: dieselbe Schranken-Logik geht ohne Neustart weiter | Stub + Mock | TC-41 |
| Knopf "Verbindung testen" meldet die Kasse als erreichbar | Stub + Dummy | – |
| Beim Start werden beide Schranken geschlossen | Stub + Mock | – |

`test/test_core.cpp` spielt zusätzlich alle Testfälle TC-01 bis TC-42 in der Reihenfolge des Testkonzepts durch. Dort ersetzt `DirectLink` die Kasse (Fake mit Schalter für "Kabel gezogen") und `Drv` die Servos (Mock).

### Fazit: Was lässt sich nicht automatisieren?

- **Echte Servos (TC-01, TC-02, TC-31, TC-32 teilweise):** Ob sich die Schranke wirklich bewegt und der Winkel stimmt, sieht nur ein Mensch. Automatisch geprüft wird nur, dass die Logik "öffnen" bzw. "schliessen" befiehlt.
- **Echtes WLAN und Kabel ziehen (TC-39 bis TC-41 teilweise):** Ein echter Ausfall zwischen zwei Picos lässt sich nicht im Unit-Test erzeugen. Der Stub simuliert nur "keine Antwort".
- **NTP-Uhrzeit (TC-03):** Ob die Uhrzeit der Picos höchstens eine Minute von der echten Zeit abweicht, hängt vom Netz ab.
- **Bedienung der Weboberfläche:** Ob Meldungen gut lesbar sind und die Seite verständlich ist, bleibt ein manueller Test.
- **Neustart der Kasse (TC-42):** Wird nur aufgeschrieben, nicht geprüft.

## Verdrahtung

Servos (SG90) am Schranken-Pico:

- rot an VBUS (Pin 40)
- braun an GND
- orange an GP8 (Pin 11) für die Einfahrt, GP9 (Pin 12) für die Ausfahrt

Pins und Winkel kann man in `schranken/config.h` ändern.

## Einrichtung

1. In der Arduino IDE unter Einstellungen diese Boardverwalter-URL eintragen und danach "Raspberry Pi Pico/RP2040/RP2350" installieren:
   `https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json`
2. Board "Raspberry Pi Pico W" wählen.
3. In beiden `config.h` WLAN-Name und Passwort eintragen.
4. `kasse` auf den Pico ohne Servos hochladen. Im seriellen Monitor (115200 Baud) steht die IP.
5. Diese IP in `schranken/config.h` bei `KASSE_HOST` eintragen und `schranken` auf den Pico mit den Servos hochladen.
6. Im Browser öffnen: `http://<IP Schranken>/`, `http://<IP Kasse>/` und `http://<IP Kasse>/automat`.

Wenn sich die IP der Kasse ändert, kann man sie auf der Schranken-Seite unter "Verbindung zur Kasse" anpassen.

## Tests

Im Ordner `test/` sind Tests, die ohne Hardware auf dem PC laufen (`test/run_tests.sh`, braucht g++, Python und Playwright):

- `test_core.cpp`: Testfälle TC-01 bis TC-42 aus dem Testkonzept gegen die Logik
- `test_e2e.py`: beide Sketches laufen auf dem PC und reden über HTTP miteinander
- `test_ui.py`: Browser-Test der drei Seiten, Screenshots in `test/screens/`

Was mit der echten Hardware getestet wurde und mit welchem Ergebnis, steht im Testprotokoll.
