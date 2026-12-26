# Manual do Nora's Broadcaster

## Comece em cinco passos

1. **Adicione o que você quer mostrar.** Em {Fuentes}, clique em **+** e escolha tela, janela, jogo, câmera, imagem, texto, link ou widget.
2. **Arrume na prévia.** Arraste para mover e use os cantos para aumentar ou diminuir.
3. **Adicione suas plataformas.** Em {Destinos}, clique em **+**, escolha Twitch, YouTube, Kick, TikTok ou outro servidor e cole a chave de transmissão. Ela fica no cofre seguro do seu sistema.
4. **Escreva seus canais de chat.** Basta o nome do canal ou o link. Não precisa fazer login.
5. Clique em {Transmitir}, {Grabar} ou nos dois.

O idioma do app muda em {Ajustes}, {General}.

## Prévia

| Quero | Faço |
|---|---|
| Mover uma fonte | Arrastar. Ela gruda sozinha nas bordas e no centro |
| Aumentar ou diminuir | Arrastar um canto ou um lado |
| Esticar à vontade | Segurar **Shift** e arrastar um canto ou um lado |
| Recortar | Segurar **Alt** e arrastar um canto ou um lado |
| Mostrar só uma parte | Segurar **Alt** e arrastar um quadro sobre a fonte |
| Mudar um nome | Clique duplo na cena ou no som. Em uma fonte, clique direito e {Cambiar nombre} |
| Mostrar duas partes da mesma coisa, como vida e inventário | Escolher a primeira parte, duplicar a fonte e escolher a outra |
| Girar | Arrastar o ponto de cima |
| Desfazer e refazer | Ctrl+Z e Ctrl+Y |

{Horizontal} e {Vertical} aparecem e são transmitidos ao mesmo tempo. Uma cena vinculada muda nos dois.

## Capturar seu jogo

- {Captura de juego} mostra só o jogo. Se você abrir o menu do Windows ou outra janela por cima, seu público não vê.
- {Captura de pantalla} mostra tudo o que você vê no monitor.
- Se sair preto, abra as propriedades da fonte e mude o {Método de captura}.
- Com o {Motor de Nora} e uma placa NVIDIA, a cor que você ajustou na NVIDIA é copiada sozinha. Com AMD ou Intel, aumente {Viveza de los colores} até a prévia ficar parecida com o seu jogo.

## Som

Cada som tem volume, mudo e medidor, e dá para mudar enquanto você transmite ou grava. Em **⋯** ficam os filtros, o atraso, as faixas e se você quer ouvir.

## Chat, voz e seus links

Você pode fazer só a parte que interessa. Nada disso pede sua senha nem login dentro do app.

### 1. Ler o chat dos seus canais

1. Abra {Ajustes}, {Chat y bot}.
2. Em {Tus canales}, escreva o nome do seu canal ou cole o link.
3. Volte ao estúdio. As mensagens aparecem no painel {Chat}.

![canales]

O TikTok só tem chat enquanto há uma live. O app verifica a cada minuto se você já começou.

### 2. Escolher a voz do bot

1. Na mesma página, desça até {Voz del bot}.
2. Em {Voces nuevas}, baixe uma vez. São grátis, são as que soam melhor e depois funcionam sem internet.
3. Escolha uma voz e clique em {Escuchar una prueba}.

- {Naturales}: mais vozes, baixadas uma por uma.
- {De tu equipo}: as que o seu sistema já tem.
- {Compactas, ya incluidas}: falam mais de 100 idiomas, mas soam robóticas.
- {Automática} lê cada mensagem com a melhor voz que você tiver nesse idioma.

As vozes são geradas por computador. Avise no seu canal se alguém puder confundir com uma pessoa.

Em {Qué lee el bot} você escolhe quantas mensagens esperam a vez e o que acontece se tiverem insultos. Se o chat for muito rápido, o bot pula algumas mensagens. Se não sair som, confira o volume dele e se o som do computador sai no seu fone.

### 3. Colocar seus alertas, metas e outros links

Os alertas e as metas vêm do seu serviço, como StreamElements ou Streamlabs. O app mostra o link deles, igual ao OBS.

1. Na página do seu serviço, copie o link para OBS do seu alerta ou overlay.
2. Em {Fuentes}, clique em **+** e escolha {Enlace del navegador}.
3. Em {Propiedades}, cole em {Dirección} e clique em {Cargar}.
4. Em {Ancho} e {Alto}, coloque o tamanho que o seu serviço indicar. Para tela cheia costuma ser 1920 e 1080.
5. Faça um teste pela página do seu serviço.

![menu]

**Não mostre esses links na live nem os compartilhe.** Quem tiver pode ver seus alertas e, em alguns serviços, enviar avisos falsos.

O bot não consegue ler o que aparece em um link, porque só chega como imagem e som.

