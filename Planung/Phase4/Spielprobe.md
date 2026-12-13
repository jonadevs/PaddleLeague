# Paddle League · Offline-Duell

Im freien Training startet **Enter** das Duell. Am Controller öffnet **Menu / Options** die Einstellungen. Mit **View / Create** wechselst du zwischen Duell und Training. Du verteidigst Mint und schießt auf Kupfer. Nach dem Abpfiff startet **Enter** oder **A / Kreuz** die Revanche.

## Spielbilder aus Unreal Engine 5.9

Die folgenden Aufnahmen stammen aus dem gerenderten Test mit vorgegebenen Spielsituationen. Klicke auf ein Bild für die volle Größe.

| Anstoß | Abwehr des Bots |
| --- | --- |
| [![Startaufstellung](Kickoff.png)](Kickoff.png) | [![Bot fängt den Schuss vor seinem Tor ab](Save.png)](Save.png) |
| **Führung** | **Letzter Ball** |
| [![Schuss ins kupferfarbene Tor](Goal.png)](Goal.png) | [![Ball bei abgelaufener Uhr im Flug](LastBall.png)](LastBall.png) |
| **Verlängerung der Revanche** | **Entscheidung** |
| [![Bot setzt zum Schuss an](Overtime.png)](Overtime.png) | [![Der Bot gewinnt die Revanche](GoldenGoal.png)](GoldenGoal.png) |

Der Bot fing den vorgegebenen Schuss nach rund 1,1 Sekunden ab und spielte den Ball zurück. Anschließend prüfte der Test leichtere Rempler, Ausfälle beider Autos bei Höchsttempo und ihre Rückkehr nach jeweils 2,5 Sekunden. Das erste Spiel endete [2:0](Win.png). Der letzte Schuss war bei 0:00 noch in der Luft und zählte. In der Revanche führte der erste Bodenkontakt nach Ablauf der Uhr beim Stand von 0:0 zur Verlängerung. Der Bot schoss das entscheidende Tor. Für diese beiden Schlussphasen setzte der Test die Uhr gezielt kurz vor Ablauf.

## Drei vollständige Spiele

In jedem Langtest lief die Spieluhr über die vollen fünf Minuten. Der simulierte Spieler wechselte zwischen Abwarten und einem Anstoß mit Boost. Nach dem ersten Kontakt ließ er die Tasten los. Die Ergebnisse zeigen, wie der Bot bei wenig Gegenwehr spielt. Seine Stärke gegen einen menschlichen Spieler lässt sich daraus nur bedingt ableiten.

| Simulationsschritte pro Sekunde | Spieler – Bot | Spielzeit inklusive letztem Ball | Registrierte Treffer am Ball | Längste Zeit ohne registrierten Treffer |
| ---: | ---: | ---: | ---: | ---: |
| 30 | 3 – 6 | 300,00 s | 101 | 35,0 s |
| 60 | 0 – 3 | 300,00 s | 90 | 18,4 s |
| 120 | 4 – 17 | 300,37 s | 119 | 9,0 s |

Die Messung erfasst kräftige Autokontakte. Leichtes Schieben kann unter der Erkennungsschwelle bleiben. Die größte Schwäche des Bots sind enge Wendemanöver an Banden und Pfosten. Dort braucht er mitunter mehrere Anläufe, bis er wieder an den Ball kommt.

Bei jeder Schrittweite bestanden alle 14 Tests. Die Filter heißen `PaddleLeague.Duel.MatchFlow`, `PaddleLeague.MatchDuration` und `PaddleLeague.Practice`. Die [Projektanleitung](../../README.md) beschreibt den Start der Tests.
