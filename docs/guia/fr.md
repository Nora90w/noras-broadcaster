# Manuel de Nora's Broadcaster

## Commencer en cinq étapes

1. **Ajoute ce que tu veux montrer.** Dans {Fuentes}, clique sur **+** et choisis un écran, une fenêtre, un jeu, une caméra, une image, du texte, un lien ou un widget.
2. **Place-le dans l'aperçu.** Fais glisser pour déplacer et utilise les coins pour agrandir ou réduire.
3. **Ajoute tes plateformes.** Dans {Destinos}, clique sur **+**, choisis Twitch, YouTube, Kick, TikTok ou un autre serveur et colle la clé de stream. Elle est gardée dans le coffre sécurisé de ton système.
4. **Écris tes chaînes de chat.** Le nom de la chaîne ou son lien suffit. Pas besoin de te connecter.
5. Clique sur {Transmitir}, {Grabar} ou les deux.

La langue de l'application se change dans {Ajustes}, {General}.

## Aperçu

| Je veux | Je fais |
|---|---|
| Déplacer une source | La faire glisser. Elle s'aligne seule sur les bords et le centre |
| Agrandir ou réduire | Faire glisser un coin ou un côté |
| Étirer librement | Garder **Maj** et faire glisser un coin ou un côté |
| Rogner | Garder **Alt** et faire glisser un coin ou un côté |
| Montrer seulement une partie | Garder **Alt** et tracer un cadre sur la source |
| Changer un nom | Double-clic sur la scène ou le son. Pour une source, clic droit et {Cambiar nombre} |
| Montrer deux parties de la même chose, par exemple la vie et l'inventaire | Choisir la première partie, dupliquer la source et choisir l'autre |
| Tourner | Faire glisser le point du haut |
| Annuler et rétablir | Ctrl+Z et Ctrl+Y |

{Horizontal} et {Vertical} s'affichent et se diffusent en même temps. Une scène liée change dans les deux.

## Capturer ton jeu

- {Captura de juego} montre seulement le jeu. Si tu ouvres le menu Windows ou une autre fenêtre par-dessus, ton public ne la voit pas.
- {Captura de pantalla} montre tout ce que tu vois sur l'écran.
- Si l'image est noire, ouvre les propriétés de la source et change {Método de captura}.
- Avec {Motor de Nora} et une carte NVIDIA, la couleur réglée dans NVIDIA est copiée toute seule. Avec AMD ou Intel, augmente {Viveza de los colores} jusqu'à ce que l'aperçu ressemble à ton jeu.

## Son

Chaque son a un volume, un bouton muet et un indicateur, et tu peux le changer pendant que tu diffuses ou enregistres. Dans **⋯** se trouvent les filtres, le retard, les pistes et le choix de l'écouter ou non.

## Chat, voix et tes liens

Tu peux faire seulement la partie qui t'intéresse. Rien de tout cela ne demande ton mot de passe ni de te connecter dans l'application.

### 1. Lire le chat de tes chaînes

1. Ouvre {Ajustes}, {Chat y bot}.
2. Dans {Tus canales}, écris le nom de ta chaîne ou colle son lien.
3. Reviens au studio. Les messages apparaissent dans le panneau {Chat}.

![canales]

TikTok n'a un chat que pendant un direct. L'application vérifie chaque minute si tu as commencé.

### 2. Choisir la voix du bot

1. Sur la même page, descends jusqu'à {Voz del bot}.
2. Dans {Voces nuevas}, télécharge-les une fois. Elles sont gratuites, ce sont celles qui sonnent le mieux, et ensuite elles marchent sans internet.
3. Choisis une voix et clique sur {Escuchar una prueba}.

- {Naturales} : d'autres voix, à télécharger une par une.
- {De tu equipo} : celles que ton système a déjà.
- {Compactas, ya incluidas} : elles parlent plus de 100 langues, mais sonnent comme un robot.
- {Automática} lit chaque message avec la meilleure voix que tu as dans cette langue.

Les voix sont générées par ordinateur. Dis-le sur ta chaîne si quelqu'un peut les prendre pour une personne.

Dans {Qué lee el bot}, tu choisis combien de messages attendent leur tour et ce qui se passe s'ils contiennent des insultes. Si le chat va très vite, le bot saute certains messages. Si tu n'entends rien, vérifie son volume et que le son de l'ordinateur sort dans ton casque.

### 3. Mettre tes alertes, objectifs et autres liens

Les alertes et les objectifs viennent de ton service, comme StreamElements ou Streamlabs. L'application affiche leur lien, comme OBS.

1. Sur la page de ton service, copie le lien pour OBS de ton alerte ou overlay.
2. Dans {Fuentes}, clique sur **+** et choisis {Enlace del navegador}.
3. Dans {Propiedades}, colle-le dans {Dirección} et clique sur {Cargar}.
4. Mets dans {Ancho} et {Alto} la taille indiquée par ton service. Pour le plein écran, c'est en général 1920 et 1080.
5. Lance un test depuis la page de ton service.

![menu]

**Ne montre pas ces liens en direct et ne les partage pas.** Qui les possède peut voir tes alertes et, sur certains services, en envoyer de fausses.

