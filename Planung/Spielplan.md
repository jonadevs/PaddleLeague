# Paddle League · Spielplan

**Entwurf zur Besprechung · 13. Dezember 2026**  
Die Umsetzung wartet auf dein Feedback. Ich würde das freie Training in der vorhandenen Halle ausbauen. Als erstes Ziel schlage ich einen Spielzug vor, bei dem fast alle wichtigen Mechaniken zusammenspielen.

> Den Ball die Bande hochspielen, hinterherfahren, von der Wand abspringen, in der Luft nachsetzen und auf den Rädern weiterfahren. Dabei behältst du den Ball im Blick.

## Was der Spieltest gezeigt hat

| Nach einem Tor | An der rechten Seitenwand |
| --- | --- |
| [![Startposition mit freier Sicht auf Ball und Tor](Anstoss.png)](Anstoss.png) | [![Der Unterboden verdeckt den Ball](Seitenwand.png)](Seitenwand.png) |
| Der Boost-Schuss zählt. Auto und Ball stehen wieder bereit. | In beiden Versuchen füllt der Unterboden fast das ganze Bild aus. Der Ball verschwindet. |

**Zum Nachstellen** die Ballkamera mit `V` aktivieren, mit `R` zurücksetzen. Aus dem Stand knapp eine Sekunde `W + D` halten, dann gut eine Sekunde geradeaus mit `W + Umschalt links` boosten. Beide Bilder stammen aus dem laufenden Unreal-Projekt.

## Was schon funktioniert und wo es hakt

| Bereich | Vorhanden | Nächste Lücke |
| --- | --- | --- |
| Fahren | Gas, Rückwärtsfahrt, Gegenbremsen, Powerslide, Boost | Nach dem Boost regelt selbst Vollgas das Auto aktiv aufs normale Tempo zurück. Die maximale Drehrate steigt nur im unteren Geschwindigkeitsbereich. |
| Arena und Kamera | Gerundete Ecken, Rampen, geschlossene Halle, Verfolger- und Ballkamera | Die Fahrflächenprüfung schließt senkrechte Wände und die Decke aus. Die Kamera kann zwischen Wand und Auto geraten. |
| Sprung und Flug | Variable Sprunghöhe, Doppelsprung, Richtungsflips mit Abbruch, freie und gerichtete Air Rolls | Nach dem Absprung fehlt eine Zeitgrenze für den zweiten Sprung. Beim bloßen Ablösen gibt es keinen eigenen Flip. Ein neutraler Luftsprung geht unabhängig von der Autolage senkrecht nach oben. |
| Ball und Boost | Abpraller, Bodenring, leichte Hilfe beim Balancieren auf dem Dach, sechs Pads mit je 25 Boost | Schieben, Schießen und Mitnehmen gezielt abstimmen. Bislang gibt es nur eine Pad-Art. |
| Spielablauf | Tastatur, speicherbare Controllerbelegung, Torerkennung auf beiden Seiten, Reset | Beide Tore erhöhen denselben Trainingszähler. Gegner, getrennte Punkte und Spielzeit fehlen. |

## Reihenfolge nach deiner Freigabe

### 1 · Wandfahrt und Kamera gemeinsam lösen

Die bisherigen Messpunkte durch Kontaktprüfungen an den vier Radpositionen ergänzen. Lenken, Haftung und Absprung an der befahrenen Fläche ausrichten. Bei Platzmangel die Kamera seitlich oder höher führen und weich zurückholen. Bestehende Tastenbelegung beibehalten.

**Spielprobe** · Beide Seitenwände hochfahren, dort lenken, abspringen und landen. Das klappt mit und ohne Ballkamera, auch in der Ecke. Der Unterboden blockiert die Sicht nicht mehr.

### 2 · Tempo, Sprünge und Landungen abstimmen

Beim Loslassen des Boosts mehr Schwung erhalten. Bremsweg, Kurvenradius und Grip nach dem Drift zusammen abstimmen. Höchsttempo durch eine kurze Leuchtspur anzeigen. Absprung, Ablösen von Wand oder Decke und Landung unterscheiden. Zeitfenster und Richtung des zweiten Sprungs daran koppeln. Den Übergang zur Decke abrunden. Kleine und große Boost-Pads über die vorhandene Pad-Logik anbieten.

