# Leistungsprüfstand

Misst, wie ein Carrera-Hybrid-Auto beschleunigt: Das Auto fährt auf einer Rolle, eine Lichtschranke zählt ihre Drehung, und das Display zeigt Tempo, Kurve und Zeiten. Gebaut für den [Carrera Hybrid Racing Club](https://carrera-hybrid-racing-club.de).

![Bereit, laufender Versuch und Ergebnis als Kurve, darunter der laufende Versuch als Tacho, die Zeiten als Tabelle und der Median aus drei Versuchen](docs/screens.png)

> [!NOTE]
> In Entwicklung: Das erste Release mit der Flash-Seite und die Übertragung in den Racing Club fehlen noch.

## Was du brauchst

- einen ESP32 mit 2,8"-Display (240 × 320, ST7789 oder ILI9341) und 4 MB Speicher, zum Beispiel den ESP32-2432S028R ([Amazon](https://www.amazon.de/dp/B0G1N16Q16))
- einen Rollenprüfstand: eine Rolle mit 19 mm Durchmesser und auf ihrer Achse eine Scheibe mit 12 Schlitzen
- eine Gabellichtschranke mit LM393 für 3,3 V
- ein USB-Kabel, das auch Daten überträgt
- einen Computer mit Chrome oder Edge, nur zum Aufspielen

Die Lichtschranke steckt in der Buchse `CN1`:

| `CN1`  | Lichtschranke                    |
| ------ | -------------------------------- |
| `GND`  | `GND`                            |
| `IO22` | `D0`, das Signal für die Messung |
| `IO27` | `A0`, wird nicht gebraucht       |
| `3.3V` | `VCC`                            |

Zum ersten Aufspielen öffnest du die [Flash-Seite](https://endorfin.github.io/racing-club-dyno/) in Chrome oder Edge. Danach bekommt der Prüfstand Updates über sein WLAN.

## Messen

1. Auto auf die Rolle stellen und kurz warten, bis sie stillsteht.
2. Mindestens 10 Sekunden Vollgas geben, dann loslassen: Damit endet der Versuch, und das Ergebnis erscheint. Er endet auch von selbst, wenn das Auto drei Sekunden lang nicht mehr schneller wird.
3. Nach zwei oder drei Versuchen zeigt das Display auch den Median und die Streuung.

Wer in den ersten 10 Sekunden loslässt, sieht „Zu früh vom Gas“; dieser Versuch zählt nicht. „Spitze“ ist das höchste Tempo im Versuch. Die echte Höchstgeschwindigkeit ist es nur, wenn der Versuch von selbst endet; in den Testläufen war das nach 20 bis 27 Sekunden.

Die Rolle muss frei laufen: Schubs sie ohne Auto mit dem Finger an, sie sollte noch mehrere Umdrehungen weiterdrehen. Steht sie sofort wieder, bremst sie das Auto, und die Spitze liegt unter der in der App.

Ein Tipp auf das Ergebnis wechselt zwischen Kurve, Tabelle und Median. Im Startbildschirm öffnet ein Tipp das Menü mit Darstellung (Kurve oder Tacho), Helligkeit, Ausrichtung und WLAN.

## WLAN und Updates

Messen geht ohne WLAN. Es ist für die Seite des Prüfstands und für Updates da.

1. Im Menü auf „WLAN einrichten“ tippen, den Code mit dem Handy scannen und verbinden. Manche Handys öffnen die Seite des Prüfstands dann von selbst, beim iPhone öffnest du Safari.
2. Dort das eigene WLAN eintragen. Der Prüfstand startet neu und zeigt seine neue Adresse, wieder mit einem Code. Später stehen beide im Menü.

Auf der Seite stellst du auch Durchmesser und Schlitze deiner Rolle ein. Bleibt der Bildschirm weiß, ist das Bild gespiegelt oder sind die Farben falsch, hilft „Bild stimmt nicht?“. Das WLAN trägst du dann über die Flash-Seite ein.

Kurz nach dem Start und danach täglich sucht der Prüfstand nach einer neuen Version. Gibt es eine, steht unten im Startbildschirm ein gelber Knopf zum Installieren. Das dauert etwa eine Minute, solange misst er nicht.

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
node firmware/preview.mjs   # Seite des Prüfstands ohne Gerät, http://127.0.0.1:4752/?state=wifi
```

Per USB aufspielen:

```bash
esptool --chip esp32 --baud 460800 write-flash 0x0 dist/dyno-setup.bin
```

Nach jedem Versuch schreibt das Board Zeiten, Impulse und Kurve auf die serielle Schnittstelle (115200 Baud). Dazu nimmt es Kommandos an:

| Kommando                             | Wirkung                                                                                                                              |
| ------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------ |
| `CMD_DEMO`                           | drei Versuche ohne Auto                                                                                                              |
| `CMD_CLEAR`                          | Versuche verwerfen                                                                                                                   |
| `CMD_EDGES`                          | jede Flanke der Lichtschranke seit dem letzten Aufruf, der erste startet nur die Aufzeichnung; so liegen echte Läufe in `test/runs/` |
| `CMD_SENSOR`                         | Zustand der Lichtschranke                                                                                                            |
| `CMD_STYLE:<curve\|dial>`            | Darstellung                                                                                                                          |
| `CMD_TAP:<x>,<y>`                    | Tipp auf das Display                                                                                                                 |
| `CMD_GET_VERSION`, `CMD_MEMORY`      | Version, freier Speicher                                                                                                             |
| `SCAN`                               | WLANs in der Nähe                                                                                                                    |
| `CONFIG {"ssid":"…","password":"…"}` | WLAN ausprobieren und speichern, wenn die Verbindung klappt                                                                          |

| Datei                                                     | Aufgabe                                                 |
| --------------------------------------------------------- | ------------------------------------------------------- |
| `src/pulses.*`                                            | Flanken der Lichtschranke mit Zeitstempel der Hardware  |
| `src/meter.*`                                             | Messkern: aus Flanken werden Tempo, Kurve und Zeiten    |
| `src/session.*`                                           | Versuche, Median und Streuung                           |
| `src/app.*`, `src/screens.*`                              | Seiten und Bildschirme                                  |
| `src/display.*`, `src/touch.*`                            | Displaychip, Zeichnen in Streifen, Tippen               |
| `src/network.*`, `src/web.*`, `src/device.*`, `page.html` | WLAN und Seite des Prüfstands                           |
| `src/update.*`                                            | signierte Updates mit Rückfall auf die alte Version     |
| `src/fonts.h`                                             | erzeugt von `tools/assets.py`                           |
| `site/`                                                   | Flash-Seite, lokal mit `python3 firmware/serve-site.py` |

Während eines Versuchs nimmt die Geräteseite nichts an, WLAN und Updates warten: Schreiben in den Flash und die Suche nach WLANs kosten Impulse.

`partitions.csv`, die Dateinamen im Release und der Signierschlüssel sind nach dem ersten Release endgültig. Der Schlüssel liegt nur unter `~/.config/racing-club-dyno/signing-key.pem`. **Geht er verloren, muss jeder Prüfstand für ein Update ans USB-Kabel.** Eine Kopie gehört in den Passwortmanager.

## Herkunft

Display, Touch, Netzwerk, Geräteseite, Updates und Bauskripte stammen aus dem [Renndisplay](https://github.com/endorfin/racing-club-race-display) und stehen wie dort unter der [MIT-Lizenz](LICENSE).
