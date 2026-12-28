# La app completa 1.0.7 ya instalada: agrega un juego, la maneja por su control remoto y mueve la captura con el ratón.
import base64,ctypes as C,ctypes.wintypes as W,glob,json,os,subprocess as S,sys,time,urllib.request as U
modo=sys.argv[1]; D=os.path.join(os.environ['LOCALAPPDATA'],"Nora's Broadcaster"); F=os.path.join(os.environ['APPDATA'],'app.norasbroadcaster','estudio.json'); G=os.path.abspath('salida/clips'); os.makedirs(G,exist_ok=True); K='ab'*20
class CR(C.Structure): _fields_=[('Flags',W.DWORD),('Type',W.DWORD),('TargetName',W.LPWSTR),('Comment',W.LPWSTR),('t',W.FILETIME),('n',W.DWORD),('b',C.c_char_p),('Persist',W.DWORD),('ac',W.DWORD),('at',C.c_void_p),('al',W.LPWSTR),('UserName',W.LPWSTR)]
b=K.encode('utf-16-le'); c=CR(0,1,'control-remoto.noras-broadcaster',None,W.FILETIME(),len(b),b,3,0,None,None,'control-remoto'); print('clave',C.windll.advapi32.CredWriteW(C.byref(c),0))
d=json.load(open(F,encoding='utf-8'))
d['remoto']={'on':True,'celular':False,'puerto':4747}; d['grabar']['carpeta']=G; d['grabar']['formatos']=['mp4']; d['repeticion']['segundos']=8
d['fuentes'].append({'id':'j','tipo':'game_capture','nombre':'Juego','ajustes':{'capture_mode':'any_fullscreen' if modo!='tarjeta' else 'window','window':'Juego de prueba de Nora:JuegoDeNora:cs2.exe'},'filtros':[],'audio':{'volumen':1,'pistas':1}})
e=[x for x in d['escenas'] if x['lienzo']=='h'][0]; e['elementos']=[{'id':'ej','fuente':'j','x':300,'y':200,'w':1200,'h':675,'giro':0,'izq':0,'arr':0,'der':0,'aba':0,'encaje':'dentro','on':True}]; d['lienzos'][0]['escena']=e['id']
json.dump(d,open(F,'w',encoding='utf-8'))
def api(r,x=None):
    q=U.Request('http://127.0.0.1:4747'+r,None if x is None else json.dumps(x).encode(),{'Authorization':'Bearer '+K})
    try: return json.load(U.urlopen(q,timeout=15))
    except U.HTTPError as z: return json.load(z)
    except Exception as z: return {'falla':str(z)}
def ac(a,**k): t=time.time(); r=api('/api/accion',{'accion':a,'datos':k}); print(f'{a} {k}: {r} en {(time.time()-t)*1000:.0f} ms',flush=True)
def foto(n):
    S.run(['powershell','-NoProfile','-Command',f"Add-Type -A System.Windows.Forms,System.Drawing;$b=New-Object Drawing.Bitmap 1024,768;[Drawing.Graphics]::FromImage($b).CopyFromScreen(0,0,0,0,$b.Size);$b.Save('{os.path.abspath(n)}.jpg',[Drawing.Imaging.ImageFormat]::Jpeg)"])
    print('FOTO',n,base64.b64encode(open(n+'.jpg','rb').read()).decode(),flush=True)
def pos():
    x=json.load(open(F,encoding='utf-8')); return [(q['x'],q['y'],q['w'],q['h']) for s in x['escenas'] for q in s['elementos'] if q['id']=='ej']
def motor(): return api('/api/estado').get('motor')
S.run(['copy',os.path.abspath('prueba/juego.exe'),'cs2.exe'],shell=True,stdout=S.DEVNULL)
j=S.Popen(['cs2.exe','110','1','0','salida/j.txt','2','0','16.6']); time.sleep(3)
v=dict(os.environ); 
if modo=='tarjeta': v['NORA_PRUEBA_TARJETA']='20'
S.Popen([os.path.join(D,'noras-broadcaster.exe')],env=v,cwd=D)
for _ in range(20):
    time.sleep(1)
    if 'falla' not in api('/api/estado'): break
time.sleep(4); print('motor',json.dumps(motor())[:700]); print('posicion',pos())
ac('grabar',on=True); ac('repeticion',on=True)
u=C.windll.user32; u.SetProcessDPIAware(); vs=[]
@C.WINFUNCTYPE(W.BOOL,W.HWND,W.LPARAM)
def cada(h,_):
    if u.IsWindowVisible(h):
        r=W.RECT(); n=C.create_unicode_buffer(90); u.GetWindowRect(h,C.byref(r)); u.GetWindowTextW(h,n,90); q=W.DWORD(); u.GetWindowThreadProcessId(h,C.byref(q)); vs.append((h,n.value,q.value,(r.left,r.top,r.right,r.bottom)))
    return True
u.EnumWindows(cada,0); print('ventanas',[x for x in vs if x[1]])
pid=int(S.run(['powershell','-NoProfile','-Command','(Get-Process nora-ventana).Id'],capture_output=True,text=True).stdout.split()[0])
h=max((x for x in vs if x[2]==pid),key=lambda x:(x[3][2]-x[3][0])*(x[3][3]-x[3][1]))[0]
foto('salida/a0'); print('arriba',u.SetWindowPos(W.HWND(h),C.c_void_p(-1),0,0,1024,740,0x40)); u.SetForegroundWindow(h); time.sleep(4); foto('salida/a1')
def raton(x,y,f=0): u.SetCursorPos(x,y); f and u.mouse_event(f,0,0,0,0)
def arrastra(x,y,dx,dy):
    raton(x,y); time.sleep(.2); raton(x,y,2); time.sleep(.1); peor=0
    for i in range(1,41): raton(x+dx*i//40,y+dy*i//40); time.sleep(.025)
    time.sleep(.1); raton(x+dx,y+dy,4); time.sleep(1.5); print('despues de mover',(dx,dy),pos(),flush=True)
X,Y=(int(v) for v in os.environ.get('PUNTO','512,200').split(','))
arrastra(X,Y,60,30); foto('salida/a3'); arrastra(X+60,Y+30,-90,-20)
for i in range(4): time.sleep(2); m=motor() or {}; print('motor',json.dumps({k:m[k] for k in m if not isinstance(m[k],(list,dict))})[:400],flush=True)
if modo!='tarjeta':
    ac('pausar'); time.sleep(1); ac('pausar'); time.sleep(1); ac('cortar'); time.sleep(3); ac('foto',lienzo='h'); ac('guardar_repeticion'); time.sleep(3)
else: time.sleep(22); ac('guardar_repeticion'); time.sleep(3); print('estado',{k:api('/api/estado').get(k) for k in('graba','repite')})
foto('salida/a2')
ac('grabar',on=False); ac('repeticion',on=False); time.sleep(4); print('estado',{k:api('/api/estado').get(k) for k in('graba','repite')})
ff=glob.glob(D+'/**/ffmpeg.exe',recursive=True)
for f in sorted(glob.glob(G+'/**/*.*',recursive=True)):
    l=''
    if ff and f[-3:] in('mp4','mkv'):
        r=S.run([ff[0],'-hide_banner','-i',f,'-an','-f','null','-'],capture_output=True,text=True).stderr; l=[x.strip() for x in r.replace('\r','\n').split('\n') if 'Duration' in x or 'Video: h' in x or 'frame=' in x or 'rror' in x]; l=l[:2]+l[-1:]
    print('ARCHIVO',os.path.relpath(f,G),os.path.getsize(f),l)
j.terminate()
