// La página que ve el teléfono. Va completa aquí: no pide nada a internet.
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace noua {
inline std::string pagina(const std::string& idioma, int inicial) {
    static constexpr const char* kHtml = R"HTML(<!doctype html><html lang="@lang@"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover"><title>nouaNX</title><style>
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{margin:0;min-height:100vh;padding:max(28px,env(safe-area-inset-top)) 18px 40px;font:17px/1.4 system-ui,-apple-system,sans-serif;color:#fff;background:radial-gradient(90% 60% at 10% 0,#2b5ea8,transparent),radial-gradient(80% 60% at 100% 30%,#7a3f8f,transparent),radial-gradient(90% 60% at 40% 100%,#1f7f80,transparent),#0b1226 fixed}
main{max-width:460px;margin:auto}
h1{font-size:27px;line-height:1.15;margin:0 0 6px}p{margin:0 0 20px;opacity:.85}
.v{background:rgba(255,255,255,.12);border:1px solid rgba(255,255,255,.22);border-radius:26px;backdrop-filter:blur(24px);-webkit-backdrop-filter:blur(24px)}
.o{padding:8px;margin-bottom:16px}
.o button{all:unset;box-sizing:border-box;display:block;width:100%;padding:14px 16px;border-radius:19px;cursor:pointer}
.o button b{display:block;font-weight:600}.o button span{font-size:14px;opacity:.8}
.o button[aria-pressed=true]{background:rgba(255,255,255,.92);color:#101a30}
.o button:focus-visible,#e:focus-visible{outline:3px solid #9cc7ff}
#e{all:unset;box-sizing:border-box;display:block;width:100%;text-align:center;padding:18px;border-radius:26px;background:#2f7dff;font-weight:600;font-size:19px;cursor:pointer}
#e:active{transform:scale(.985)}
ul{list-style:none;margin:20px 0 0;padding:0}li{padding:12px 16px;margin-bottom:10px;border-radius:19px;position:relative;overflow:hidden}
li i{position:absolute;inset:0;width:0;background:rgba(47,125,255,.45);transition:width .15s}li.bien i{background:rgba(52,190,120,.45);width:100%}li.mal i{background:rgba(230,70,70,.5);width:100%}
li b,li span{position:relative;display:block}li b{font-weight:500;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}li span{font-size:14px;opacity:.85}
</style></head><body><main><h1>@titulo@</h1><p>@guia@</p>
<div class="v o" id="o"><button data-c="0"><b>@o0@</b><span>@d0@</span></button><button data-c="1"><b>@o1@</b><span>@d1@</span></button><button data-c="2"><b>@o2@</b><span>@d2@</span></button></div>
<button id="e"></button><input id="f" type="file" multiple hidden><ul id="l" aria-live="polite"></ul></main><script>
var c=@inicial@,cola=[],va=0,$=function(i){return document.getElementById(i)},B=[].slice.call(document.querySelectorAll('#o button'));
function pon(n){c=n;B.forEach(function(b,i){b.setAttribute('aria-pressed',i==n)});$('e').textContent=n==2?'@elige2@':'@elige@';$('f').accept=n==2?'audio/*,.mp3,.ogg,.opus,.flac,.wav':'image/*'}
B.forEach(function(b,i){b.onclick=function(){pon(i)}});pon(c);
$('e').onclick=function(){$('f').click()};
$('f').onchange=function(){[].slice.call(this.files).forEach(function(f){var li=document.createElement('li'),i=document.createElement('i'),b=document.createElement('b'),s=document.createElement('span');li.className='v';b.textContent=f.name;s.textContent='@espera@';li.append(i,b,s);$('l').prepend(li);cola.push({f:f,c:c,li:li,i:i,s:s})});this.value='';sigue()};
function lienzo(im,w,h,t){return new Promise(function(r){var v=document.createElement('canvas');v.width=w;v.height=h;var x=v.getContext('2d');if(t=='image/jpeg'){x.fillStyle='#000';x.fillRect(0,0,w,h)}x.drawImage(im,0,0,w,h);v.toBlob(r,t,.9)})}
async function prepara(q){if(q.c==2)return q.f;var u=URL.createObjectURL(q.f);try{var im=new Image();im.src=u;await im.decode();var k=Math.min(1,1920/Math.max(im.naturalWidth,im.naturalHeight)),w=Math.max(1,Math.round(im.naturalWidth*k)),h=Math.max(1,Math.round(im.naturalHeight*k)),b=await lienzo(im,w,h,q.f.type=='image/png'?'image/png':'image/jpeg');if(b&&b.size>6e6)b=await lienzo(im,w,h,'image/jpeg');if(!b)throw 0;return b}finally{URL.revokeObjectURL(u)}}
function sube(q,b){return new Promise(function(r){var x=new XMLHttpRequest();x.open('POST','/@clave@/subir?c='+q.c+'&n='+encodeURIComponent(q.f.name));x.setRequestHeader('Content-Type','application/octet-stream');x.upload.onprogress=function(e){if(e.lengthComputable)q.i.style.width=Math.round(e.loaded/e.total*100)+'%'};x.onload=function(){r(x.status)};x.onerror=function(){r(0)};x.send(b)})}
async function sigue(){if(va)return;va=1;var q;while(q=cola.shift()){var m='@mal@',ok=false;q.s.textContent='@envia@';try{var b=await prepara(q),st=b.size>(q.c==2?64:16)*1048576?413:await sube(q,b);ok=st==200;m=ok?'@bien@':st==413?'@grande@':st==415?'@tipo@':st==507?'@espacio@':'@corte@'}catch(e){m='@tipo@'}q.i.style.width='';q.li.classList.add(ok?'bien':'mal');q.s.textContent=m}va=0}
</script></body></html>)HTML";
    using T = std::vector<std::pair<const char*, const char*>>;
    static const T es{{"lang", "es"}, {"titulo", "Pasa imágenes a tu Switch"}, {"guia", "Deja abierto el código en la consola mientras se envían."},
        {"o0", "Imágenes para tus juegos"}, {"d0", "Miniaturas, carátulas y fondos"}, {"o1", "Fondo de pantalla"}, {"d1", "Para el inicio o el bloqueo"}, {"o2", "Música"}, {"d2", "Canciones para el inicio"},
        {"elige", "Elegir fotos"}, {"elige2", "Elegir canciones"}, {"espera", "En espera"}, {"envia", "Enviando…"}, {"bien", "Ya está en tu Switch"}, {"mal", "No se pudo enviar"}, {"grande", "Es demasiado grande"},
        {"tipo", "Ese tipo de archivo no se puede usar"}, {"espacio", "No se pudo guardar en la microSD"}, {"corte", "Se perdió la conexión. Revisa que el código siga abierto en la consola"}};
    static const T en{{"lang", "en"}, {"titulo", "Send pictures to your Switch"}, {"guia", "Keep the code open on the console while they are sent."},
        {"o0", "Pictures for your games"}, {"d0", "Thumbnails, covers and backgrounds"}, {"o1", "Wallpaper"}, {"d1", "For the home or lock screen"}, {"o2", "Music"}, {"d2", "Songs for the home screen"},
        {"elige", "Choose photos"}, {"elige2", "Choose songs"}, {"espera", "Waiting"}, {"envia", "Sending…"}, {"bien", "It is on your Switch"}, {"mal", "Could not send it"}, {"grande", "It is too big"},
        {"tipo", "This kind of file cannot be used"}, {"espacio", "Could not save it to the microSD card"}, {"corte", "Connection lost. Check that the code is still open on the console"}};
    static const T pt{{"lang", "pt"}, {"titulo", "Envie imagens para o seu Switch"}, {"guia", "Deixe o código aberto no console durante o envio."},
        {"o0", "Imagens para seus jogos"}, {"d0", "Miniaturas, capas e fundos"}, {"o1", "Papel de parede"}, {"d1", "Para o início ou o bloqueio"}, {"o2", "Música"}, {"d2", "Músicas para o início"},
        {"elige", "Escolher fotos"}, {"elige2", "Escolher músicas"}, {"espera", "Na fila"}, {"envia", "Enviando…"}, {"bien", "Já está no seu Switch"}, {"mal", "Não foi possível enviar"}, {"grande", "É grande demais"},
        {"tipo", "Esse tipo de arquivo não pode ser usado"}, {"espacio", "Não foi possível salvar no microSD"}, {"corte", "A conexão caiu. Confira se o código continua aberto no console"}};
    std::string r = kHtml;
    auto cambia = [&](const std::string& k, const std::string& v) { for (std::size_t i = 0; (i = r.find(k, i)) != std::string::npos; i += v.size()) r.replace(i, k.size(), v); };
    for (const auto& [k, v] : idioma == "en" ? en : idioma == "pt" ? pt : es) cambia(std::string("@") + k + "@", v);
    cambia("@inicial@", std::to_string(inicial));
    return r;
}
// La que pide la clave de SteamGridDB: lleva a donde se saca, la recibe y dice si sirvió.
inline std::string paginaClave(const std::string& idioma) {
    static constexpr const char* kHtml = R"HTML(<!doctype html><html lang="@lang@"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover"><title>nouaNX</title><style>
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{margin:0;min-height:100vh;padding:max(28px,env(safe-area-inset-top)) 18px 40px;font:17px/1.4 system-ui,-apple-system,sans-serif;color:#fff;background:radial-gradient(90% 60% at 10% 0,#2b5ea8,transparent),radial-gradient(80% 60% at 100% 30%,#7a3f8f,transparent),radial-gradient(90% 60% at 40% 100%,#1f7f80,transparent),#0b1226 fixed}
main{max-width:460px;margin:auto}h1{font-size:27px;line-height:1.15;margin:0 0 6px}p{margin:0 0 20px;opacity:.85}
.v{background:rgba(255,255,255,.12);border:1px solid rgba(255,255,255,.22);border-radius:26px;backdrop-filter:blur(24px);-webkit-backdrop-filter:blur(24px);padding:18px;margin-bottom:14px}
.v b{display:block;font-weight:600;margin-bottom:4px}.v span{display:block;font-size:15px;opacity:.85}
a,button{all:unset;box-sizing:border-box;display:block;width:100%;text-align:center;padding:15px;margin-top:14px;border-radius:19px;font-weight:600;font-size:18px;cursor:pointer;background:#2f7dff}
a{background:rgba(255,255,255,.92);color:#101a30}a:focus-visible,button:focus-visible,input:focus-visible{outline:3px solid #9cc7ff}button:disabled{opacity:.55}
input{width:100%;margin-top:12px;padding:14px 16px;border-radius:19px;border:1px solid rgba(255,255,255,.3);background:rgba(0,0,0,.25);color:#fff;font:17px ui-monospace,Menlo,monospace}input::placeholder{color:rgba(255,255,255,.6)}
#r{margin-top:12px;padding:12px 16px;border-radius:19px;background:rgba(255,255,255,.14)}#r:empty{display:none}#r.bien{background:rgba(52,190,120,.5)}#r.mal{background:rgba(230,70,70,.55)}
</style></head><body><main><h1>@titulo@</h1><p>@guia@</p>
<div class="v"><b>1. @t1@</b><span>@d1@</span><a href="https://www.steamgriddb.com/profile/preferences/api" target="_blank" rel="noopener noreferrer">@abre@</a></div>
<div class="v"><b>2. @t2@</b><span>@d2@</span></div>
<form class="v" id="f"><b>3. @t3@</b><span>@d3@</span><input id="k" aria-label="@campo@" placeholder="@campo@" autocomplete="off" autocapitalize="off" autocorrect="off" spellcheck="false"><button id="e">@envia@</button><div id="r" role="status"></div></form></main><script>
var $=function(i){return document.getElementById(i)},B='/@clave@',va=0;
function di(t,c){$('r').textContent=t;$('r').className=c||''}
function pide(m,u,b){return new Promise(function(r){var x=new XMLHttpRequest();x.open(m,B+u);x.timeout=8000;x.onload=function(){r([x.status,x.responseText])};x.onerror=x.ontimeout=function(){r([0,''])};x.send(b||null)})}
function espera(t){return new Promise(function(r){setTimeout(r,t)})}
$('f').onsubmit=async function(ev){ev.preventDefault();if(va)return;var k=$('k').value.replace(/\s+/g,'');if(!/^[0-9a-z]{16,64}$/i.test(k))return di('@tipo@','mal');va=1;$('e').disabled=true;di('@prueba@');
var a=await pide('POST','/clave',k),fallos=0,s='';if(a[0]!=200)s=a[0]==415?'t':'c';
for(var i=0;!s&&i<60;i++){await espera(700);a=await pide('GET','/estado');if(a[0]!=200){if(++fallos>2)s='c'}else if(a[1]!='1')s=a[1]}
di(s=='2'?'@bien@':s=='3'?'@mala@':s=='4'?'@sin@':s=='t'?'@tipo@':'@corte@',s=='2'||s=='4'?'bien':'mal');va=0;$('e').disabled=false};
</script></body></html>)HTML";
    using T = std::vector<std::pair<const char*, const char*>>;
    static const T es{{"lang", "es"}, {"titulo", "Imágenes para tus juegos"}, {"guia", "Con una clave gratuita de SteamGridDB, tu Switch descarga los fondos y las carátulas. Deja el código abierto en la consola."},
        {"t1", "Inicia sesión"}, {"d1", "SteamGridDB usa tu cuenta de Steam. Si no tienes, crearla es gratis."}, {"abre", "Abrir SteamGridDB"},
        {"t2", "Genera tu clave y cópiala"}, {"d2", "Está en Preferences > API. Cópiala completa y vuelve a esta página."},
        {"t3", "Pégala aquí"}, {"d3", "Es personal: no la compartas."}, {"campo", "Tu clave"}, {"envia", "Enviar a la consola"}, {"prueba", "Comprobando la clave…"},
        {"bien", "¡Listo! La clave ya está en tu Switch."}, {"mala", "SteamGridDB no reconoce esa clave. Cópiala otra vez."}, {"sin", "La clave se guardó, pero no se pudo comprobar."},
        {"tipo", "Eso no parece una clave. Cópiala completa, sin nada más."}, {"corte", "Se perdió la conexión. Revisa que el código siga abierto en la consola y escanéalo otra vez."}};
    static const T en{{"lang", "en"}, {"titulo", "Pictures for your games"}, {"guia", "With a free SteamGridDB key, your Switch downloads backgrounds and covers. Keep the code open on the console."},
        {"t1", "Sign in"}, {"d1", "SteamGridDB uses your Steam account. Creating one is free."}, {"abre", "Open SteamGridDB"},
        {"t2", "Generate your key and copy it"}, {"d2", "It is in Preferences > API. Copy all of it and come back to this page."},
        {"t3", "Paste it here"}, {"d3", "It is personal: do not share it."}, {"campo", "Your key"}, {"envia", "Send to the console"}, {"prueba", "Checking the key…"},
        {"bien", "Done! The key is on your Switch."}, {"mala", "SteamGridDB does not recognize that key. Copy it again."}, {"sin", "The key was saved, but it could not be checked."},
        {"tipo", "That does not look like a key. Copy all of it, with nothing else."}, {"corte", "Connection lost. Check that the code is still open on the console and scan it again."}};
    static const T pt{{"lang", "pt"}, {"titulo", "Imagens para seus jogos"}, {"guia", "Com uma chave gratuita do SteamGridDB, seu Switch baixa os fundos e as capas. Deixe o código aberto no console."},
        {"t1", "Entre na sua conta"}, {"d1", "O SteamGridDB usa sua conta da Steam. Se não tiver, criar é grátis."}, {"abre", "Abrir o SteamGridDB"},
        {"t2", "Gere sua chave e copie"}, {"d2", "Fica em Preferences > API. Copie a chave completa e volte a esta página."},
        {"t3", "Cole aqui"}, {"d3", "É pessoal: não compartilhe."}, {"campo", "Sua chave"}, {"envia", "Enviar para o console"}, {"prueba", "Verificando a chave…"},
        {"bien", "Pronto! A chave já está no seu Switch."}, {"mala", "O SteamGridDB não reconhece essa chave. Copie de novo."}, {"sin", "A chave foi salva, mas não foi possível verificar."},
        {"tipo", "Isso não parece uma chave. Copie completa, sem mais nada."}, {"corte", "A conexão caiu. Confira se o código continua aberto no console e escaneie de novo."}};
    std::string r = kHtml;
    for (const auto& [k, v] : idioma == "en" ? en : idioma == "pt" ? pt : es) {
        const std::string b = std::string("@") + k + "@", n = v;
        for (std::size_t i = 0; (i = r.find(b, i)) != std::string::npos; i += n.size()) r.replace(i, b.size(), n);
    }
    return r;
}
} // namespace noua
