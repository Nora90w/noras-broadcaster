# Nora's Broadcaster manual

## Get started in five steps

1. **Add what you want to show.** In {Fuentes}, press **+** and pick a screen, window, game, camera, image, text, link or widget.
2. **Arrange it in the preview.** Drag to move it and use the corners to make it bigger or smaller.
3. **Add your platforms.** In {Destinos}, press **+**, pick Twitch, YouTube, Kick, TikTok or another server and paste the stream key. It is kept in your system's secure storage.
4. **Type your chat channels.** The channel name or its link is enough. You don't need to sign in.
5. Press {Transmitir}, {Grabar} or both.

You can change the app's language in {Ajustes}, {General}.

## Preview

| I want to | I do this |
|---|---|
| Move a source | Drag it. It snaps to the edges and the center |
| Make it bigger or smaller | Drag a corner or a side |
| Stretch it freely | Hold **Shift** and drag a corner or a side |
| Crop | Hold **Alt** and drag a corner or a side |
| Show only a part | Hold **Alt** and drag a box over the source |
| Change a name | Double-click the scene or the sound. For a source, right-click and {Cambiar nombre} |
| Show two parts of the same thing, such as health and inventory | Pick the first part, duplicate the source and pick the other one |
| Rotate | Drag the dot at the top |
| Undo and redo | Ctrl+Z and Ctrl+Y |

{Horizontal} and {Vertical} are shown and streamed at the same time. A linked scene changes in both.

## Capture your game

- {Captura de juego} shows only the game. If you open the Windows menu or another window on top, your viewers don't see it.
- {Captura de pantalla} shows everything you see on the monitor.
- If it comes out black, open the source's properties and change the {Método de captura}.
- With {Motor de Nora} and an NVIDIA card, the color you set in NVIDIA is copied by itself. With AMD or Intel, raise {Viveza de los colores} until the preview looks like your game.

## Sound

Each sound has a volume, a mute button and a meter, and you can change it while you stream or record. Under **⋯** you'll find filters, delay, tracks and whether you want to hear it.

## Chat, voice and your links

You can do only the part you care about. None of this asks for your password or for you to sign in inside the app.

### 1. Read your channels' chat

1. Open {Ajustes}, {Chat y bot}.
2. In {Tus canales}, type your channel name or paste its link.
3. Go back to the studio. Messages appear in the {Chat} panel.

![canales]

TikTok only has a chat while you are live. The app checks every minute whether you have started.

### 2. Choose the bot's voice

1. On the same page, scroll down to {Voz del bot}.
2. In {Voces nuevas}, download them once. They are free, they sound the best, and afterwards they work without internet.
3. Pick a voice and press {Escuchar una prueba}.

- {Naturales}: more voices, downloaded one by one.
- {De tu equipo}: the ones your system already has.
- {Compactas, ya incluidas}: they speak over 100 languages, but they sound robotic.
- {Automática} reads each message with the best voice you have in that language.

The voices are computer generated. Tell your viewers if someone could mistake them for a person.

In {Qué lee el bot} you choose how many messages wait their turn and what happens when they contain insults. If the chat is very fast, the bot skips some messages. If you can't hear it, check its volume and that your computer's sound goes to your headphones.

### 3. Add your alerts, goals and other links

Alerts and goals come from your own service, such as StreamElements or Streamlabs. The app shows its link, just like OBS.

1. On your service's page, copy the OBS link of your alert or overlay.
2. In {Fuentes}, press **+** and pick {Enlace del navegador}.
3. In {Propiedades}, paste it in {Dirección} and press {Cargar}.
4. In {Ancho} and {Alto}, enter the size your service tells you. For full screen it is usually 1920 and 1080.
5. Send a test from your service's page.

![menu]

**Don't show those links on stream and don't share them.** Anyone who has them can see your alerts and, on some services, send fake ones.

The bot can't read what appears in a link, because it only arrives as picture and sound.

### 4. Show the chat on your stream

