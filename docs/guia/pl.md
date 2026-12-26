# Podręcznik Nora's Broadcaster

## Start w pięciu krokach

1. **Dodaj to, co chcesz pokazać.** W panelu {Fuentes} kliknij **+** i wybierz ekran, okno, grę, kamerę, obraz, tekst, link lub widżet.
2. **Ustaw to na podglądzie.** Przeciągnij, aby przesunąć, a rogami powiększaj lub zmniejszaj.
3. **Dodaj swoje platformy.** W panelu {Destinos} kliknij **+**, wybierz Twitch, YouTube, Kick, TikTok lub inny serwer i wklej klucz transmisji. Trafia do bezpiecznego magazynu systemu.
4. **Wpisz swoje kanały czatu.** Wystarczy nazwa kanału lub link. Nie trzeba się logować.
5. Kliknij {Transmitir}, {Grabar} albo oba.

Język aplikacji zmienisz w {Ajustes}, {General}.

## Podgląd

| Chcę | Robię |
|---|---|
| Przesunąć źródło | Przeciągam je. Samo przyciąga się do krawędzi i środka |
| Powiększyć lub zmniejszyć | Przeciągam róg albo bok |
| Rozciągnąć dowolnie | Trzymam **Shift** i przeciągam róg albo bok |
| Przyciąć | Trzymam **Alt** i przeciągam róg albo bok |
| Pokazać tylko część | Trzymam **Alt** i zaznaczam ramką fragment źródła |
| Zmienić nazwę | Dwukrotne kliknięcie sceny lub dźwięku. Przy źródle prawy przycisk i {Cambiar nombre} |
| Pokazać dwie części tego samego, na przykład życie i ekwipunek | Wybieram pierwszą część, duplikuję źródło i wybieram drugą |
| Obrócić | Przeciągam punkt u góry |
| Cofnąć i ponowić | Ctrl+Z i Ctrl+Y |

{Horizontal} i {Vertical} widać i nadaje się jednocześnie. Połączona scena zmienia się w obu.

## Przechwytywanie gry

- {Captura de juego} pokazuje tylko grę. Jeśli otworzysz menu Windows albo inne okno na wierzchu, widzowie tego nie zobaczą.
- {Captura de pantalla} pokazuje wszystko, co widzisz na monitorze.
- Jeśli obraz jest czarny, otwórz właściwości źródła i zmień {Método de captura}.
- Z {Motor de Nora} i kartą NVIDIA kolor ustawiony w NVIDIA kopiuje się sam. Z AMD lub Intel podnieś {Viveza de los colores}, aż podgląd będzie podobny do gry.

## Dźwięk

Każdy dźwięk ma głośność, wyciszenie i wskaźnik, a zmieniać go można także podczas nadawania i nagrywania. Pod **⋯** są filtry, opóźnienie, ścieżki i odsłuch.

## Czat, głos i twoje linki

Możesz zrobić tylko tę część, która cię interesuje. Nic z tego nie wymaga hasła ani logowania w aplikacji.

### 1. Czytanie czatu z twoich kanałów

1. Otwórz {Ajustes}, {Chat y bot}.
2. W {Tus canales} wpisz nazwę kanału albo wklej link.
3. Wróć do studia. Wiadomości pojawią się w panelu {Chat}.

![canales]

TikTok ma czat tylko podczas transmisji. Aplikacja co minutę sprawdza, czy już trwa.

### 2. Wybór głosu bota

1. Na tej samej stronie przewiń do {Voz del bot}.
2. W {Voces nuevas} pobierz je raz. Są darmowe, brzmią najlepiej i potem działają bez internetu.
3. Wybierz głos i kliknij {Escuchar una prueba}.

- {Naturales}: więcej głosów, pobieranych pojedynczo.
- {De tu equipo}: te, które system już ma.
- {Compactas, ya incluidas}: mówią w ponad 100 językach, ale brzmią jak robot.
- {Automática} czyta każdą wiadomość najlepszym głosem, jaki masz w tym języku.

Głosy generuje komputer. Powiedz o tym na kanale, jeśli ktoś mógłby je wziąć za człowieka.

W {Qué lee el bot} wybierasz, ile wiadomości czeka na swoją kolej i co się dzieje, gdy zawierają obelgi. Jeśli czat jest bardzo szybki, bot pomija część wiadomości. Jeśli nic nie słychać, sprawdź jego głośność i to, czy dźwięk komputera trafia do słuchawek.

### 3. Alerty, cele i inne linki

Alerty i cele pochodzą z twojej usługi, na przykład StreamElements lub Streamlabs. Aplikacja pokazuje ich link, tak jak OBS.

1. Na stronie swojej usługi skopiuj link dla OBS do alertu lub nakładki.
2. W panelu {Fuentes} kliknij **+** i wybierz {Enlace del navegador}.
3. W {Propiedades} wklej go w pole {Dirección} i kliknij {Cargar}.
4. W {Ancho} i {Alto} wpisz rozmiar podany przez usługę. Dla całego ekranu to zwykle 1920 i 1080.
5. Uruchom test na stronie swojej usługi.

![menu]

**Nie pokazuj tych linków na transmisji i nie udostępniaj ich.** Kto je ma, może widzieć twoje alerty, a w niektórych usługach wysyłać fałszywe.

Bot nie może czytać tego, co jest w linku, bo dociera tylko obraz i dźwięk.

### 4. Czat na transmisji