Le bot ne peut pas lire ce qui apparaît dans un lien, car il n'arrive que sous forme d'image et de son.

### 4. Montrer le chat dans ton direct

1. Dans {Fuentes}, clique sur **+**, ouvre {Widgets} et choisis {Chat en pantalla}.
2. Dans {Propiedades}, choisis une plateforme ou {Todos juntos}.

Twitch ne permet pas de montrer dans son direct le chat d'autres plateformes. L'application te prévient si cela arrive.

### 5. Sondages et tirages

Ouvre le menu {Paneles} et coche {Actividad}. C'est là qu'on les crée, et les gens participent en écrivant dans le chat. Pour les montrer en direct, ajoute le widget {Encuesta y sorteo}.

### 6. Un compte à rebours qui change avec les dons

1. Ajoute le widget {Reloj y cuenta atrás}, écris {Tiempo de la cuenta} et clique sur {Empezar}.
2. Dans {Donaciones}, choisis {Suma tiempo} ou {Resta tiempo} et combien de secondes vaut chacun.
3. Clique sur {Probar donación} pour voir ce qui se passerait. Ton vrai compte à rebours ne bouge pas.
4. Dans {Conexión con tus canales}, vérifie que TikTok et Kick affichent {Conectado}. TikTok ne se connecte que pendant ton direct.

Comptent les cadeaux TikTok, les Kicks et les abonnements Kick, ainsi que les abonnements, bits et Super Chats de Twitch et YouTube.

## Enregistrer

Dans {Ajustes}, {Grabación}, tu choisis le format, la qualité et le dossier. MKV, MP4, MOV, TS et FLV sont enregistrés en temps réel. AVI, WebM, GIF, MP3, M4A, WAV, FLAC et OPUS sont créés à la fin.

{Repetición instantánea} sauvegarde les dernières secondes quand quelque chose de bien vient de se passer.

## Consommer moins

- Laisse {Prioridad} sur {Gastar lo mínimo} et {Codificador} en automatique.
- Utilise le même canevas pour plusieurs plateformes : la vidéo est compressée une seule fois pour toutes.
- Dans {Ajustes}, {General}, {Ventana}, laisse {Ligera}. {La de antes} a les mêmes fonctions et utilise plus de mémoire. Choisis-la si la légère te pose problème.
- Évite de capturer l'écran et le jeu dans la même scène. L'application te prévient si cela arrive.
- {Cerrar la ventana y seguir en segundo plano} libère la mémoire de la fenêtre. Reviens depuis l'icône à côté de l'horloge.

## Boutons, macros et téléphone

{Botones y macros} réunit plusieurs étapes en une : changer de scène, couper le son, attendre ou dire quelque chose à voix haute. {Control remoto} affiche un code QR pour piloter l'application depuis ton téléphone sur le même réseau. Il est désactivé au départ.

## Le menu du haut

| Menu | À quoi il sert |
|---|---|
| {Archivo} | Voir et convertir les enregistrements, réglages, toujours visible, quitter |
| {Editar} | Annuler, copier, coller, filtres, placement, ordre, verrouiller l'aperçu |
| {Vista} | Plein écran (F11), mode studio, performances, aimant, thème et taille |
| {Paneles} | Afficher, cacher, verrouiller ou remettre les panneaux en place |
| {Perfil} | Ta façon de diffuser : qualité, destinations et enregistrement |
| {Colección de escenas} | Tes scènes et sources. C'est aussi ici qu'on importe les scènes d'OBS |
| {Herramientas} | Macros, chat, contrôle à distance, raccourcis et tout arrêter à une heure donnée |
| {Ayuda} | Ce manuel, mises à jour et journaux |

{Traer escenas de OBS} lit seulement ses fichiers : OBS reste tel quel.

## Diffuser sur plusieurs plateformes

- Testé avec 4 destinations à la fois. Au-delà, l'application te prévient.
- Laisse le codec sur **H.264**. Kick, Twitch, TikTok et Facebook sortent toujours en H.264, même si tu en choisis un autre.
- Si une destination échoue, son erreur reste écrite sous son nom. Les autres continuent.
- Si une plateforme coupe tout de suite plusieurs fois, c'est en général la clé.
- Dans {Ajustes}, {Salida}, choisis {Personalizado} pour mettre la résolution, les images par seconde et le débit que tu veux. À la fin, clique sur {Guardar cambios}.

### Retard pour les parties compétitives

Dans {Ajustes}, {Salida}, choisis combien de temps après le public voit ton jeu : de 0 à 300 secondes (5 minutes). Il se choisit avant de diffuser, et la qualité ne change pas.

- Au départ, chaque destination indique dans combien de temps elle sort. D'ici là, personne ne voit rien.
- Si internet se coupe, le retard ne raccourcit pas.
- {Detener transmisión} laisse sortir ce qui reste. {Cortar ya, sin enviar lo que falta} termine tout de suite.
- Une mauvaise clé ne se remarque qu'à la fin du retard. Essaie d'abord un court direct sans retard.

## Problèmes

{Ajustes}, {Diagnóstico}, montre ce que l'ordinateur utilise et ouvre les journaux. Si le moteur vidéo se ferme, l'application le rouvre toute seule.

Sous Linux avec Wayland, le système demande quel écran partager. C'est normal.
