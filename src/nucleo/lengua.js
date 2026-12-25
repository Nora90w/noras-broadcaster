// En qué idioma está un mensaje corto escrito con letras latinas. Primero mira las palabras del chat y las más usadas de cada idioma
// (frecuentes.json, sacado de wordfreq, CC BY-SA 4.0) y, si no alcanzan, trozos de palabras (lenguas.json, sacado de tinyld, MIT).
import frecuentes from './frecuentes.json' with { type: 'json' }
import tabla from './lenguas.json' with { type: 'json' }
/** Palabras de chat que solo usa un idioma, o que usa mucho más que los otros. */
const PALABRAS = {
  es: 'hola buenas buenos noches tardes gracias saludos saludo salúdame saludame saluda qué que cómo como cuánto cuantos cuántos años juego juegas jugar juega jugando jugada eres estás estas está estoy soy muy bien bueno buena buen por porfa porfavor dale crack wena wenas compa bro directo desde mejor mucho pero para con el la los las del a yo tú tu te me mi ya ahora hoy aquí ahí eso ese esta este cuando dónde donde quién quien tienes tengo puedes quiero siempre nunca atrás cuidado partida vamos amigo amiga hermano wey güey causa parce es no se si sí más un una uno al su sus lo le les nos en de y o e he ha han ser era fue hay todo toda todos nada algo así también sin sobre entre hasta porque tan tanto ni son hace hacer ver ir va voy ' +
    'ola holi holis wenas chao chau adiós dame dime mira oye ten ve ven tira linda bella guapa hermosa idola reina rata manco fome bacán po poh che pana chamo parcero chimba primo tío weón pinche órale ándale neta ta toy pa haber aver once perdí perdiste ganaste cofre cofres habla cuenta salva sale solo máquina crack pon prende sube baja den denle van das anda',
  en: 'the hello hey hi you your are is this what where how why who my we they good great nice well love please thanks thank play played playing game stream can i\'m it\'s don\'t have has was were from with for and not just so very today when best shot win follow morning night evening behind of to that he she his her him do does did will would could an in on or at by be been as if out up all more no me us our their them there here about like got get go one',
  pt: 'oi olá você vocês voce não nao obrigado obrigada muito bom boa noite dia tarde jogo joga jogar jogando estou está também tambem qual quem onde seu sua suas meu minha com uma um pra pro salve adoro galera pessoal isso esse essa valeu cara mano beleza legal tudo do da dos das em o a os as no na nos nas ao de que e é se por mais mas são foi ser ter tem há já só até como mesmo quando sem sobre entre depois parabéns tchau adiciona feliz natal agora hoje aqui eu ele ela eles isto este esta ou',
  fr: 'bonjour salut bonsoir merci je tu il elle nous vous est es suis c\'est t\'es j\'ai jeu joues jouer joue bien très trop quel quelle le les des une un du au avec pour pas mais chance beaucoup bravo monde tout où d\'où derrière toi moi ça ton ta tes incroyable t\'adore mdr ouais coucou t\'aime aime monte on peut de et en se sa son ses ce cette ces qui que dans sur par plus ne sont ont été être fait comme si y a aux mes leur',
  de: 'hallo guten morgen abend tag danke bitte ich du er sie wir ihr bist ist das der die den dem ein eine nicht wie was wo woher warum welches spiel spielst spielen gut sehr dein deine deinen mit und auch kann viel glück hinter dir mich heute super tschüss moin gespielt zu im in an auf für von aus bei nach es sich noch nur aber oder so wenn dann man hat haben war sind einen einem einer zum zur über schon mal mehr',
  it: 'ciao buongiorno buonasera buona grazie mille sei sono buonanotte aggiungimi parli saluti saluta chiami ti amo bella bello partita è che di dove gioco giochi giocare molto bene bravo quanti anni hai ho posso con il lo gli le tue tuo tua dietro te questo questa stato oggi perché non anche fortuna tutti adoro a da in e un una uno i la l\'ha al alla del della dei delle dal nel nella nei sul sulla si se ma più come fa sta ci mi ti ne lui lei noi voi loro suo sua essere stata erano solo dopo prima ancora tutto questi ogni quando chi cosa cos\'è ed o per',
  pl: 'cześć czesc siema dzień dobry dobra dziękuję dzięki jest jesteś jak co to za gra grasz grać skąd ile masz lat mogę nie tak bardzo świetnie wszystkim gdzie dlaczego powodzenia pozdrawiam i w z na do się o a ale po od przez dla przy był była było są będzie mi go ich już tylko czy ten ta te tego oraz jego jej',
  tr: 'merhaba selam selamlar herkese teşekkürler teşekkür ederim nasılsın nasılsınız çok iyi bu ne hangi oyun oynuyorsun var yok evet hayır nerelisin kaç yaşındasın abi kanka güzel günaydın ve için şanslar bir de da ile mi mı gibi daha ama ben sen o biz siz olarak olan sonra kadar her en şey ya',
  id: 'halo hai selamat pagi malam siang sore semuanya terima kasih apa ini itu kamu aku saya dari mana main bang kak banget bagus keren jago suka boleh bareng yang dan tidak nggak gak berapa umur di ke dengan untuk pada adalah juga akan sudah ada bisa oleh dalam karena sebagai lebih orang satu mereka dia kita',
  nl: 'hallo hoi goedemorgen goedenavond dank bedankt je jij ik ben bent is het een van niet hoe waar wat welk spel speelt spelen goed heel veel succes oud mag was geweldig allemaal kom vandaan met de in op te en aan voor zijn er dat die ze hij zij we om ook maar als bij door naar uit over nog dan heeft hebben wordt werd geen',
}
/** Palabras inglesas que en un directo se dicen en todos los idiomas: no dicen en cuál está el mensaje. */
const PRESTADAS = new Set(('play playing game games gaming gamer stream streams streamer streaming live lives like likes follow follows follower followers sub subs clip clips kill kills win wins winner top ' +
  'skin skins shot shots tap one-tap head headshot build builds builder zero squad squads duo duos trio trios solo solos party team teams ranked rank random randoms noob pro main aim lag ping loot drop drops bus nice good hello ' +
  'hacker hacks hack camper push rush spam ban mod mods admin vip bot bots chat raid raids gifted gift gifts full low one fire on tryhard react collab fan fans video videos tiktok tiktoks kick twitch youtube facebook insta instagram discord ' +
  'server pc xbox playstation mobile online offline mouse setup fps party lobby rip bro crack super club control pizza bye ok okay gg ez wp lol lmao omg wtf nora fortnite minecraft roblox free pass battle item shop love same sorry mix sniper rifle ' +
  'internet link web app hashtag trend record error radio hotel taxi bar test boss level final normal original').split(' '))