1. In {Fuentes}, press **+**, open {Widgets} and pick {Chat en pantalla}.
2. In {Propiedades}, pick a platform or {Todos juntos}.

Twitch doesn't allow showing chat from other platforms on its stream. The app warns you if it happens.

### 5. Polls and giveaways

Open the {Paneles} menu and tick {Actividad}. You create them there, and people take part by typing in chat. To show them on stream, add the {Encuesta y sorteo} widget.

### 6. A countdown that changes with donations

1. Add the {Reloj y cuenta atrás} widget, type the {Tiempo de la cuenta} and press {Empezar}.
2. Under {Donaciones}, choose {Suma tiempo} or {Resta tiempo} and how many seconds each one is worth.
3. Press {Probar donación} to see what would happen. Your real countdown doesn't move.
4. Under {Conexión con tus canales}, check that TikTok and Kick say {Conectado}. TikTok only connects while you are live.

TikTok gifts, Kicks and Kick subscriptions count, and so do Twitch and YouTube subscriptions, bits and Super Chats.

## Record

In {Ajustes}, {Grabación}, you choose the format, quality and folder. MKV, MP4, MOV, TS and FLV are saved live. AVI, WebM, GIF, MP3, M4A, WAV, FLAC and OPUS are created when you finish.

{Repetición instantánea} saves the last few seconds after something good has happened.

## Use fewer resources

- Leave {Prioridad} on {Gastar lo mínimo} and {Codificador} on automatic.
- Use the same canvas for several platforms: it is encoded only once for all of them.
- In {Ajustes}, {General}, {Ventana}, keep {Ligera}. {La de antes} has the same features and uses more memory. Pick it if the light one gives you trouble.
- Avoid capturing the screen and the game in the same scene. The app warns you if it happens.
- {Cerrar la ventana y seguir en segundo plano} frees the window's memory. Come back from the icon next to the clock.

## Buttons, macros and phone

{Botones y macros} joins several steps into one: switch scene, mute, wait or say something out loud. {Control remoto} shows a QR code so you can control the app from your phone on the same network. It is off by default.

## The top menu

| Menu | What it is for |
|---|---|
| {Archivo} | See and convert recordings, settings, always on top, quit |
| {Editar} | Undo, copy, paste, filters, placement, order, lock the preview |
| {Vista} | Full screen (F11), studio mode, performance, snapping, theme and size |
| {Paneles} | Show, hide, lock or reset the panels |
| {Perfil} | How you stream: quality, destinations and recording |
| {Colección de escenas} | Your scenes and sources. You also bring in OBS scenes here |
| {Herramientas} | Macros, chat, remote control, hotkeys and stopping everything at a set time |
| {Ayuda} | This manual, updates and logs |

{Traer escenas de OBS} only reads its files: OBS stays as it is.

## Stream to several platforms

- It has been tested with 4 destinations at once. With more, the app warns you.
- Keep the codec on **H.264**. Kick, Twitch, TikTok and Facebook always go out in H.264 even if you pick another one.
- If a destination fails, its error stays written below its name. The others keep going.
- If a platform cuts you off right away several times, it is usually the key.
- In {Ajustes}, {Salida}, choose {Personalizado} to set any resolution, frame rate and bitrate. When you finish, press {Guardar cambios}.

### Delay for competitive matches

In {Ajustes}, {Salida}, choose how much later viewers see your game: from 0 to 300 seconds (5 minutes). You choose it before streaming, and quality doesn't change.

- When you start, each destination says how long until it goes out. Until then nobody sees anything.
- If the internet drops, the delay doesn't get shorter.
- {Detener transmisión} lets the rest go out. {Cortar ya, sin enviar lo que falta} ends right away.
- A wrong key only shows once the delay is over. Try a short stream without delay first.

## Problems

{Ajustes}, {Diagnóstico}, shows what your computer is using and opens the logs. If the video engine closes, the app opens it again by itself.

On Linux with Wayland, the system asks which screen to share. That is normal.
