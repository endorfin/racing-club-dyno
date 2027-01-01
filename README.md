# Leistungsprüfstand

Misst, wie ein Carrera-Hybrid-Auto beschleunigt: Das Auto fährt auf einer Rolle, eine Gabellichtschranke zählt ihre Drehung, und das Display zeigt Tempo, Kurve und Zeiten. Gebaut für den [Carrera Hybrid Racing Club](https://carrera-hybrid-racing-club.de).

![Bereit, laufender Versuch und Ergebnis als Kurve, darunter der laufende Versuch als Tacho, die Zeiten als Tabelle und der Median aus drei Versuchen](docs/screens.png)

> [!NOTE]
> Im Racing Club ist der Leistungsprüfstand noch nicht freigeschaltet. Messen geht auch ohne.

## Was du brauchst

- einen ESP32 mit 2,8"-Display (240 × 320, ST7789 oder ILI9341) und 4 MB Speicher, zum Beispiel den ESP32-2432S028R ([Amazon](https://www.amazon.de/dp/B0G1N16Q16))
- einen Rollenprüfstand: eine Rolle mit 19 mm Durchmesser und auf ihrer Achse eine Scheibe mit 12 Schlitzen, zum Beispiel vom Leistungsprüfstand von [DesignLab](https://www.designlab-shop.de). Damit ist diese Firmware entstanden
- eine Gabellichtschranke mit LM393 für 3,3 V
- ein USB-Kabel, das auch Daten überträgt
- einen Computer mit Chrome oder Edge, nur zum Aufspielen

> [!IMPORTANT]
> Nimm für diese Firmware ein eigenes Display und lass das Original unverändert: Das Aufspielen löscht die Firmware von DesignLab. Willst du trotzdem das Original nehmen, [sichere es vorher](#original-sichern-und-wiederherstellen). Dieses Projekt gehört nicht zu DesignLab.

Die Gabellichtschranke steckt in der Buchse `CN1`:

| `CN1`  | Gabellichtschranke               |
| ------ | -------------------------------- |
| `GND`  | `GND`                            |
| `IO22` | `D0`, das Signal für die Messung |
| `IO27` | `A0`, wird nicht gebraucht       |
| `3.3V` | `VCC`                            |

Zum ersten Aufspielen öffnest du die [Flash-Seite](https://endorfin.github.io/racing-club-dyno/) in Chrome oder Edge. Danach bekommt der Prüfstand Updates über sein WLAN.

## Original sichern und wiederherstellen

`backup.sh` liest den ganzen Speicher des Boards aus und spielt ihn später wieder zurück. Es läuft unter macOS und Linux und braucht [esptool](https://docs.espressif.com/projects/esptool/) ab Version 5:

```bash
pipx install esptool
git clone https://github.com/endorfin/racing-club-dyno.git
cd racing-club-dyno
```

Schließ das Board per USB an, **bevor** du diese Firmware aufspielst, und sichere es:

```bash
./backup.sh
```

Das dauert gut sechs Minuten. Danach liegt die Sicherung in `backups/`, benannt nach der MAC-Adresse des Boards, und ist mit dem Board verglichen. So kommt sie zurück:

```bash
./backup.sh restore
```

Das überschreibt alles auf dem Board, auch die Einstellungen dieser Firmware. Das Skript schreibt eine Sicherung nur auf das Board, von dem sie stammt. Bricht es ab, starte es einfach noch einmal.

> [!WARNING]
> Gib die Sicherung nicht weiter: Sie enthält die Firmware von DesignLab mit deiner Lizenz und vielleicht dein WLAN-Passwort. Heb eine Kopie außerhalb dieses Ordners auf, zusammen mit der Datei `.sha256`.

## Messen

1. Auto auf die Rolle stellen und kurz warten, bis sie stillsteht.
2. Mindestens 10 Sekunden Vollgas geben, dann loslassen: Damit endet der Versuch, und das Ergebnis erscheint. Er endet auch von selbst, wenn das Auto drei Sekunden lang nicht mehr schneller wird.
3. Nach zwei oder drei Versuchen zeigt das Display auch den Median und die Streuung.

Wer in den ersten 10 Sekunden loslässt, sieht „Zu früh vom Gas“; dieser Versuch zählt nicht. „Spitze“ ist das höchste Tempo im Versuch. Die echte Höchstgeschwindigkeit ist es nur, wenn der Versuch von selbst endet; in den Testläufen war das nach 20 bis 27 Sekunden.

Die Rolle muss frei laufen: Schubs sie ohne Auto mit dem Finger an, sie sollte noch mehrere Umdrehungen weiterdrehen. Steht sie sofort wieder, bremst sie das Auto, und die Spitze liegt unter der in der App.

Ein Tipp auf das Ergebnis wechselt zwischen Kurve, Tabelle und Median. Der Knopf oben rechts öffnet das Menü: Dort schaltest du zwischen Kurve und Tacho um, verwirfst den letzten Versuch oder beginnst eine neue Messreihe. Unter „Einstellungen“ stehen Helligkeit, Ausrichtung und WLAN. Während eines Versuchs kannst du ihn im Menü abbrechen, er zählt dann nicht.

Nach dem Einschalten läuft das Logo einmal durch, und nach einer Minute ohne Bedienung erscheint es wieder. Ein Tipp oder eine Drehung der Rolle holt den Startbildschirm, du kannst auch direkt Vollgas geben.

## Im Racing Club

In der Garage öffnest du beim Auto das Menü und darin „Leistungsprüfstand“. „Messung starten“ verbindet den Prüfstand per Bluetooth; Kurve und Tacho laufen live mit, danach speicherst du die Messung beim Auto. Das geht mit Chrome oder Edge, auf iPhone und iPad mit der App Bluefy.

## WLAN und Updates

Messen geht ohne WLAN. Es ist für die Seite des Prüfstands und für Updates da.

1. Im Menü unter „Einstellungen“ auf „WLAN einrichten“ tippen, den Code mit dem Handy scannen und verbinden. Manche Handys öffnen die Seite des Prüfstands dann von selbst, beim iPhone öffnest du Safari.
2. Dort das eigene WLAN eintragen. Der Prüfstand startet neu und zeigt seine neue Adresse, wieder mit einem Code. Später stehen beide in den Einstellungen.

Auf der Seite stellst du auch Durchmesser und Schlitze deiner Rolle ein. Zeigt der Prüfstand eine andere Spitze als die Carrera-App, gleichst du ihn dort ab:

1. Prüfen, ob die Rolle frei läuft. Bremst sie das Auto, hilft kein Abgleich.
2. Dasselbe Auto auf der Bahn und auf der Rolle mit Vollgas fahren. Auf der Rolle nicht loslassen, bis der Versuch von selbst endet, sonst ist die Spitze zu niedrig.
3. Auf der Seite unter „Rolle“ beide Werte eintragen und auf „Abgleichen“ tippen.

Der Prüfstand rechnet daraus den Durchmesser neu aus. Der Pfeil im Feld „Durchmesser“ stellt die üblichen 19 mm wieder ein. Jede Änderung an Durchmesser oder Schlitzen verwirft die bisherigen Versuche.

Bleibt der Bildschirm weiß, ist das Bild gespiegelt oder sind die Farben falsch, hilft „Bild stimmt nicht?“. Das WLAN trägst du dann über die Flash-Seite ein.

Kurz nach dem Start und danach täglich sucht der Prüfstand nach einer neuen Version. Das dauert ein paar Sekunden; solange unten „Sucht nach Updates“ steht, misst er nicht. Gibt es eine neue Version, fragt er auf dem Display, ob er sie installieren soll. Das dauert etwa eine Minute, auch dabei misst er nicht. „Später“ blendet die Frage bis zur nächsten Suche aus; installieren kannst du trotzdem jederzeit in den Einstellungen. Startet die neue Version nicht oder kommt sie nicht ins WLAN, kehrt der Prüfstand zur alten zurück und bietet an, es nochmal zu versuchen.

## So wird gemessen

- Das Tempo gilt im Maßstab 1:50: 1 m/s an der Rolle sind 180 km/h. Von einem Schlitz zum nächsten legt das Auto 4,97 mm zurück, das sind 25 cm in echt.
- Die Scheibe steht am Anfang irgendwo zwischen zwei Schlitzen. Den Startmoment rechnet die Firmware deshalb aus den ersten Impulsen zurück. Er liegt höchstens 0,05 Sekunden daneben, bei jedem Versuch desselben Autos fast gleich.
- Die Schlitze sitzen nie genau gleich weit auseinander. Ihre Abweichungen lernt die Firmware aus jedem Versuch neu.
- Das Auto pendelt auf der Rolle leicht vor und zurück. Das Ergebnis ist darum über 0,3 Sekunden vor und nach jedem Punkt gemittelt.
- Eine Zeit bis 50 km/h gibt es nicht: Das Auto springt beim Anfahren sofort auf 40 bis 55 km/h, der Wert wäre Zufall.
- Eine Leistung in PS berechnet der Prüfstand nicht: Auf der Rolle fehlen Gewicht und Luftwiderstand.

## Bluetooth

Der Gerätename ist `Dyno-` und vier Zeichen der MAC-Adresse. Nachrichten haben höchstens 244 Byte, Kommandos 64. Der Prüfstand nimmt eine Verbindung an; solange sie besteht, finden andere Geräte ihn nicht.

|                  | UUID                                   |
| ---------------- | -------------------------------------- |
| Service          | `6E400001-B5A3-F393-E0A9-E50E24DCCA9C` |
| RX (Write)       | `6E400002-B5A3-F393-E0A9-E50E24DCCA9C` |
| TX (Read/Notify) | `6E400003-B5A3-F393-E0A9-E50E24DCCA9C` |

`CMD_LIVE:1` schaltet die Übertragung ein, `CMD_LIVE:0` oder das Ende der Verbindung wieder aus. Solange sie läuft, schickt der Prüfstand von selbst (Protokoll 1):

| Nachricht                                                   | Bedeutung                                                                                                                                                               |
| ----------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `MSG_STATE:<ready\|rolling\|run>`                           | Die Rolle steht, läuft aus oder misst. Damit beginnt eine neue Kurve.                                                                                                   |
| `MSG_CURVE:<n>,<tempo>,<tempo>,…`                           | Tempo in Zehntel km/h, eins je 0,1 Sekunden; `n` ist die Stelle des ersten                                                                                              |
| `MSG_RUN:<counts\|lifted>,points=…,top=…,0-100=…,100-200=…` | Der Versuch zählt oder endete zu früh. Dazu Länge der Kurve, Spitze in Zehntel km/h und Zeiten in ms bis 100, 150 und 200 km/h und von 100 bis 200; was nicht erreicht wurde oder nicht mehr hineinpasst, fehlt |

Nach `MSG_RUN` kommt die nachgerechnete Kurve noch einmal ganz, dann der nächste Zustand. Reißt die Verbindung während eines Versuchs ab, liefert das nächste `CMD_LIVE:1` seine Kurve von vorn oder das fertige Ergebnis, solange es auf dem Display steht.

| Kommando                | Antwort oder Wirkung                                                                                  |
| ----------------------- | ----------------------------------------------------------------------------------------------------- |
| `CMD_GET_VERSION`       | `MSG_GET_VERSION:<version>`                                                                           |
| `CMD_GET_CONFIG`        | Version, `MSG_GET_PROTOCOL:1`, `MSG_GET_GAUGE:<durchmesser in mm>,<schlitze>`, dann `MSG_GET_CONFIG:OK` |
| `CMD_DEMO`, `CMD_CLEAR` | Versuche ohne Auto, bis `CMD_CLEAR` sie beendet und alle Versuche verwirft                            |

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
| `CMD_DEMO`                           | Versuche ohne Auto, bis `CMD_CLEAR` kommt                                                                                            |
| `CMD_CLEAR`                          | Versuche verwerfen                                                                                                                   |
| `CMD_EDGES:<1\|0>`                   | jede Flanke mitschreiben: Mikrosekunden seit der letzten und der neue Zustand; so entstanden die Läufe in `test/runs/`               |
| `CMD_SENSOR`                         | Zustand der Gabellichtschranke                                                                                                       |
| `CMD_STYLE:<curve\|dial>`            | Darstellung                                                                                                                          |
| `CMD_TAP:<x>,<y>`                    | Tipp auf das Display                                                                                                                 |
| `CMD_MEMORY`                         | freier Speicher                                                                                                                      |
| `CMD_GET_VERSION`, `CMD_GET_CONFIG`  | wie über Bluetooth                                                                                                                   |
| `SCAN`                               | WLANs in der Nähe                                                                                                                    |
| `CONFIG {"ssid":"…","password":"…"}` | WLAN ausprobieren und speichern, wenn die Verbindung klappt                                                                          |

| Datei                                                     | Aufgabe                                                 |
| --------------------------------------------------------- | ------------------------------------------------------- |
| `src/pulses.*`                                            | Flanken der Gabellichtschranke mit Zeitstempel der Hardware |
| `src/meter.*`                                             | Messkern: aus Flanken werden Tempo, Kurve und Zeiten    |
| `src/session.*`                                           | Versuche, Median und Streuung                           |
| `src/app.*`, `src/screens.*`                              | Seiten und Bildschirme                                  |
| `src/display.*`, `src/touch.*`                            | Displaychip, Zeichnen in Streifen, Tippen               |
| `src/bluetooth.*`, `src/live.*`                           | Verbindung zum Racing Club und was er live bekommt      |
| `src/network.*`, `src/web.*`, `src/device.*`, `page.html` | WLAN und Seite des Prüfstands                           |
| `src/update.*`                                            | signierte Updates mit Rückfall auf die alte Version     |
| `src/fonts.h`, `src/logo.h`                               | erzeugt von `tools/assets.py`                           |
| `site/`                                                   | Flash-Seite, lokal mit `python3 firmware/serve-site.py` |

Während eines Versuchs nimmt die Geräteseite nichts an, WLAN und Updates warten: Schreiben in den Flash und die Suche nach WLANs kosten Impulse. Neben Bluetooth reicht der Speicher nicht für eine sichere Verbindung: Für die Suche nach Updates schaltet der Prüfstand Bluetooth für ein paar Sekunden ab und misst so lange nicht. Er sucht nur, wenn GitHub erreichbar und der Racing Club nicht verbunden ist. Das Einrichtungs-WLAN nimmt Bluetooth die Antenne weg und öffnet sich dann nur, wenn am Gerät jemand die WLAN-Seite aufruft.

`partitions.csv`, die Dateinamen im Release und der Signierschlüssel sind nach dem ersten Release endgültig. Der Schlüssel liegt nur unter `~/.config/racing-club-dyno/signing-key.pem`. **Geht er verloren, muss jeder Prüfstand für ein Update ans USB-Kabel.** Eine Kopie gehört in den Passwortmanager.

## Herkunft

Display, Touch, Bluetooth, Netzwerk, Geräteseite, Updates und Bauskripte stammen aus dem [Renndisplay](https://github.com/endorfin/racing-club-race-display) und stehen wie dort unter der [MIT-Lizenz](LICENSE).