**Spielprobe** · Eine enge Driftwende, ein schneller Luftstart, ein abgebrochener Rückwärtsflip mit Landung in Fahrtrichtung und ein später Flip nach dem Ablösen von der Decke sind gezielt möglich.

### 3 · Ballkontakte spürbar machen und die Übersicht verbessern

Vom gleichen Startpunkt aus den Ball langsam schieben, hart schießen, seitlich treffen und vom Dach hochspielen. Prüfen, wie sich Tempo und Treffpunkt auf Flugrichtung, Höhe und Abpraller auswirken. Die Balancehilfe so dosieren, dass der Ball beim Richtungswechsel auch herunterrollen kann.

Mint und Kupfer beibehalten. Den Boden etwas abdunkeln, Kontaktschatten ergänzen, Räder sichtbar drehen und lenken lassen. Motor, Boost, Ballkontakt und Tor jeweils hörbar machen. Kameradistanz, Sichtfeld und Stick-Totzone einstellbar machen. Einen kurzen Blick nach hinten ermöglichen.

**Spielprobe** · Der Wandspielzug vom Anfang gelingt wiederholt. Damit ist das erste Trainingsziel erreicht.

**Späterer Techniktest** · [Air Dribble, Double Touch und Flip Reset](https://www.rocketleague.com/news/training-pack-refresh---rocket-league-academy-study-hall) sollen aus Timing und Physik entstehen. Beim [Flip Reset](https://www.rocketleague.com/news/rocket-league-patch-notes-v2-66?lang=en) erhältst du durch gezielten Radkontakt mit dem Ball wieder einen Flip. Dafür braucht das Auto eine eigene Kontakterkennung am Ball.

### 4 · Danach ein vollständiges Offline-Duell

Als ersten Matchmodus schlage ich ein 1 gegen 1 mit einem einfachen Bot vor, der angreift und sein Tor verteidigt. Startplätze, Boost-Pads und Resets müssen dafür beide Fahrzeuge berücksichtigen. Beide Autos können sich anrempeln. Bei einem direkten Treffer mit Höchsttempo kann ein Auto kurz ausfallen und wieder ins Spiel kommen.

**Spielprobe** · Ein Match läuft vom Countdown bis zum Abpfiff. Die Uhr zählt ab dem ersten Ballkontakt fünf Minuten herunter. Beide Seiten haben einen eigenen Torstand. Nach jedem Tor folgt eine kurze Pause mit neuem Anstoß. Bei abgelaufener Zeit kann ein fliegender Ball noch ins Tor gehen. Bei Gleichstand entscheidet das nächste Tor. Danach ist eine Revanche möglich. Freies Training bleibt separat verfügbar.

Online-Spiel, weitere Teamgrößen, Ranglisten, Replays, Garage und zusätzliche Arenen bleiben vorerst offen. Falls Online-Duelle früh wichtig sind, sollte das vor Schritt 4 feststehen.

## Wie wir den Fortschritt prüfen

Alle sieben Tests aus `PaddleLeague.Practice` bestanden im Standardlauf und mit Obergrenzen von 30, 60 und 120 FPS. Die Tests liefen ohne Grafik. Sie belegen Grundfunktionen, aber weder identisches Fahrgefühl bei jeder Bildrate noch freie Sicht. Der [Rampentest](../Source/PaddleLeague/Private/PaddlePracticeTest.cpp#L175) misst Höhe und Nähe zur Wand. Der [Kameratest](../Source/PaddleLeague/Private/PaddlePracticeTest.cpp#L123) prüft die Blickrichtung. Deshalb ergänzen wir nach Freigabe eine Fahrt entlang der Wand mit Sichtprüfung und vergleichen Bremsweg, Sprunghöhe und Ballflug bei denselben Eingaben.

Technische Einstiegspunkte sind [Fahrflächen](../Source/PaddleLeague/Private/PaddleCar.cpp#L334), [Kamera](../Source/PaddleLeague/Private/PaddleCar.cpp#L429), [Dachkontrolle](../Source/PaddleLeague/Private/PaddleBall.cpp#L106), [Boost-Pads](../Source/PaddleLeague/Private/PaddleArena.cpp#L63) und [Torwertung](../Source/PaddleLeague/Private/PaddleGameMode.cpp#L57).

## Dein Feedback

- Passt Wandfahrt mit Kamera als erste Änderung, oder stört dich im Moment etwas anderes stärker?
- Möchtest du zuerst das freie Training abstimmen oder schon früher gegen einen Gegner spielen?
