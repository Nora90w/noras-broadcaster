import os,subprocess,sys,time,shutil,ctypes,json,traceback
R=os.getcwd(); A=os.path.join(R,'prueba'); sys.path.insert(0,A); from motor import Motor
O=os.path.join(R,'salida'); os.makedirs(O,exist_ok=True); FF=R+'/nuevo/bin/64bit/ffmpeg.exe'; u=ctypes.windll.user32; u.SetProcessDPIAware()
print('pantalla',u.GetSystemMetrics(0),u.GetSystemMetrics(1),flush=True)
J={'cs2.exe':'juego.exe','RetracClient.exe':'juego.exe','FiveM_b3258_GTAProcess.exe':'juego.exe','Discord.exe':'g.exe','FortniteClient-Win64-Shipping.exe':'juego.exe'}
for n,o in J.items(): shutil.copy(f'{A}/{o}',f'{A}/{n}')
shutil.copy(A+'/app.exe',A+'/nora-ventana.exe')
def corre(v,exe,sel=None,modo='window',peso=20,botones=False):
    j=a=m=None; et=f'{v}-{exe[:7]}-{modo}-{peso}'
    try:
        j=subprocess.Popen([f'{A}/{exe}','75',str(peso),'0',f'{O}/{et}-juego.txt'],env={**os.environ,'NORMAL':'1'},stdout=subprocess.DEVNULL); time.sleep(3)
        m=Motor(f'{R}/{v}/bin/64bit/nora-nucleo.exe',f'{R}/{v}',f'{O}/cfg-{et}'); m.wait('listo',limit=40)
        aj={'capture_mode':modo,'window':f'Juego de prueba de Nora:JuegoDeNora:{sel or exe}'}
        doc=lambda x:{'fps':60,'juego':False,'lienzos':[{'id':'v','w':720,'h':1280,'escena':'e'}],'fuentes':[{'id':'p','nombre':'p','tipo':'game_capture','ajustes':aj}],'escenas':[{'id':'e','lienzo':'v','elementos':[{'id':'1','fuente':'p','x':x,'y':100,'w':720,'h':405}]}],'transicion':{'tipo':'cut_transition','ms':0}}
        m('estado',estado=doc(0)); time.sleep(1); m('foto',lienzo='v',archivo=f'{O}/juego-al-frente.bgra'.replace('\\','/')); 
        a=subprocess.Popen([A+'/nora-ventana.exe'],stdout=subprocess.PIPE,text=True); h=int(a.stdout.readline()); time.sleep(1)
        m('vista',vista='a',lienzo='v',ventana=h,x=300,y=20,w=400,h=700,margen=10,on=True); time.sleep(5)
        t=[]
        for i in range(120):
            b=time.perf_counter(); m('estado',estado=doc(i*3)); t.append((time.perf_counter()-b)*1000); time.sleep(.016)
        m('estado',estado=doc(0)); f=f'{O}/{et}.mkv'.replace('\\','/')
        b=time.perf_counter(); vid={'tipo':'obs_x264','w':360,'h':640,'ajustes':{'rate_control':'CRF','crf':28,'preset':'ultrafast'}}
        m('iniciar',salida='g',lienzo='v',clase='archivo',archivo=f,video=vid,sonido={'bitrate':128}); g=(time.perf_counter()-b)*1000; time.sleep(6)
        d=[e for e in m.events if e['ev']=='datos'][-3:]; ph=f'{O}/{et}.bgra'.replace('\\','/'); m('foto',lienzo='v',archivo=ph)
        if botones: botones_(m,vid,et)
        m('detener',salida='g'); m.wait('salida',lambda e:e['salida']=='g' and e['estado']=='detenida')
        px=open(ph,'rb').read(); zona=px[720*4*250:720*4*450]; viva=sum(1 for k in range(0,len(zona),4*97) if zona[k]|zona[k+1]|zona[k+2])/(len(zona)/(4*97))
        subprocess.run([FF,'-v','error','-y','-f','rawvideo','-pix_fmt','bgra','-s','720x1280','-i',ph,ph[:-4]+'png']); os.remove(ph)
        q=subprocess.run([FF,'-hide_banner','-i',f,'-vf','mpdecimate','-an','-f','null','-'],capture_output=True,text=True).stderr; cu=[x for x in q.split('frame=')[1:]]
        t.sort(); tam=[e['de'] for e in m.events if e['ev']=='tamanos'][-1:]
        print(f"{et:38} fps {[round(e['fps']) for e in d]} ms {[round(e['ms'],1) for e in d]} atrasados {d[-1]['atrasados']} | mover: mediana {t[60]:.0f} peor {t[-1]:.0f} ms | grabar arranca en {g:.0f} ms | imagen {viva*100:.0f} % | tamano {tam} | cuadros distintos {cu[-1].split()[0] if cu else '?'}",flush=True)
        for x in m.events:
            if x['ev'] in('aviso','fallo') : print('   ',x.get('texto'))
        print('   ',[x['texto'].strip() for x in m.events if x['ev']=='registro'][:8],flush=True)
    except Exception:
        traceback.print_exc(); print(et,'FALLA',[x.get('texto') for x in (m.events if m else []) if x['ev'] in('registro','aviso','fallo')][-20:],flush=True)
    finally:
        for p in (a,j,m and m.p):
            if p: p.kill()
        time.sleep(1); f=f'{O}/{et}-juego.txt'
        if os.path.exists(f): print('    juego:',open(f).read())
