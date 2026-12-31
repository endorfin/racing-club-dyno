# Leistungsprüfstand

Misst, wie ein Carrera-Hybrid-Auto beschleunigt: Das Auto fährt auf einer Rolle, eine Lichtschranke zählt ihre Drehung, und das Display zeigt Tempo, Kurve und Zeiten. Gebaut für den [Carrera Hybrid Racing Club](https://carrera-hybrid-racing-club.de).

![Bereit, laufender Versuch und Ergebnis als Kurve, darunter der laufende Versuch als Tacho, die Zeiten als Tabelle und der Median aus drei Versuchen](docs/screens.png)

> [!NOTE]
> In Entwicklung: Flash-Seite, Updates im WLAN und die Übertragung in den Racing Club fehlen noch.

## Was du brauchst

- einen ESP32 mit 2,8"-Display (240 × 320, ST7789 oder ILI9341) und 4 MB Speicher, zum Beispiel den ESP32-2432S028R ([Amazon](https://www.amazon.de/dp/B0G1N16Q16))
- einen Rollenprüfstand: eine Rolle mit 19 mm Durchmesser und auf ihrer Achse eine Scheibe mit 12 Schlitzen
- eine Gabellichtschranke mit LM393 für 3,3 V
- ein USB-Kabel, das auch Daten überträgt

Die Lichtschranke steckt in der Buchse `CN1`:

| `CN1`  | Lichtschranke                                      |
| ------ | -------------------------------------------------- |
| `GND`  | `GND`                                              |
| `IO22` | `D0`, das Signal für die Messung                   |
| `IO27` | `A0`, nur für die Fehlersuche, darf auch fehlen    |
| `3.3V` | `VCC`                                              |

## Messen

1. Auto auf die Rolle stellen und kurz warten, bis sie stillsteht.
2. Mindestens 10 Sekunden Vollgas geben, dann loslassen: Damit endet der Versuch, und das Ergebnis erscheint. Er endet auch von selbst, wenn das Auto drei Sekunden lang nicht mehr schneller wird.
3. Nach zwei oder drei Versuchen zeigt das Display auch den Median und die Streuung.

Wer in den ersten 10 Sekunden loslässt, sieht „Zu früh vom Gas“; dieser Versuch zählt nicht. „Spitze“ ist das höchste Tempo im Versuch. Die echte Höchstgeschwindigkeit ist es nur, wenn der Versuch von selbst endet; in den Testläufen war das nach 20 bis 27 Sekunden.

Ein Tipp auf das Ergebnis wechselt zwischen Kurve, Tabelle und Median. Im Startbildschirm öffnet ein Tipp die Einstellungen: Darstellung als Kurve oder Tacho, Helligkeit und Ausrichtung.

## So wird gemessen

- Das Tempo gilt im Maßstab 1:50: 1 m/s an der Rolle sind 180 km/h. Von einem Schlitz zum nächsten legt das Auto 4,97 mm zurück, das sind 25 cm in echt.
- Die Scheibe steht am Anfang irgendwo zwischen zwei Schlitzen. Den Startmoment rechnet die Firmware deshalb aus den ersten Impulsen zurück. Er liegt höchstens 0,05 Sekunden daneben, bei jedem Versuch desselben Autos fast gleich.
- Die Schlitze sitzen nie genau gleich weit auseinander. Ihre Abweichungen lernt die Firmware aus jedem Versuch neu.
- Das Auto pendelt auf der Rolle leicht vor und zurück. Das Ergebnis ist darum über 0,3 Sekunden vor und nach jedem Punkt gemittelt.
- Eine Leistung in PS berechnet der Prüfstand nicht: Auf der Rolle fehlen Gewicht und Luftwiderstand.

## Entwickeln

```bash
./build.sh   # Firmware nach dist/, braucht arduino-cli
./test.sh    # Messung prüfen und alle Bildschirme nach build/screens.png zeichnen (Auswahl für diese Seite: docs/screens.png), ohne Board, braucht SDL2 und uv
```

Per USB aufspielen:

```bash
esptool --chip esp32 --baud 460800 write-flash 0x0 dist/dyno-setup.bin
```

Nach jedem Versuch schreibt das Board Zeiten, Impulse und Kurve auf die serielle Schnittstelle (115200 Baud). Dazu nimmt es Kommandos an:

| Kommando                  | Wirkung                                                                 |
| ------------------------- | ----------------------------------------------------------------------- |
| `CMD_DEMO`                | drei Versuche ohne Auto                                                 |
| `CMD_CLEAR`               | Versuche verwerfen                                                      |
| `CMD_EDGES`               | jede Flanke der Lichtschranke seit dem letzten Aufruf, so liegen echte Läufe in `test/runs/` |
| `CMD_SENSOR`              | Zustand der Lichtschranke                                               |
| `CMD_STYLE:<curve\|dial>` | Darstellung                                                             |
| `CMD_TAP:<x>,<y>`         | Tipp auf das Display                                                    |
| `CMD_GET_VERSION`, `CMD_MEMORY` | Version, freier Speicher                                          |

| Datei                                | Aufgabe                                                          |
| ------------------------------------ | ---------------------------------------------------------------- |
| `src/pulses.*`                       | Flanken der Lichtschranke mit Zeitstempel der Hardware           |
| `src/meter.*`                        | Messkern: aus Flanken werden Tempo, Kurve und Zeiten             |
| `src/session.*`                      | Versuche, Median und Streuung                                    |
| `src/app.*`, `src/screens.*`         | Seiten und Bildschirme                                           |
| `src/display.*`, `src/touch.*`       | Displaychip, Zeichnen in Streifen, Tippen                        |
| `src/fonts.h`                        | erzeugt von `tools/assets.py`                                    |

`partitions.csv` ist nach dem ersten Release endgültig.

## Herkunft

Display, Touch und Bauskripte stammen aus dem [Renndisplay](https://github.com/endorfin/racing-club-race-display) und stehen wie dort unter der [MIT-Lizenz](LICENSE).
