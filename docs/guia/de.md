# Handbuch von Nora's Broadcaster

## In fünf Schritten starten

1. **Füge hinzu, was du zeigen willst.** Klicke in {Fuentes} auf **+** und wähle Bildschirm, Fenster, Spiel, Kamera, Bild, Text, Link oder Widget.
2. **Ordne es in der Vorschau an.** Zum Verschieben ziehen, an den Ecken größer oder kleiner machen.
3. **Füge deine Plattformen hinzu.** Klicke in {Destinos} auf **+**, wähle Twitch, YouTube, Kick, TikTok oder einen anderen Server und füge den Streamschlüssel ein. Er liegt im sicheren Speicher deines Systems.
4. **Gib deine Chatkanäle ein.** Der Kanalname oder der Link reicht. Du musst dich nicht anmelden.
5. Klicke auf {Transmitir}, {Grabar} oder beides.

Die Sprache der App änderst du in {Ajustes}, {General}.

## Vorschau

| Ich will | So geht es |
|---|---|
| Eine Quelle verschieben | Ziehen. Sie rastet an Rändern und Mitte ein |
| Größer oder kleiner machen | An einer Ecke oder Seite ziehen |
| Frei verzerren | **Umschalt** halten und an einer Ecke oder Seite ziehen |
| Zuschneiden | **Alt** halten und an einer Ecke oder Seite ziehen |
| Nur einen Teil zeigen | **Alt** halten und einen Rahmen über die Quelle ziehen |
| Einen Namen ändern | Doppelklick auf die Szene oder den Ton. Bei einer Quelle Rechtsklick und {Cambiar nombre} |
| Zwei Teile derselben Sache zeigen, etwa Leben und Inventar | Den ersten Teil wählen, die Quelle duplizieren und den anderen wählen |
| Drehen | Am Punkt oben ziehen |
| Rückgängig und wiederholen | Strg+Z und Strg+Y |

{Horizontal} und {Vertical} sind gleichzeitig zu sehen und werden gleichzeitig gestreamt. Eine verknüpfte Szene wechselt in beiden.

## Dein Spiel aufnehmen

- {Captura de juego} zeigt nur das Spiel. Öffnest du das Windows-Menü oder ein anderes Fenster darüber, sehen es deine Zuschauer nicht.
- {Captura de pantalla} zeigt alles, was du auf dem Monitor siehst.
- Bleibt das Bild schwarz, öffne die Eigenschaften der Quelle und ändere {Método de captura}.
- Mit {Motor de Nora} und einer NVIDIA-Karte wird die Farbe, die du bei NVIDIA eingestellt hast, von selbst übernommen. Mit AMD oder Intel erhöhst du {Viveza de los colores}, bis die Vorschau wie dein Spiel aussieht.

## Ton

Jeder Ton hat Lautstärke, Stummschaltung und Pegelanzeige und lässt sich beim Streamen oder Aufnehmen ändern. Unter **⋯** findest du Filter, Verzögerung, Spuren und ob du ihn hören willst.

## Chat, Stimme und deine Links

Du kannst nur den Teil machen, der dich interessiert. Nichts davon fragt nach deinem Passwort oder einer Anmeldung in der App.

### 1. Den Chat deiner Kanäle lesen

1. Öffne {Ajustes}, {Chat y bot}.
2. Gib bei {Tus canales} deinen Kanalnamen ein oder füge den Link ein.
3. Geh zurück zum Studio. Die Nachrichten erscheinen im Feld {Chat}.

![canales]

TikTok hat nur während eines Livestreams einen Chat. Die App prüft jede Minute, ob du schon begonnen hast.

### 2. Die Stimme des Bots wählen

1. Scrolle auf derselben Seite zu {Voz del bot}.
2. Lade unter {Voces nuevas} die Stimmen einmal herunter. Sie sind kostenlos, klingen am besten und funktionieren danach ohne Internet.
3. Wähle eine Stimme und klicke auf {Escuchar una prueba}.

- {Naturales}: weitere Stimmen, die du einzeln herunterlädst.
- {De tu equipo}: die, die dein System schon hat.
- {Compactas, ya incluidas}: sprechen über 100 Sprachen, klingen aber nach Roboter.
- {Automática} liest jede Nachricht mit der besten Stimme vor, die du in dieser Sprache hast.

Die Stimmen erzeugt ein Computer. Sag es auf deinem Kanal, wenn jemand sie für einen Menschen halten könnte.

Bei {Qué lee el bot} wählst du, wie viele Nachrichten warten dürfen und was bei Beleidigungen passiert. Ist der Chat sehr schnell, überspringt der Bot einige Nachrichten. Hörst du nichts, prüfe seine Lautstärke und ob der Ton des Computers auf deinen Kopfhörern ankommt.

### 3. Deine Alerts, Ziele und andere Links

Alerts und Ziele kommen von deinem Dienst, etwa StreamElements oder Streamlabs. Die App zeigt deren Link, genau wie OBS.

1. Kopiere auf der Seite deines Dienstes den OBS-Link deines Alerts oder Overlays.
2. Klicke in {Fuentes} auf **+** und wähle {Enlace del navegador}.
3. Füge ihn in {Propiedades} bei {Dirección} ein und klicke auf {Cargar}.
4. Trage bei {Ancho} und {Alto} die Größe ein, die dein Dienst nennt. Für den ganzen Bildschirm sind es meist 1920 und 1080.
5. Starte einen Test auf der Seite deines Dienstes.

![menu]

**Zeig diese Links nicht im Stream und gib sie nicht weiter.** Wer sie hat, kann deine Alerts sehen und bei manchen Diensten falsche senden.