def botones_(m,vid,et):
    r={}
    def paso(n,f):
        b=time.perf_counter()
        try: f(); r[n]=f'{(time.perf_counter()-b)*1000:.0f} ms'
        except Exception as e: r[n]='FALLA '+repr(e)
    o=O.replace('\\','/')
    paso('repeticion encender',lambda:m('iniciar',salida='rep',lienzo='v',clase='repeticion',carpeta=o,formato='mp4',segundos=5,video=vid,sonido={'bitrate':128})); time.sleep(5)
    paso('repeticion guardar',lambda:(m('repeticion'),m.wait('repeticion')))
    paso('pausar',lambda:m('pausar',salida='g',si=True)); time.sleep(1); paso('seguir',lambda:m('pausar',salida='g',si=False)); paso('cortar',lambda:m('cortar',salida='g'))
    srv=subprocess.Popen([FF,'-v','error','-y','-listen','1','-i','rtmp://127.0.0.1:1935/live/x','-c','copy',o+'/directo.mkv']); time.sleep(1.5)
    paso('transmitir',lambda:(m('iniciar',salida='d',lienzo='v',clase='directo',url='rtmp://127.0.0.1:1935/live',clave='x',video=vid,sonido={'bitrate':128}),m.wait('salida',lambda e:e['salida']=='d' and e['estado'] in('viva','en_vivo','activa'),8))); time.sleep(3)
    r['estados del directo']=[e['estado'] for e in m.events if e['ev']=='salida' and e['salida']=='d']
    paso('dejar de transmitir',lambda:m('detener',salida='d')); paso('repeticion apagar',lambda:m('detener',salida='rep')); time.sleep(1); srv.wait(10) if srv.poll() is None else 0
    r['archivos']={f:os.path.getsize(O+'/'+f) for f in os.listdir(O) if f.endswith(('.mp4','directo.mkv'))}
    print('BOTONES',json.dumps(r,ensure_ascii=False),flush=True)
parte=sys.argv[1]
for v in ('viejo','nuevo'):
    if parte=='cs2': corre(v,'cs2.exe',botones=v=='nuevo')
    if parte=='discord-fivem': corre(v,'Discord.exe'); corre(v,'FiveM_b3258_GTAProcess.exe','FiveM_b2802_GTAProcess.exe')
    if parte=='retrac-pesado': corre(v,'RetracClient.exe',modo='any_fullscreen'); corre(v,'FortniteClient-Win64-Shipping.exe',peso=400)
