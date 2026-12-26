# Panduan Nora's Broadcaster

## Mulai dalam lima langkah

1. **Tambahkan yang ingin kamu tampilkan.** Di {Fuentes}, tekan **+** lalu pilih layar, jendela, game, kamera, gambar, teks, tautan, atau widget.
2. **Atur di pratinjau.** Seret untuk memindahkan dan pakai sudutnya untuk memperbesar atau memperkecil.
3. **Tambahkan platformmu.** Di {Destinos}, tekan **+**, pilih Twitch, YouTube, Kick, TikTok, atau server lain, lalu tempel kunci siaran. Kunci disimpan di penyimpanan aman sistemmu.
4. **Tulis kanal chatmu.** Cukup nama kanal atau tautannya. Tidak perlu masuk akun.
5. Tekan {Transmitir}, {Grabar}, atau keduanya.

Bahasa aplikasi diganti di {Ajustes}, {General}.

## Pratinjau

| Aku ingin | Caranya |
|---|---|
| Memindahkan sumber | Seret. Sumber menempel sendiri ke tepi dan tengah |
| Memperbesar atau memperkecil | Seret sudut atau sisinya |
| Meregangkan sesuka hati | Tahan **Shift** lalu seret sudut atau sisinya |
| Memotong | Tahan **Alt** lalu seret sudut atau sisinya |
| Menampilkan sebagian saja | Tahan **Alt** lalu seret kotak di atas sumber |
| Mengganti nama | Klik dua kali adegan atau suara. Untuk sumber, klik kanan lalu {Cambiar nombre} |
| Menampilkan dua bagian dari hal yang sama, misalnya nyawa dan inventaris | Pilih bagian pertama, gandakan sumber, lalu pilih bagian lainnya |
| Memutar | Seret titik di atas |
| Urungkan dan ulangi | Ctrl+Z dan Ctrl+Y |

{Horizontal} dan {Vertical} terlihat dan disiarkan bersamaan. Adegan yang tertaut berganti di keduanya.

## Menangkap game

- {Captura de juego} hanya menampilkan game. Kalau kamu membuka menu Windows atau jendela lain di atasnya, penonton tidak melihatnya.
- {Captura de pantalla} menampilkan semua yang kamu lihat di monitor.
- Kalau gambarnya hitam, buka properti sumber dan ganti {Método de captura}.
- Dengan {Motor de Nora} dan kartu NVIDIA, warna yang kamu atur di NVIDIA disalin otomatis. Dengan AMD atau Intel, naikkan {Viveza de los colores} sampai pratinjau mirip dengan gamemu.

## Suara

Setiap suara punya volume, tombol bisu, dan meter, dan bisa diubah saat siaran atau merekam. Di **⋯** ada filter, jeda, trek, dan pilihan untuk mendengarkannya.

## Chat, suara, dan tautanmu

Kamu bisa mengerjakan bagian yang kamu perlukan saja. Semua ini tidak meminta kata sandi atau masuk akun di dalam aplikasi.

### 1. Membaca chat kanalmu

1. Buka {Ajustes}, {Chat y bot}.
2. Di {Tus canales}, tulis nama kanalmu atau tempel tautannya.
3. Kembali ke studio. Pesan muncul di panel {Chat}.

![canales]

TikTok hanya punya chat saat ada siaran langsung. Aplikasi memeriksa setiap menit apakah kamu sudah mulai.

### 2. Memilih suara bot

1. Di halaman yang sama, turun ke {Voz del bot}.
2. Di {Voces nuevas}, unduh sekali saja. Gratis, paling enak didengar, dan setelah itu bisa dipakai tanpa internet.
3. Pilih suara lalu tekan {Escuchar una prueba}.

- {Naturales}: suara lain yang diunduh satu per satu.
- {De tu equipo}: suara yang sudah ada di sistemmu.
- {Compactas, ya incluidas}: bisa lebih dari 100 bahasa, tetapi terdengar seperti robot.
- {Automática} membaca setiap pesan dengan suara terbaik yang kamu punya dalam bahasa itu.

Suara ini dibuat oleh komputer. Beri tahu di kanalmu kalau ada yang bisa mengiranya orang sungguhan.

Di {Qué lee el bot} kamu memilih berapa pesan yang menunggu giliran dan apa yang terjadi kalau ada hinaan. Kalau chat sangat cepat, bot melewati beberapa pesan. Kalau tidak terdengar, periksa volumenya dan pastikan suara komputer keluar di headphone.

### 3. Memasang notifikasi, target, dan tautan lain

Notifikasi dan target berasal dari layananmu, misalnya StreamElements atau Streamlabs. Aplikasi menampilkan tautannya, sama seperti OBS.

1. Di halaman layananmu, salin tautan OBS untuk notifikasi atau overlay.
2. Di {Fuentes}, tekan **+** lalu pilih {Enlace del navegador}.
3. Di {Propiedades}, tempel di {Dirección} lalu tekan {Cargar}.
4. Di {Ancho} dan {Alto}, isi ukuran dari layananmu. Untuk layar penuh biasanya 1920 dan 1080.
5. Kirim uji coba dari halaman layananmu.

![menu]

**Jangan tampilkan tautan itu di siaran dan jangan bagikan.** Siapa pun yang memilikinya bisa melihat notifikasimu dan, di beberapa layanan, mengirim yang palsu.

Bot tidak bisa membaca isi tautan, karena yang masuk hanya gambar dan suara.

