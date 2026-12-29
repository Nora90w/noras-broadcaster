# Windows limpio, app recién instalada: importa un perfil con el ratón y el teclado, como una persona, y mira qué queda guardado.
import base64,ctypes as C,ctypes.wintypes as W,glob,json,os,shutil,subprocess as S,sys,time
modo=sys.argv[1]; D=os.path.join(os.environ['LOCALAPPDATA'],"Nora's Broadcaster"); F=os.path.join(os.environ['APPDATA'],'app.norasbroadcaster')
os.makedirs('salida',exist_ok=True); print('APP',modo,'carpeta de ajustes antes:',os.path.exists(F))
A=os.path.join(os.environ['USERPROFILE'],'Downloads','perfil-de-prueba.nora'); os.makedirs(os.path.dirname(A),exist_ok=True); shutil.copy('prueba/perfil-de-prueba.nora',A)
u=C.windll.user32; u.SetProcessDPIAware()
def foto(n):
    S.run(['powershell','-NoProfile','-Command',f"Add-Type -A System.Windows.Forms,System.Drawing;$b=New-Object Drawing.Bitmap 1024,768;[Drawing.Graphics]::FromImage($b).CopyFromScreen(0,0,0,0,$b.Size);$b.Save('{os.path.abspath('salida/'+n)}.jpg',[Drawing.Imaging.ImageFormat]::Jpeg)"])
    print('FOTO',n,base64.b64encode(open(f'salida/{n}.jpg','rb').read()).decode(),flush=True)
def procs(): return S.run(['powershell','-NoProfile','-Command',"(Get-Process nora* | % { \"$($_.Name):$($_.Id)\" }) -join ' '"],capture_output=True,text=True).stdout.strip()
def leer(n):
    try: return json.load(open(os.path.join(F,n),encoding='utf-8'))
    except Exception as e: return {'falla':repr(e)}
def estado(m):
    e,g=leer('estudio.json'),leer('guardados.json')
    print('ESTADO',m,'| en uso:',e.get('perfil',e),'| destinos:',[x['nombre'] for x in e.get('destinos',[])],'| escenas:',len(e.get('escenas',[])),'| guardados:',{k:list(v) if isinstance(v,dict) else v for k,v in g.items()},'|',procs(),flush=True)
def ventana():
    pid=[int(x.split(':')[1]) for x in procs().split() if x.startswith('nora-ventana:')]; vs=[]
    @C.WINFUNCTYPE(W.BOOL,W.HWND,W.LPARAM)
    def cada(h,_):
        q=W.DWORD(); r=W.RECT(); u.GetWindowThreadProcessId(h,C.byref(q)); u.GetWindowRect(h,C.byref(r))
        if u.IsWindowVisible(h) and q.value in pid: vs.append(((r.right-r.left)*(r.bottom-r.top),h))
        return True
    u.EnumWindows(cada,0); return max(vs)[1] if vs else None
def abrir():
    S.Popen([os.path.join(D,'noras-broadcaster.exe')],cwd=D); time.sleep(14); h=ventana(); print('ventana',h)
    u.SetWindowPos(W.HWND(h),None,0,0,1024,740,0x40); u.SetForegroundWindow(W.HWND(h)); time.sleep(1.5)
    p=W.POINT(0,0); u.ClientToScreen(W.HWND(h),C.byref(p)); r=W.RECT(); u.GetClientRect(W.HWND(h),C.byref(r)); print('cliente',p.x,p.y,r.right,r.bottom); return h,p,r.right
def clic(p,x,y):
    u.SetCursorPos(p.x+x,p.y+y); time.sleep(.3); u.mouse_event(2,0,0,0,0); time.sleep(.08); u.mouse_event(4,0,0,0,0); time.sleep(1.2)
def teclas(*l):
    for k in l: u.keybd_event(k,0,0,0)
    for k in reversed(l): u.keybd_event(k,0,2,0)
    time.sleep(.4)
h,p,w=abrir(); foto('a'); estado('recien instalada')
def perfiles(): clic(p,w-25,48); clic(p,92,429)
if modo=='todo':
    # Un estudio.json entero, como el de un respaldo: trae escenas y destinos juntos.
    d=leer('estudio.json'); d.update({k:v for k,v in leer(A).items() if k in('destinos','salida','grabar','repeticion')}); e=dict(d['escenas'][0]); e.update(id='extra',nombre='Escena del respaldo'); d['escenas'].append(e)
    A=os.path.join(os.path.dirname(A),'estudio.json'); json.dump(d,open(A,'w',encoding='utf-8'))
if modo=='atascado':
    clic(p,162,48); perfiles(); foto('b')
    n=int([x for x in procs().split() if x.startswith('nora-nucleo:')][0].split(':')[1]); k=C.windll.kernel32; k.OpenProcess.restype=W.HANDLE; hp=k.OpenProcess(0x1F0FFF,False,n)
    clic(p,612,396); time.sleep(2); print('congelar motor',C.windll.ntdll.NtSuspendProcess(W.HANDLE(hp)))
elif modo in('ajustes','todo'): perfiles(); foto('b'); clic(p,612,396)
else: clic(p,222,16); foto('b'); clic(p,237,176)
time.sleep(3); foto('c')
S.run(['powershell','-NoProfile','-Command',f"Set-Clipboard '{A}'"]); teclas(0x11,0x56); time.sleep(.5); foto('d'); teclas(0x0D)
time.sleep(1); foto('e'); estado('1 s despues'); time.sleep(4); foto('f'); estado('5 s despues')
if modo=='menu': perfiles(); foto('g')
time.sleep(3); S.run('taskkill /f /im noras-broadcaster.exe /im nora-ventana.exe /im nora-nucleo.exe',shell=True); time.sleep(2)
h,p,w=abrir(); perfiles(); foto('h'); estado('reabierta')
for f in glob.glob(F+'/**/*.txt',recursive=True)+glob.glob(F+'/**/*.log',recursive=True): print('---',f); print(open(f,encoding='utf-8',errors='replace').read()[-2500:])
