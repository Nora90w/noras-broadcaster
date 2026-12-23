"""Lee la hora (ms, 16 casillas de 48 px) que dibuja juego.exe y dice cuánto se desvía cada cuadro grabado de su momento ideal."""
import os,subprocess,numpy as np,sys
FPS=float(os.environ.get('FPS','60')) # los del video
for F in sys.argv[1:]:
    r=subprocess.run(["ffmpeg","-v","error","-i",F,"-an","-fps_mode","passthrough","-vf","crop=768:48:0:0,format=gray","-f","rawvideo","-"],capture_output=True).stdout
    a=np.frombuffer(r,np.uint8).reshape(-1,48,768);c=a[:,12:36,:].reshape(-1,24,16,48)[:,:,:,14:34].mean((1,3))
    ok=((c<60)|(c>190)).all(1);v=((c>125)*(1<<np.arange(16))).sum(1).astype(float);v[~ok]=np.nan
    i=np.where(ok)[0];i=i[(v[i]>1200)&(v[i]<float(os.environ.get("HASTA","28500")))]
    if len(i)<100: print(F.split('prueba-nora/')[-1],len(a),'sin hora',ok.sum());continue
    x=v[i];d=np.diff(x);k=np.diff(i)==1;d=d[k]
    e=x-(i-i[0])*1000/FPS;e-=np.median(e)
    print(f"{F.split('prueba-nora/')[-1]:38} n {len(i)} paso p5/50/95 {np.percentile(d,[5,50,95])} repetidos {int((d==0).sum())} desvío rms {e.std():.1f} ms, p95 {np.percentile(abs(e),95):.1f}", d[60:78].astype(int))
