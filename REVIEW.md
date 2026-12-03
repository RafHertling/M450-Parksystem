# Review Parksystem (Auftrag A04-05)

Gruppe: Aleksander, Rafael Hertling
Reviewter Stand: Branch `testdoubles`, Commit `bb92a79` (alle Zeilenangaben beziehen sich darauf)
Besprochen am: 03.12.2026

Priorität: **hoch** = zuerst umsetzen, **mittel** = umsetzen, wenn Zeit bleibt, **niedrig** = nur festhalten.
Umgesetzt haben wir die sieben Findings mit Priorität hoch, jedes in einem eigenen Commit.

## Findings

| Nr. | Datei | Zeile | Problem | Vorschlag | Priorität | Entscheid |
|---|---|---|---|---|---|---|
| F-01 | `kasse/KasseCore.h`, `schranken/SchrankenCore.h` | 25 / 128, 139 | Magic Number `1700000000LL` steht an drei Stellen. `timeIsValid()` gibt es nur in der Kasse. | Konstante mit Namen und `timeIsValid()` nach `Common.h`, beide Picos benutzen sie. | hoch | umgesetzt, Commit `3e531c6` |
| F-02 | `kasse/KasseCore.h` | 11–22 | Tarif als Kette von `if` mit nackten Zahlen. Der Kommentar darüber wiederholt den Code. | Tarifstufen als Tabelle (bis Minute, Rappen) und benannte Konstanten, Kommentar fällt weg. | hoch | umgesetzt, Commit `24cea9f` |
| F-03 | `kasse/KasseCore.h` | 132–143, 175–193 | `vehicleJson()` und `fee()` bauen fast das gleiche JSON zusammen. | Gemeinsame Funktion, welche die Felder eines Fahrzeugs schreibt. | hoch | umgesetzt, Commit `0e743c9` |
| F-04 | `kasse/KasseCore.h` | 176–180, 197–201 | `fee()` und `pay()` beginnen mit den gleichen fünf Zeilen (Kennzeichen lesen, Fahrzeug suchen, Fehler melden). | Hilfsfunktion, die das Fahrzeug oder die Fehlerantwort liefert. | mittel | nicht umgesetzt: Zeit |
| F-05 | `kasse/KasseCore.h`, `schranken/SchrankenCore.h` | 58–69, 77–81, 277–281 / 71–82, 88–92 | Antworten für HTML, Favicon und 404 werden sieben Mal von Hand gebaut. | `htmlResponse()`, `noContent()` und `notFound()` in `Common.h`. | hoch | umgesetzt, Commit `d833058` |
| F-06 | `schranken/SchrankenCore.h` | 133–168 | `pass()` ist 36 Zeilen lang und macht vier Dinge: Kennzeichen prüfen, Pfad bauen, Kasse fragen, Antwort auswerten. Zweimal `which == GATE_ENTRY ? … : …`. | Aufteilen in kleine Funktionen: Pfad bauen, Verbindungsfehler melden, Schranke freigeben, Ablehnung melden. | hoch | umgesetzt, Commit `8961348` |
| F-07 | `schranken/SchrankenCore.h`, `schranken/schranken.ino` | 50, 54, 59, 99–100 / 13–27 | Zwei parallele Arrays `open_[2]` und `openedAt_[2]`, die Zahl 2 an fünf Stellen, im Sketch doppelter Code für Ein- und Ausfahrtsservo (`which == 0`). | `struct Gate` mit Zustand und Zeit, Konstante `GATE_COUNT`, im Sketch ein Array aus zwei Servos. | hoch | umgesetzt, Commit `cf6381f` |
| F-08 | `kasse/kasse.ino`, `schranken/schranken.ino` | 50–79 / 117–147 | `loop()` macht Serverstart, Anfragen, WLAN-Neuverbindung, LED und Statusausgabe. Magic Numbers 300, 10000, 30000, 115200. | Aufteilen in benannte Funktionen, Zeiten als Konstanten. | hoch | umgesetzt, Commit `09d98b3` |
| F-09 | `kasse/KasseCore.h` | 231–233 | Suche nach einem freien Platz steckt als Schleife mitten in `entry()`. | `findFreeSlot()`. | mittel | nicht umgesetzt: Zeit |
| F-10 | `kasse/KasseCore.h` | 160–162 | Selbst geschriebenes Sortieren mit zwei Schleifen, nicht als Sortieren erkennbar. | `std::stable_sort` mit Vergleich nach Einfahrtszeit. Achtung: Reihenfolge bei gleicher Sekunde prüfen. | mittel | nicht umgesetzt: könnte das Verhalten ändern |
| F-11 | `kasse/KasseCore.h` | 108–111, 206–209 | Text in Zahl umwandeln (`strtoll` mit Prüfung des Endes) steht zweimal da. | `parseInteger(text, zahl)` in `Common.h`. | mittel | nicht umgesetzt: Zeit |
| F-12 | `kasse/Common.h` | 38–80 | `parsePlate()` macht Aufräumen, Zeichenprüfung und Formatprüfung in einer Funktion mit 43 Zeilen. Zahlen 2, 6 und 64 ohne Namen. | Aufteilen in Aufräumen, Zeichen prüfen und Format prüfen, Konstanten für die Längen. | mittel | nicht umgesetzt: Zeit |
| F-13 | `kasse/KasseCore.h`, `schranken/SchrankenCore.h` | 85, 57, 87 / 101, 70, 142 | Kurze oder missverständliche Namen: `v_`, `p`, `pl`, `kr`, `rq`, `exitCar`. `kasse_` ist ein Zustand, klingt aber wie die Kasse selbst. | Sprechende Namen: `vehicles_`, `kasseState_`, `plate`, `reply`, `request`. | mittel | nicht umgesetzt: Zeit |
| F-14 | `kasse/kasse.ino`, `schranken/schranken.ino` | 19–34 / 83–98 | `handleAll()` ist in beiden Sketches fast gleich. | Gemeinsame Datei in beiden Ordnern, wie `Common.h`. | niedrig | nicht umgesetzt: Zeit |
| F-15 | `kasse/Common.h`, beide `.ino` | 240 / 21–25, 85–89 | `Request::method` wird gesetzt, aber von der Logik nie gelesen (toter Code). | Entfernen, oder Methode wirklich prüfen (das wäre eine Verhaltensänderung). | niedrig | nicht umgesetzt: könnte das Verhalten ändern |
| F-16 | `kasse/KasseCore.h` | 43, 292 | `MAX_TEST_MINUTES` ist eine Konstante, im Meldungstext steht 99999 nochmals fest. | Text aus der Konstante bauen. | niedrig | nicht umgesetzt: Zeit |
| F-17 | `kasse/KasseCore.h` | 6–7, 151, 276 | Die Logik kennt `config.h` (`TESTFIELD_ENABLED`) und die HTML-Seite (`pages.h`). Logik und Oberfläche sind damit nicht ganz getrennt. | Testfeld-Schalter und Seite von aussen übergeben. | niedrig | nicht umgesetzt: Zeit |
| F-18 | `kasse/pages.h` | 166–177, 265–270 | `fmtTime` und `fmtShort` fast gleich. Beide Zweige nach der Zahlung machen dasselbe bis auf die Farbe. | Eine Funktion mit Parameter, Zweige zusammenfassen. | niedrig | nicht umgesetzt: Zeit |
| F-19 | `kasse/pages.h`, `schranken/pages.h` | 185, 339–340 / 160, 189, 212, 252 | Zeiten in Millisekunden (500, 2000, 5000, 8000, 12000, 15000) ohne Namen. | Konstanten am Anfang des Skripts. | niedrig | nicht umgesetzt: Zeit |
| F-20 | `schranken/pages.h` | 80–128 | HTML und SVG für Einfahrt und Ausfahrt doppelt. | Aus einer Vorlage erzeugen. | niedrig | nicht umgesetzt: Zeit |
| F-21 | `kasse/Common.h`, `schranken/Common.h` | ganze Datei | Die Datei liegt zweimal im Repository. | Eigene Arduino-Bibliothek. Im Moment prüft `run_tests.sh`, dass beide gleich sind. | niedrig | nicht umgesetzt: Zeit |