Der Bot kann nicht lesen, was in einem Link erscheint, weil nur Bild und Ton ankommen.

### 4. Den Chat im Stream zeigen

1. Klicke in {Fuentes} auf **+**, öffne {Widgets} und wähle {Chat en pantalla}.
2. Wähle in {Propiedades} eine Plattform oder {Todos juntos}.

Twitch erlaubt es nicht, dort den Chat anderer Plattformen zu zeigen. Die App warnt dich, wenn das passiert.

### 5. Umfragen und Verlosungen

Öffne das Menü {Paneles} und setze ein Häkchen bei {Actividad}. Dort werden sie erstellt, und die Leute machen mit, indem sie in den Chat schreiben. Um sie im Stream zu zeigen, füge das Widget {Encuesta y sorteo} hinzu.

### 6. Ein Countdown, der sich mit Spenden ändert

1. Füge das Widget {Reloj y cuenta atrás} hinzu, trage {Tiempo de la cuenta} ein und klicke auf {Empezar}.
2. Wähle unter {Donaciones} {Suma tiempo} oder {Resta tiempo} und wie viele Sekunden jede wert ist.
3. Klicke auf {Probar donación}, um zu sehen, was passieren würde. Dein echter Countdown bewegt sich nicht.
4. Prüfe unter {Conexión con tus canales}, ob bei TikTok und Kick {Conectado} steht. TikTok verbindet sich nur, während du live bist.

Es zählen TikTok-Geschenke, Kicks und Kick-Abos sowie Abos, Bits und Super Chats von Twitch und YouTube.

## Aufnehmen

In {Ajustes}, {Grabación} wählst du Format, Qualität und Ordner. MKV, MP4, MOV, TS und FLV werden live gespeichert. AVI, WebM, GIF, MP3, M4A, WAV, FLAC und OPUS entstehen am Ende.

{Repetición instantánea} speichert die letzten Sekunden, nachdem etwas Gutes passiert ist.

## Weniger verbrauchen

- Lass {Prioridad} auf {Gastar lo mínimo} und {Codificador} auf automatisch.
- Nutze dieselbe Leinwand für mehrere Plattformen: Das Video wird nur einmal für alle komprimiert.
- Lass in {Ajustes}, {General}, {Ventana} die Option {Ligera}. {La de antes} kann dasselbe und braucht mehr Speicher. Wähle sie, wenn die leichte Probleme macht.
- Nimm Bildschirm und Spiel nicht in derselben Szene auf. Die App warnt dich, wenn das passiert.
- {Cerrar la ventana y seguir en segundo plano} gibt den Speicher des Fensters frei. Zurück geht es über das Symbol neben der Uhr.

## Tasten, Makros und Handy

{Botones y macros} fasst mehrere Schritte zusammen: Szene wechseln, stummschalten, warten oder etwas laut sagen. {Control remoto} zeigt einen QR-Code, um die App vom Handy im selben Netz zu steuern. Anfangs ist es aus.

## Das Menü oben

| Menü | Wofür |
|---|---|
| {Archivo} | Aufnahmen ansehen und umwandeln, Einstellungen, immer im Vordergrund, beenden |
| {Editar} | Rückgängig, kopieren, einfügen, Filter, platzieren, Reihenfolge, Vorschau sperren |
| {Vista} | Vollbild (F11), Studiomodus, Leistung, Einrasten, Design und Größe |
| {Paneles} | Felder zeigen, verstecken, sperren oder zurücksetzen |
| {Perfil} | Wie du streamst: Qualität, Ziele und Aufnahme |
| {Colección de escenas} | Deine Szenen und Quellen. Hier holst du auch Szenen aus OBS |
| {Herramientas} | Makros, Chat, Fernsteuerung, Tastenkürzel und alles zu einer Uhrzeit beenden |
| {Ayuda} | Dieses Handbuch, Updates und Protokolle |

{Traer escenas de OBS} liest nur dessen Dateien: OBS bleibt unverändert.

## Auf mehreren Plattformen streamen

- Getestet mit 4 Zielen gleichzeitig. Bei mehr warnt dich die App.
- Lass den Codec auf **H.264**. Kick, Twitch, TikTok und Facebook laufen immer in H.264, auch wenn du etwas anderes wählst.
- Fällt ein Ziel aus, steht der Fehler unter seinem Namen. Die anderen laufen weiter.
- Trennt eine Plattform mehrmals sofort, liegt es meist am Schlüssel.
- Wähle in {Ajustes}, {Salida} {Personalizado}, um Auflösung, Bildrate und Bitrate frei einzustellen. Klicke am Ende auf {Guardar cambios}.

### Verzögerung für kompetitive Spiele

In {Ajustes}, {Salida} wählst du, wie viel später das Publikum dein Spiel sieht: 0 bis 300 Sekunden (5 Minuten). Das wählst du vor dem Stream, und die Qualität bleibt gleich.

- Beim Start zeigt jedes Ziel, wann es losgeht. Bis dahin sieht niemand etwas.
- Fällt das Internet aus, wird die Verzögerung nicht kürzer.
- {Detener transmisión} sendet den Rest noch. {Cortar ya, sin enviar lo que falta} beendet sofort.
- Ein falscher Schlüssel fällt erst nach der Verzögerung auf. Teste vorher einen kurzen Stream ohne Verzögerung.

## Probleme

{Ajustes}, {Diagnóstico} zeigt, was der Computer nutzt, und öffnet die Protokolle. Schließt sich die Video-Engine, öffnet die App sie von selbst wieder.

Unter Linux mit Wayland fragt das System, welcher Bildschirm geteilt wird. Das ist normal.
