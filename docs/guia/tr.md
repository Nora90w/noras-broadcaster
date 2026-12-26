# Nora's Broadcaster kılavuzu

## Beş adımda başla

1. **Göstermek istediğini ekle.** {Fuentes} panelinde **+** düğmesine bas ve ekran, pencere, oyun, kamera, resim, metin, bağlantı ya da widget seç.
2. **Önizlemede yerleştir.** Taşımak için sürükle, büyütmek ya da küçültmek için köşeleri kullan.
3. **Platformlarını ekle.** {Destinos} panelinde **+** düğmesine bas, Twitch, YouTube, Kick, TikTok ya da başka bir sunucu seç ve yayın anahtarını yapıştır. Anahtar sisteminin güvenli deposunda saklanır.
4. **Sohbet kanallarını yaz.** Kanal adı ya da bağlantısı yeter. Oturum açman gerekmez.
5. {Transmitir}, {Grabar} ya da ikisine birden bas.

Uygulamanın dili {Ajustes}, {General} bölümünden değişir.

## Önizleme

| İstediğim | Yaptığım |
|---|---|
| Bir kaynağı taşımak | Sürüklemek. Kenarlara ve ortaya kendiliğinden yapışır |
| Büyütmek ya da küçültmek | Bir köşeyi ya da kenarı sürüklemek |
| Serbestçe esnetmek | **Shift** tuşunu basılı tutup bir köşeyi ya da kenarı sürüklemek |
| Kırpmak | **Alt** tuşunu basılı tutup bir köşeyi ya da kenarı sürüklemek |
| Yalnızca bir bölümü göstermek | **Alt** tuşunu basılı tutup kaynağın üzerinde bir kutu çizmek |
| Bir adı değiştirmek | Sahneye ya da sese çift tıklamak. Kaynakta sağ tık ve {Cambiar nombre} |
| Aynı şeyin iki bölümünü göstermek, örneğin can ve envanter | İlk bölümü seçmek, kaynağı çoğaltmak ve diğerini seçmek |
| Döndürmek | Üstteki noktayı sürüklemek |
| Geri almak ve yinelemek | Ctrl+Z ve Ctrl+Y |

{Horizontal} ve {Vertical} aynı anda görünür ve yayınlanır. Bağlı bir sahne ikisinde de değişir.

## Oyununu yakalamak

- {Captura de juego} yalnızca oyunu gösterir. Windows menüsünü ya da üstte başka bir pencere açarsan izleyicilerin görmez.
- {Captura de pantalla} monitörde gördüğün her şeyi gösterir.
- Görüntü siyahsa kaynağın özelliklerini aç ve {Método de captura} ayarını değiştir.
- {Motor de Nora} ve bir NVIDIA kartla, NVIDIA'da ayarladığın renk kendiliğinden kopyalanır. AMD ya da Intel ile {Viveza de los colores} ayarını, önizleme oyununa benzeyene kadar artır.

## Ses

Her sesin düzeyi, sessiz düğmesi ve göstergesi vardır; yayın ya da kayıt sırasında da değiştirebilirsin. **⋯** altında filtreler, gecikme, parçalar ve sesi duymak isteyip istemediğin bulunur.

## Sohbet, ses ve bağlantıların

Yalnızca seni ilgilendiren bölümü yapabilirsin. Bunların hiçbiri şifreni ya da uygulamada oturum açmanı istemez.

### 1. Kanallarının sohbetini okumak

1. {Ajustes}, {Chat y bot} bölümünü aç.
2. {Tus canales} altında kanalının adını yaz ya da bağlantısını yapıştır.
3. Stüdyoya dön. Mesajlar {Chat} panelinde görünür.

![canales]

TikTok'ta sohbet yalnızca canlı yayın varken olur. Uygulama başlayıp başlamadığını her dakika denetler.

### 2. Botun sesini seçmek