## Beobachtungen, die kein Refactoring sind

Diese Punkte würden das Verhalten ändern. Der Auftrag verlangt, dass es gleich bleibt, darum nur festgehalten.

| Nr. | Datei | Zeile | Beobachtung |
|---|---|---|---|
| B-01 | `schranken/schranken.ino` | 48–55, 118 | Während die Schranken bis zu 3 s auf die Kasse warten, läuft `tick()` nicht. Eine offene Schranke kann dadurch bis etwa 8 s statt 5 s offen bleiben. Das liegt noch unter den erlaubten 10 s. |
| B-02 | `kasse/kasse.ino`, `schranken/schranken.ino` | 56–63 / 125–133 | Die LED wird nur beim ersten Verbinden fest eingeschaltet. Nach einem WLAN-Unterbruch bleibt sie so stehen, wie sie beim Blinken gerade war. |
| B-03 | `kasse/KasseCore.h` | 73–76 | Einfahrt, Ausfahrt und Zahlung gehen auch mit `GET`, weil die Methode nicht geprüft wird (siehe F-15). |

## Positiv

- Logik und Hardware sind schon getrennt: `KasseCore.h` und `SchrankenCore.h` rufen keine Arduino-Funktionen auf, Servos und Netzwerk kommen über `BarrierDriver` und `KasseLink`.
- Kein auskommentierter Code gefunden.
- Pins und Winkel stehen als Konstanten in `schranken/config.h`.
- Alle Testfälle TC-01 bis TC-42 laufen ohne Hardware, das ist das Sicherheitsnetz für das Refactoring.

