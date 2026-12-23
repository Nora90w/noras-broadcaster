"""Compara calidad y peso de NVENC con varios ajustes. python calidad.py <ffmpeg.exe> <referencia...>"""
import os, re, subprocess, sys, time
ff, refs = sys.argv[1], sys.argv[2:]
H, V = ["-c:v", "h264_nvenc"], ["-c:v", "hevc_nvenc"]
Q = lambda n, p="p2", *x: ["-rc", "constqp", "-qp", str(n), "-preset", p, "-tune", "hq", "-bf", "2", *x]
casos = {}
for n in (17, 20, 23):
    casos[f"h264 p2 QP{n}"] = H + Q(n)
for p in ("p4", "p5", "p6"):
    casos[f"h264 {p} QP20"] = H + Q(20, p)
casos["h264 p5 QP20 b_ref"] = H + Q(20, "p5", "-b_ref_mode", "middle")
casos["h264 p5 QP20 aq"] = H + Q(20, "p5", "-spatial-aq", "1", "-temporal-aq", "1")
for n in (17, 20, 23):
    casos[f"hevc p2 QP{n}"] = V + Q(n)
casos["hevc p5 QP20"] = V + Q(20, "p5")
for nombre, args in casos.items():
    peso = seg = cuadros = 0; s = []; p = []
    for i, r in enumerate(refs):
        t = time.time()
        a = subprocess.run([ff, "-hide_banner", "-y", "-i", r, "-an", *args, f"cal{i}.mkv"], capture_output=True, text=True, errors="replace"); seg += time.time() - t
        if a.returncode: print(nombre, "FALLO", a.stderr[-300:]); break
        peso += os.path.getsize(f"cal{i}.mkv")
        b = subprocess.run([ff, "-hide_banner", "-i", f"cal{i}.mkv", "-i", r, "-lavfi", "[0:v]setpts=N[a];[1:v]setpts=N,split[b][c];[a]split[d][e];[d][b]ssim;[e][c]xpsnr", "-f", "null", "-"], capture_output=True, text=True, errors="replace").stderr
        n = int(re.findall(r"frame= *(\d+)", b)[-1]); cuadros += n
        m, x = re.search(r"SSIM Y:([\d.]+)", b), re.search(r"XPSNR +y: *([\d.]+)", b)
        s.append(float(m[1]) if m else 0); p.append(float(x[1]) if x else 0)
        os.remove(f"cal{i}.mkv")
    else:
        print(f"{nombre:22} {peso * 8 / (cuadros / 60) / 1e6:6.1f} Mbps  SSIM {sum(s) / len(s):.4f}  XPSNR {sum(p) / len(p):.2f}  {cuadros / seg:.0f} cuadros/s", flush=True)
print("FIN")