1. Aynı sayfada {Voz del bot} bölümüne in.
2. {Voces nuevas} altında sesleri bir kez indir. Ücretsizdir, en iyi duyulanlar onlardır ve sonra internetsiz çalışır.
3. Bir ses seç ve {Escuchar una prueba} düğmesine bas.

- {Naturales}: tek tek indirilen başka sesler.
- {De tu equipo}: sisteminde zaten olanlar.
- {Compactas, ya incluidas}: 100'den fazla dil konuşur ama robot gibi duyulur.
- {Automática}, her mesajı o dilde sahip olduğun en iyi sesle okur.

Sesleri bilgisayar üretir. Biri gerçek insan sanabilecekse kanalında belirt.

{Qué lee el bot} bölümünde kaç mesajın sıra bekleyeceğini ve hakaret içerirse ne olacağını seçersin. Sohbet çok hızlıysa bot bazı mesajları atlar. Ses gelmiyorsa düzeyini ve bilgisayar sesinin kulaklığından çıktığını denetle.

### 3. Uyarılarını, hedeflerini ve diğer bağlantıları koymak

Uyarılar ve hedefler StreamElements ya da Streamlabs gibi kendi hizmetinden gelir. Uygulama onların bağlantısını OBS gibi gösterir.

1. Hizmetinin sayfasında uyarının ya da overlay'in OBS bağlantısını kopyala.
2. {Fuentes} panelinde **+** düğmesine bas ve {Enlace del navegador} seç.
3. {Propiedades} içinde {Dirección} alanına yapıştır ve {Cargar} düğmesine bas.
4. {Ancho} ve {Alto} alanlarına hizmetinin verdiği boyutu yaz. Tam ekran için genelde 1920 ve 1080'dir.
5. Hizmetinin sayfasından bir deneme gönder.

![menu]

**Bu bağlantıları yayında gösterme ve paylaşma.** Elinde olan kişi uyarılarını görebilir, bazı hizmetlerde sahte uyarı gönderebilir.

Bot bir bağlantıda görünenleri okuyamaz, çünkü yalnızca görüntü ve ses olarak gelir.

### 4. Sohbeti yayında göstermek

1. {Fuentes} panelinde **+** düğmesine bas, {Widgets} bölümüne gir ve {Chat en pantalla} seç.
2. {Propiedades} içinde bir platform ya da {Todos juntos} seç.

Twitch, kendi yayınında başka platformların sohbetini göstermeye izin vermez. Böyle olursa uygulama uyarır.

### 5. Anketler ve çekilişler

{Paneles} menüsünü aç ve {Actividad} seçeneğini işaretle. Orada oluşturulur, insanlar sohbete yazarak katılır. Yayında göstermek için {Encuesta y sorteo} widget'ını ekle.

### 6. Bağışlarla değişen geri sayım

1. {Reloj y cuenta atrás} widget'ını ekle, {Tiempo de la cuenta} değerini yaz ve {Empezar} düğmesine bas.
2. {Donaciones} bölümünde {Suma tiempo} veya {Resta tiempo} seç ve her birinin kaç saniye ettiğini yaz.
3. Ne olacağını görmek için {Probar donación} düğmesine bas. Gerçek geri sayımın değişmez.
4. {Conexión con tus canales} bölümünde TikTok ve Kick için {Conectado} yazdığına bak. TikTok yalnızca sen canlı yayındayken bağlanır.

TikTok hediyeleri, Kicks ve Kick abonelikleri ile Twitch ve YouTube'daki abonelikler, bitler ve Super Chat'ler sayılır.

## Kaydetmek

{Ajustes}, {Grabación} bölümünde biçimi, kaliteyi ve klasörü seçersin. MKV, MP4, MOV, TS ve FLV canlı kaydedilir. AVI, WebM, GIF, MP3, M4A, WAV, FLAC ve OPUS bitince oluşturulur.