## Arbeitsweise

Der Code wurde von einer KI (Claude Code) geschrieben, sie war Driver. Wir waren Navigator: Wir haben jeden Schritt mit Vorher/Nachher und Testergebnis geprüft und vor dem Commit freigegeben. Die Findings hat die KI vorbereitet, wir haben sie besprochen und ausgewählt.

## Regressionstest

Nach jedem Schritt lief `test/run_tests.sh --no-browser` mit den Testfällen TC-01 bis TC-42, dazu wurden die betroffenen Sketches für den Pico W kompiliert.

| Schritt | Logik | Test Doubles | End-to-End | Kompiliert |
|---|---|---|---|---|
| vorher (`bb92a79`) | 236 / 236 | 38 / 38 | 74 / 74 | ja |
| F-01 | 236 / 236 | 38 / 38 | 74 / 74 | ja |
| F-02 | 236 / 236 | 38 / 38 | 74 / 74 | ja |
| F-03 | 236 / 236 | 38 / 38 | 74 / 74 | ja |
| F-05 | 236 / 236 | 38 / 38 | 74 / 74 | ja |
| F-06 | 236 / 236 | 38 / 38 | 74 / 74 | ja |
| F-07 | 236 / 236 | 38 / 38 | 74 / 74 | ja |
| F-08 | 236 / 236 | 38 / 38 | 74 / 74 | ja |

Zusätzlich bei F-02: alte und neue Gebührenberechnung für 201'001 Minutenwerte verglichen, kein Unterschied.

Nicht getestet: auf den echten Picos (Servos, WLAN) und der Browser-Test `test_ui.py` (Playwright ist auf dem PC nicht installiert).

Einzige sichtbare Änderung: Bei `/api/fee` steht `now` nach F-03 weiter vorne im JSON. Namen und Werte sind gleich.

## Was hat das Refactoring erleichtert oder erschwert?

Erleichtert:

- Die automatischen Tests aus A02-01 und der End-to-End-Test: in unter einer Minute wissen wir, ob noch alles geht.
- Logik und Hardware waren schon getrennt, darum brauchte es für die meisten Schritte keinen Pico.

Erschwert:

- Ohne angeschlossene Picos konnten wir die Servos nach F-07 nicht prüfen.
- `Common.h` liegt zweimal im Repository (F-21), jede Änderung muss in beide Ordner.
- Die Tests benutzen `set(int, bool)` und `isOpen(int)`. Damit die Tests als Sicherheitsnetz unverändert bleiben, haben wir diese Signaturen nicht auf `GateId` umgestellt.