/** Letras que casi solo usa un idioma de la lista. */
const LETRAS = [['es', /[ñ¿¡]/], ['pt', /[ãõ]/], ['de', /ß/], ['tr', /[ğışİ]/], ['pl', /[łąęśźżń]/]]
let palabras = null, trozos = null
const sinTildes = (p) => p.normalize('NFD').replace(/[\u0300-\u036f]/g, '')
function abrir() {
  palabras = new Map(); trozos = new Map()
  const poner = (p, i, v) => { const x = palabras.get(p); if (!x) palabras.set(p, { [i]: v }); else if (!(x[i] >= v)) x[i] = v }
  // Cuanto más se usa una palabra en un idioma, más pesa. En el chat casi nadie pone tildes.
  for (const [i, l] of Object.entries(frecuentes)) l.split(' ').forEach((p, n, { length }) => {
    const v = Math.round(10 + 5 * Math.log10(length / (n + 1))) / 10
    poner(p, i, v); poner(sinTildes(p), i, v)
  })
  for (const [i, l] of Object.entries(PALABRAS)) for (const p of l.split(' ')) { poner(p, i, 2); poner(sinTildes(p), i, 1.8) }
  // Muchas palabras pesan lo mismo en los mismos idiomas: comparten el objeto y ocupan menos memoria.
  const iguales = new Map()
  for (const [p, x] of palabras) { const k = JSON.stringify(x); if (!iguales.has(k)) iguales.set(k, x); palabras.set(p, iguales.get(k)) }
  for (const [i, l] of Object.entries(tabla)) for (const x of l.split('|')) {
    const g = x.slice(0, -2)
    if (!trozos.has(g)) trozos.set(g, {})
    trozos.get(g)[i] = parseInt(x.slice(-2), 36)
  }
}
/** Cuánto se parece una palabra a cada idioma, de 0 a 1. */
function parecido(p) {
  const suma = {}
  for (let n = 1; n <= 5; n++) {
    const t = ' '.repeat(n - 1) + p + ' '.repeat(n - 1)
    for (let i = 0; i + n <= t.length; i++) {
      const g = t.slice(i, i + n)
      if (/ {2}/.test(g) || g === ' ') continue
      const v = trozos.get(g.normalize('NFD').replace(/[\u0300-\u036f]/g, '')) ?? trozos.get(g)
      for (const l in v) suma[l] = (suma[l] ?? 0) + v[l] * n
    }
  }
  const max = Math.max(1, ...Object.values(suma))
  for (const l in suma) suma[l] /= max
  return suma
}
/** El idioma del mensaje. Con la duda gana `base`, el de la voz del bot: lo normal es que el chat escriba en ese. */
export function lengua(texto, base = 'es') {
  if (!palabras) abrir()
  const todas = texto.toLowerCase().normalize('NFC').replace(/[’`´]/g, "'").replace(/@\S+|(?:https?:|www\.)\S+/g, ' ').replace(/(.)\1{2,}/gu, '$1')
    .match(/[\p{L}\p{M}]+(?:'[\p{L}\p{M}]+)*/gu)?.filter((p) => !/^(?:j[aeij]+[aeij]*|(?:ha|he|hi|ah|je|ja|ji|ks|rs|kk|wk){2,}\w?|k+|x+d+|gg+)$/.test(p)) ?? []
  // Las prestadas solo cuentan para quien ya escribe en inglés: «nice shot, well played».
  const l = todas.filter((p) => !PRESTADAS.has(p))
  if (!l.length) return base
  const p = { [base]: 0 }, claras = {}, propias = {}
  const sumar = (i, x) => (p[i] = (p[i] ?? 0) + x)
  for (const w of l) {
    const de = palabras.get(w) ?? palabras.get(sinTildes(w))
    if (de) for (const i in de) { sumar(i, de[i]); if (!de[base]) claras[i] = (claras[i] ?? 0) + 1 }
    if (de?.[base]) for (const i in tabla) if (!de[i]) propias[i] = (propias[i] ?? 0) + 1
    // Una palabra suelta que no se conoce casi siempre es un nombre o una broma.
    if (l.length > 1 && !de?.[base]) { const s = parecido(w); for (const i in s) sumar(i, s[i] * (de ? 0.5 : 0.7)) }
  }
  for (const [i, r] of LETRAS) if (r.test(texto)) { sumar(i, 2); if (i !== base) claras[i] = (claras[i] ?? 0) + 1 }
  let mejor = base
  for (const i in p) if (p[i] > p[mejor]) mejor = i
  if (mejor === base) return base
  // Una sola palabra solo cambia el idioma si es de las que se dicen en un chat: «obrigado», «bonjour».
  if (todas.length === 1 && !(palabras.get(l[0])?.[mejor] >= 1.8)) return base
  // Para salir del idioma de la voz hacen falta el doble de palabras que solo tenga el otro, y una ventaja clara. Así «juega call of duty» sigue en español.
  return (claras[mejor] ?? 0) > 2 * (propias[mejor] ?? 0) && p[mejor] - p[base] >= 0.5 + 0.05 * l.length ? mejor : base
}