### 4. Mostrar o chat na sua live

1. Em {Fuentes}, clique em **+**, entre em {Widgets} e escolha {Chat en pantalla}.
2. Em {Propiedades}, escolha uma plataforma ou {Todos juntos}.

A Twitch não permite mostrar na live dela o chat de outras plataformas. O app avisa se isso acontecer.

### 5. Enquetes e sorteios

Abra o menu {Paneles} e marque {Actividad}. É ali que eles são criados, e as pessoas participam escrevendo no chat. Para mostrar na live, adicione o widget {Encuesta y sorteo}.

### 6. Contagem regressiva que muda com as doações

1. Adicione o widget {Reloj y cuenta atrás}, escreva o {Tiempo de la cuenta} e clique em {Empezar}.
2. Em {Donaciones}, escolha {Suma tiempo} ou {Resta tiempo} e quantos segundos cada uma vale.
3. Clique em {Probar donación} para ver o que aconteceria. Sua contagem de verdade não se move.
4. Em {Conexión con tus canales}, veja se TikTok e Kick dizem {Conectado}. O TikTok só se conecta enquanto você está ao vivo.

Contam os presentes do TikTok, os Kicks e as inscrições da Kick, e as inscrições, bits e Super Chat da Twitch e do YouTube.

## Gravar

Em {Ajustes}, {Grabación}, você escolhe o formato, a qualidade e a pasta. MKV, MP4, MOV, TS e FLV são salvos ao vivo. AVI, WebM, GIF, MP3, M4A, WAV, FLAC e OPUS são criados no final.

{Repetición instantánea} salva os últimos segundos quando algo bom já aconteceu.

## Gastar menos

- Deixe {Prioridad} em {Gastar lo mínimo} e {Codificador} no automático.
- Use a mesma tela para várias plataformas: o vídeo é comprimido uma vez só para todas.
- Em {Ajustes}, {General}, {Ventana}, deixe {Ligera}. {La de antes} tem as mesmas funções e usa mais memória. Escolha essa se a leve der problema.
- Evite capturar a tela e o jogo na mesma cena. O app avisa se isso acontecer.
- {Cerrar la ventana y seguir en segundo plano} libera a memória da janela. Volte pelo ícone ao lado do relógio.

## Botões, macros e celular

{Botones y macros} junta vários passos em um: trocar de cena, silenciar, esperar ou dizer algo em voz alta. {Control remoto} mostra um código QR para controlar o app pelo celular na mesma rede. Vem desligado.

## O menu de cima

| Menu | Para que serve |
|---|---|
| {Archivo} | Ver e converter gravações, configurações, sempre visível, sair |
| {Editar} | Desfazer, copiar, colar, filtros, posicionar, ordem, travar a prévia |
| {Vista} | Tela cheia (F11), modo estúdio, desempenho, ímã, tema e tamanho |
| {Paneles} | Mostrar, esconder, travar ou devolver os painéis ao lugar |
| {Perfil} | Como você transmite: qualidade, destinos e gravação |
| {Colección de escenas} | Suas cenas e fontes. Aqui também se trazem as cenas do OBS |
| {Herramientas} | Macros, chat, controle remoto, atalhos e parar tudo em um horário |
| {Ayuda} | Este manual, atualizações e registros |

{Traer escenas de OBS} só lê os arquivos dele: o OBS fica igual.

## Transmitir para várias plataformas

- Foi testado com 4 destinos ao mesmo tempo. Com mais, o app avisa.
- Deixe o codec em **H.264**. Kick, Twitch, TikTok e Facebook saem sempre em H.264, mesmo que você escolha outro.
- Se um destino falhar, o erro fica escrito embaixo do nome. Os outros continuam.
- Se uma plataforma cortar logo várias vezes, costuma ser a chave.
- Em {Ajustes}, {Salida}, escolha {Personalizado} para pôr a resolução, os quadros e o bitrate que quiser. No fim, clique em {Guardar cambios}.

### Atraso para partidas competitivas

Em {Ajustes}, {Salida}, escolha quanto tempo depois o público vê o seu jogo: de 0 a 300 segundos (5 minutos). É escolhido antes de transmitir, e a qualidade não muda.

- Ao começar, cada destino diz em quanto tempo sai. Até lá ninguém vê nada.
- Se a internet cair, o atraso não diminui.
- {Detener transmisión} deixa sair o que falta. {Cortar ya, sin enviar lo que falta} termina na hora.
- Uma chave errada só aparece quando o atraso termina. Teste antes uma live curta sem atraso.

## Problemas

{Ajustes}, {Diagnóstico}, mostra o que o computador está usando e abre os registros. Se o motor de vídeo fechar, o app abre de novo sozinho.

No Linux com Wayland, o sistema pergunta qual tela compartilhar. É normal.