{Repetición instantánea}, güzel bir şey olduktan sonra son saniyeleri kaydeder.

## Daha az tüketmek

- {Prioridad} ayarını {Gastar lo mínimo}, {Codificador} ayarını otomatik bırak.
- Birkaç platform için aynı tuvali kullan: görüntü hepsi için bir kez sıkıştırılır.
- {Ajustes}, {General}, {Ventana} altında {Ligera} seçili kalsın. {La de antes} aynı işlevlere sahiptir ve daha çok bellek kullanır. Hafif olan sorun çıkarırsa onu seç.
- Ekranı ve oyunu aynı sahnede yakalama. Böyle olursa uygulama uyarır.
- {Cerrar la ventana y seguir en segundo plano} pencerenin belleğini boşaltır. Saatin yanındaki simgeden geri dön.

## Düğmeler, makrolar ve telefon

{Botones y macros} birkaç adımı birleştirir: sahne değiştirmek, susturmak, beklemek ya da yüksek sesle bir şey söylemek. {Control remoto}, uygulamayı aynı ağdaki telefonundan yönetmen için bir QR kodu gösterir. Başlangıçta kapalıdır.

## Üstteki menü

| Menü | Ne işe yarar |
|---|---|
| {Archivo} | Kayıtları görmek ve dönüştürmek, ayarlar, her zaman üstte, çıkış |
| {Editar} | Geri al, kopyala, yapıştır, filtreler, yerleştir, sıra, önizlemeyi kilitle |
| {Vista} | Tam ekran (F11), stüdyo modu, performans, mıknatıs, tema ve boyut |
| {Paneles} | Panelleri göstermek, gizlemek, kilitlemek ya da yerine döndürmek |
| {Perfil} | Nasıl yayın yaptığın: kalite, hedefler ve kayıt |
| {Colección de escenas} | Sahnelerin ve kaynakların. OBS sahneleri de buradan alınır |
| {Herramientas} | Makrolar, sohbet, uzaktan kumanda, kısayollar ve her şeyi belirli bir saatte durdurmak |
| {Ayuda} | Bu kılavuz, güncellemeler ve günlükler |

{Traer escenas de OBS} yalnızca dosyalarını okur: OBS aynı kalır.

## Birkaç platforma yayın yapmak

- Aynı anda 4 hedefle denendi. Daha fazlasında uygulama uyarır.
- Kodeki **H.264** olarak bırak. Kick, Twitch, TikTok ve Facebook başka bir şey seçsen de her zaman H.264 ile yayınlanır.
- Bir hedef hata verirse hatası adının altında yazılı kalır. Diğerleri sürer.
- Bir platform birkaç kez hemen keserse sorun genelde anahtardır.
- İstediğin çözünürlük, kare hızı ve bit hızı için {Ajustes}, {Salida} içinde {Personalizado} seç. Bitince {Guardar cambios} düğmesine bas.

### Rekabetçi maçlar için gecikme

{Ajustes}, {Salida} bölümünde izleyicilerin oyununu ne kadar sonra göreceğini seç: 0 ile 300 saniye (5 dakika) arası. Yayından önce seçilir ve kalite değişmez.

- Başlarken her hedef ne kadar sonra çıkacağını söyler. O zamana kadar kimse bir şey görmez.
- İnternet kesilirse gecikme kısalmaz.
- {Detener transmisión} kalanın çıkmasını bekler. {Cortar ya, sin enviar lo que falta} hemen bitirir.
- Yanlış bir anahtar ancak gecikme bitince anlaşılır. Önce gecikmesiz kısa bir yayın dene.

## Sorunlar

{Ajustes}, {Diagnóstico} bilgisayarın ne kullandığını gösterir ve günlükleri açar. Video motoru kapanırsa uygulama onu kendiliğinden yeniden açar.

Wayland kullanan Linux'ta sistem hangi ekranın paylaşılacağını sorar. Bu normaldir.