1. W panelu {Fuentes} kliknij **+**, otwórz {Widgets} i wybierz {Chat en pantalla}.
2. W {Propiedades} wybierz platformę albo {Todos juntos}.

Twitch nie pozwala pokazywać na swojej transmisji czatu z innych platform. Aplikacja ostrzeże, jeśli tak się stanie.

### 5. Ankiety i losowania

Otwórz menu {Paneles} i zaznacz {Actividad}. Tam się je tworzy, a ludzie biorą udział, pisząc na czacie. Aby pokazać je na transmisji, dodaj widżet {Encuesta y sorteo}.

### 6. Odliczanie, które zmienia się z darowiznami

1. Dodaj widżet {Reloj y cuenta atrás}, wpisz {Tiempo de la cuenta} i kliknij {Empezar}.
2. W sekcji {Donaciones} wybierz {Suma tiempo} lub {Resta tiempo} i ile sekund jest warta każda z nich.
3. Kliknij {Probar donación}, aby zobaczyć, co by się stało. Prawdziwe odliczanie się nie zmienia.
4. W {Conexión con tus canales} sprawdź, czy przy TikToku i Kicku widać {Conectado}. TikTok łączy się tylko, gdy jesteś na żywo.

Liczą się prezenty z TikToka, Kicks i subskrypcje na Kicku oraz subskrypcje, bity i Super Chaty z Twitcha i YouTube.

## Nagrywanie

W {Ajustes}, {Grabación} wybierasz format, jakość i folder. MKV, MP4, MOV, TS i FLV zapisują się na żywo. AVI, WebM, GIF, MP3, M4A, WAV, FLAC i OPUS powstają po zakończeniu.

{Repetición instantánea} zapisuje ostatnie sekundy, gdy coś dobrego już się stało.

## Mniejsze zużycie

- Zostaw {Prioridad} na {Gastar lo mínimo}, a {Codificador} na automatycznym.
- Używaj tego samego płótna dla kilku platform: obraz kompresuje się raz dla wszystkich.
- W {Ajustes}, {General}, {Ventana} zostaw {Ligera}. {La de antes} ma te same funkcje i zużywa więcej pamięci. Wybierz ją, jeśli lekka sprawia kłopoty.
- Nie przechwytuj ekranu i gry w tej samej scenie. Aplikacja ostrzeże, jeśli tak się stanie.
- {Cerrar la ventana y seguir en segundo plano} zwalnia pamięć okna. Wrócisz ikoną obok zegara.

## Przyciski, makra i telefon

{Botones y macros} łączy kilka kroków w jeden: zmiana sceny, wyciszenie, czekanie lub powiedzenie czegoś na głos. {Control remoto} pokazuje kod QR, aby sterować aplikacją z telefonu w tej samej sieci. Na początku jest wyłączone.

## Górne menu

| Menu | Do czego służy |
|---|---|
| {Archivo} | Oglądanie i konwersja nagrań, ustawienia, zawsze na wierzchu, wyjście |
| {Editar} | Cofanie, kopiowanie, wklejanie, filtry, położenie, kolejność, blokada podglądu |
| {Vista} | Pełny ekran (F11), tryb studia, wydajność, przyciąganie, motyw i rozmiar |
| {Paneles} | Pokazywanie, ukrywanie, blokowanie lub przywracanie paneli |
| {Perfil} | Jak nadajesz: jakość, cele i nagrywanie |
| {Colección de escenas} | Twoje sceny i źródła. Tu też importujesz sceny z OBS |
| {Herramientas} | Makra, czat, zdalne sterowanie, skróty i zatrzymanie wszystkiego o danej godzinie |
| {Ayuda} | Ten podręcznik, aktualizacje i dzienniki |

{Traer escenas de OBS} tylko czyta jego pliki: OBS pozostaje bez zmian.

## Nadawanie na kilka platform

- Sprawdzone z 4 celami naraz. Przy większej liczbie aplikacja ostrzega.
- Zostaw kodek **H.264**. Kick, Twitch, TikTok i Facebook zawsze dostają H.264, nawet jeśli wybierzesz inny.
- Jeśli cel zawiedzie, jego błąd widać pod nazwą. Pozostałe działają dalej.
- Jeśli platforma kilka razy od razu rozłącza, to zwykle wina klucza.
- W {Ajustes}, {Salida} wybierz {Personalizado}, aby ustawić dowolną rozdzielczość, liczbę klatek i bitrate. Na koniec kliknij {Guardar cambios}.

### Opóźnienie w grach turniejowych

W {Ajustes}, {Salida} wybierz, o ile później widzowie zobaczą twoją grę: od 0 do 300 sekund (5 minut). Wybiera się to przed transmisją, a jakość się nie zmienia.

- Na starcie każdy cel mówi, za ile zacznie nadawać. Do tego czasu nikt nic nie widzi.
- Jeśli internet się zerwie, opóźnienie się nie skraca.
- {Detener transmisión} wysyła to, co zostało. {Cortar ya, sin enviar lo que falta} kończy od razu.
- Błędny klucz wychodzi na jaw dopiero po upływie opóźnienia. Najpierw zrób krótką transmisję bez opóźnienia.

## Problemy

{Ajustes}, {Diagnóstico} pokazuje, czego używa komputer, i otwiera dzienniki. Jeśli silnik wideo się zamknie, aplikacja sama go otworzy.

W Linuksie z Wayland system pyta, który ekran udostępnić. To normalne.