### 4. Menampilkan chat di siaranmu

1. Di {Fuentes}, tekan **+**, buka {Widgets}, lalu pilih {Chat en pantalla}.
2. Di {Propiedades}, pilih satu platform atau {Todos juntos}.

Twitch tidak mengizinkan chat platform lain tampil di siarannya. Aplikasi memberi tahu kalau itu terjadi.

### 5. Polling dan undian

Buka menu {Paneles} dan centang {Actividad}. Di situ polling dan undian dibuat, dan orang ikut dengan menulis di chat. Untuk menampilkannya di siaran, tambahkan widget {Encuesta y sorteo}.

### 6. Hitung mundur yang berubah karena donasi

1. Tambahkan widget {Reloj y cuenta atrás}, isi {Tiempo de la cuenta}, lalu tekan {Empezar}.
2. Di {Donaciones}, pilih {Suma tiempo} atau {Resta tiempo} dan berapa detik nilai masing-masing.
3. Tekan {Probar donación} untuk melihat apa yang akan terjadi. Hitung mundurmu yang asli tidak bergerak.
4. Di {Conexión con tus canales}, pastikan TikTok dan Kick bertuliskan {Conectado}. TikTok hanya terhubung saat kamu sedang live.

Yang dihitung: hadiah TikTok, Kicks dan langganan Kick, serta langganan, bit, dan Super Chat dari Twitch dan YouTube.

## Merekam

Di {Ajustes}, {Grabación}, kamu memilih format, kualitas, dan folder. MKV, MP4, MOV, TS, dan FLV disimpan langsung. AVI, WebM, GIF, MP3, M4A, WAV, FLAC, dan OPUS dibuat setelah selesai.

{Repetición instantánea} menyimpan beberapa detik terakhir saat sesuatu yang seru sudah terjadi.

## Lebih hemat

- Biarkan {Prioridad} di {Gastar lo mínimo} dan {Codificador} di otomatis.
- Pakai kanvas yang sama untuk beberapa platform: video dikompresi sekali saja untuk semuanya.
- Di {Ajustes}, {General}, {Ventana}, biarkan {Ligera}. {La de antes} punya fungsi yang sama dan memakai lebih banyak memori. Pilih itu kalau yang ringan bermasalah.
- Jangan menangkap layar dan game dalam adegan yang sama. Aplikasi memberi tahu kalau itu terjadi.
- {Cerrar la ventana y seguir en segundo plano} membebaskan memori jendela. Kembali lewat ikon di sebelah jam.

## Tombol, makro, dan ponsel

{Botones y macros} menggabungkan beberapa langkah: ganti adegan, bisukan, tunggu, atau ucapkan sesuatu. {Control remoto} menampilkan kode QR untuk mengatur aplikasi dari ponsel di jaringan yang sama. Awalnya mati.

## Menu atas

| Menu | Kegunaan |
|---|---|
| {Archivo} | Melihat dan mengonversi rekaman, pengaturan, selalu di atas, keluar |
| {Editar} | Urungkan, salin, tempel, filter, posisi, urutan, kunci pratinjau |
| {Vista} | Layar penuh (F11), mode studio, performa, magnet, tema, dan ukuran |
| {Paneles} | Menampilkan, menyembunyikan, mengunci, atau mengembalikan panel |
| {Perfil} | Cara kamu siaran: kualitas, tujuan, dan rekaman |
| {Colección de escenas} | Adegan dan sumbermu. Adegan OBS juga diambil dari sini |
| {Herramientas} | Makro, chat, kontrol jarak jauh, pintasan, dan menghentikan semuanya pada jam tertentu |
| {Ayuda} | Panduan ini, pembaruan, dan catatan |

{Traer escenas de OBS} hanya membaca berkasnya: OBS tetap sama.

## Siaran ke beberapa platform

- Sudah diuji dengan 4 tujuan sekaligus. Kalau lebih, aplikasi memberi tahu.
- Biarkan codec di **H.264**. Kick, Twitch, TikTok, dan Facebook selalu memakai H.264 walau kamu memilih yang lain.
- Kalau satu tujuan gagal, kesalahannya tertulis di bawah namanya. Yang lain tetap jalan.
- Kalau sebuah platform langsung memutus beberapa kali, biasanya karena kuncinya.
- Di {Ajustes}, {Salida}, pilih {Personalizado} untuk memasang resolusi, frame, dan bitrate sesukamu. Setelah selesai, tekan {Guardar cambios}.

### Jeda untuk pertandingan kompetitif

Di {Ajustes}, {Salida}, pilih seberapa lambat penonton melihat gamemu: dari 0 sampai 300 detik (5 menit). Dipilih sebelum siaran, dan kualitasnya tidak berubah.

- Saat mulai, setiap tujuan menunjukkan berapa lama lagi tayang. Sampai saat itu tidak ada yang melihat apa pun.
- Kalau internet putus, jedanya tidak menjadi lebih pendek.
- {Detener transmisión} tetap mengirim sisanya. {Cortar ya, sin enviar lo que falta} berhenti saat itu juga.
- Kunci yang salah baru ketahuan setelah jeda selesai. Coba dulu siaran singkat tanpa jeda.

## Masalah

{Ajustes}, {Diagnóstico}, menunjukkan apa yang dipakai komputer dan membuka catatan. Kalau mesin video tertutup, aplikasi membukanya lagi sendiri.

Di Linux dengan Wayland, sistem menanyakan layar mana yang dibagikan. Itu normal.
