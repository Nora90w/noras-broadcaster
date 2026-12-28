// "Juego" de prueba: ventana a pantalla completa sin bordes que carga la tarjeta y mide cada cuadro.
// Uso: juego.exe <segundos> <peso> <vsync 0|1> <salida.txt>. Muestra: ms por cuadro (mediana, 99 %, 99,9 %, máximo) y retraso de la imagen hasta el monitor.
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_4.h>
#include <d3dcompiler.h>
#include <vector>
#include <algorithm>
#include <map>
#include <cstdio>
#include <cstdlib>
static double now() { LARGE_INTEGER a, f; QueryPerformanceCounter(&a); QueryPerformanceFrequency(&f); return double(a.QuadPart) * 1000 / double(f.QuadPart); }
static double ms(LONGLONG q) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return double(q) * 1000 / double(f.QuadPart); }
int main(int c, char **v)
{
	double secs = atof(v[1]); int weight = atoi(v[2]), sync = atoi(v[3]);
	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	WNDCLASSW w = {}; w.lpfnWndProc = DefWindowProcW; w.lpszClassName = L"JuegoDeNora"; w.hInstance = GetModuleHandle(nullptr); if (getenv("FLECHA")) w.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); RegisterClassW(&w); if (getenv("OCULTO")) while (ShowCursor(FALSE) >= 0) {}
	int W = GetSystemMetrics(SM_CXSCREEN), H = GetSystemMetrics(SM_CYSCREEN); if (getenv("CHICA")) W = 800, H = 200;
	HWND h = CreateWindowExW(0, w.lpszClassName, L"Juego de prueba de Nora", WS_POPUP | WS_VISIBLE, 0, 0, W, getenv("CORTA") ? H - 1 : H, nullptr, nullptr, w.hInstance, nullptr);
	SetWindowPos(h, getenv("NORMAL") ? HWND_TOP : HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE); keybd_event(VK_MENU, 0, 0, 0); SetForegroundWindow(h); keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0); SetFocus(h);
	DXGI_SWAP_CHAIN_DESC1 d = {}; d.Width = W, d.Height = H, d.Format = DXGI_FORMAT_B8G8R8A8_UNORM, d.SampleDesc.Count = 1, d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT, d.BufferCount = c > 5 ? atoi(v[5]) : 2, d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD, d.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
	const bool blt = getenv("BLT"), full = getenv("EXCLUSIVA"), tear = !blt && !full && !getenv("SINROTURA");
	if (blt) d.SwapEffect = DXGI_SWAP_EFFECT_DISCARD, d.BufferCount = 1; if (!tear) d.Flags = 0;
	IDXGIFactory4 *f; CreateDXGIFactory1(IID_PPV_ARGS(&f));
	IDXGIAdapter1 *ad = nullptr, *best = nullptr; SIZE_T mem = 0;
	for (UINT i = 0; f->EnumAdapters1(i, &ad) == S_OK; i++) { DXGI_ADAPTER_DESC1 x; ad->GetDesc1(&x); if (x.DedicatedVideoMemory > mem) mem = x.DedicatedVideoMemory, best = ad; }
	ID3D11Device *dev; ID3D11DeviceContext *ctx; D3D11CreateDevice(best, best ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx);
	IDXGIDevice1 *dx; dev->QueryInterface(IID_PPV_ARGS(&dx)); dx->SetMaximumFrameLatency(1);
	IDXGISwapChain1 *sc; if (FAILED(f->CreateSwapChainForHwnd(dev, h, &d, nullptr, nullptr, &sc))) return printf("sin cadena\n"), 1;
	if (full) printf("exclusiva: %lx\n", sc->SetFullscreenState(TRUE, nullptr)), sc->ResizeBuffers(0, W, H, DXGI_FORMAT_UNKNOWN, 0);
	const char *code = "cbuffer c{float4 p;};void V(uint i:SV_VertexID,out float4 o:SV_Position){o=float4(i==2?3:-1,i==1?3:-1,0,1);}float4 P(float4 o:SV_Position):SV_Target{if(o.y<48&&o.x<768){float b=floor(o.x/48);return frac(floor(p.z/exp2(b))/2)>=0.5?1:float4(0,0,0,1);}float2 u=o.xy/900;float s=0;for(int i=0;i<(int)p.y;i++){u=float2(sin(u.y*3.1+p.x+i*.01),cos(u.x*2.7-p.x));s+=length(u)*.01;}float2 q=(o.xy+float2(p.x*400,p.x*90))/160;float2 g=abs(frac(q)-.5);float n=frac(sin(dot(floor(q),float2(12.99,78.23)))*43758.5);float k=.25+.6*n*smoothstep(.5,.3,max(g.x,g.y));return float4(k,k*.8+.1*sin(q.y),.5*k+.3*g.x,1)+s*1e-6;}";
	ID3DBlob *a, *b, *e; D3DCompile(code, strlen(code), 0, 0, 0, "V", "vs_4_0", 0, 0, &a, &e); D3DCompile(code, strlen(code), 0, 0, 0, "P", "ps_4_0", 0, 0, &b, &e);
	ID3D11VertexShader *vs; ID3D11PixelShader *ps; dev->CreateVertexShader(a->GetBufferPointer(), a->GetBufferSize(), 0, &vs); dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), 0, &ps);
	D3D11_BUFFER_DESC bd = {16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0}; ID3D11Buffer *cb; dev->CreateBuffer(&bd, nullptr, &cb);
	std::vector<double> t, lag, gap; double shown = 0; std::map<UINT, double> sent; double start = now(), last = start; UINT seen = 0; int away = 0;
	while (now() - start < secs * 1000) {
		MSG m; while (PeekMessage(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessage(&m);
		double begin = now(); // aquí un juego lee el ratón
		float p[4] = {float((begin - start) / 1000), float(weight), float(int(begin - start) & 65535), 0}; ctx->UpdateSubresource(cb, 0, nullptr, p, 0, 0);
		ID3D11Texture2D *bt; sc->GetBuffer(0, IID_PPV_ARGS(&bt)); ID3D11RenderTargetView *r; dev->CreateRenderTargetView(bt, nullptr, &r); bt->Release();
		D3D11_VIEWPORT vp = {0, 0, float(W), float(H), 0, 1}; ctx->RSSetViewports(1, &vp); ctx->OMSetRenderTargets(1, &r, nullptr); ctx->VSSetShader(vs, 0, 0); ctx->PSSetShader(ps, 0, 0); ctx->PSSetConstantBuffers(0, 1, &cb); ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); ctx->Draw(3, 0); r->Release();
		sc->Present(sync, sync || !tear ? 0 : DXGI_PRESENT_ALLOW_TEARING); if (c > 7) { double w = begin + atof(v[7]); while (now() < w) Sleep(0); }
		UINT id; sc->GetLastPresentCount(&id); sent[id] = begin;
		DXGI_FRAME_STATISTICS s; if (SUCCEEDED(sc->GetFrameStatistics(&s)) && s.PresentCount != seen) { seen = s.PresentCount; if (double q = ms(s.SyncQPCTime.QuadPart); q != shown) { if (shown && begin - start > 1000) gap.push_back(q - shown); shown = q; } auto i = sent.find(seen); if (i != sent.end() && begin - start > 1000) lag.push_back(ms(s.SyncQPCTime.QuadPart) - i->second); while (!sent.empty() && sent.begin()->first <= seen) sent.erase(sent.begin()); }
		double n = now(); if (n - start > 1000) t.push_back(n - last), away += GetForegroundWindow() != h; last = n;
	}
	auto q = [](std::vector<double> &x, double k) { if (x.empty()) return -1.0; std::sort(x.begin(), x.end()); return x[size_t(k * (x.size() - 1))]; };
	double sum = 0; for (double x : t) sum += x;
	if (full) sc->SetFullscreenState(FALSE, nullptr);
	FILE *o = fopen(v[4], "a"); char line[400]; snprintf(line, sizeof line, "%dx%d fps %.1f | ms mediana %.2f, 99%% %.2f, 99,9%% %.2f, max %.2f | hasta el monitor: mediana %.1f, 99%% %.1f | entre cuadros en el monitor: mediana %.1f, 95%% %.1f, max %.1f (%d) | sin foco %d\n", W, H, 1000 * t.size() / sum, q(t, .5), q(t, .99), q(t, .999), q(t, 1), q(lag, .5), q(lag, .99), q(gap, .5), q(gap, .95), q(gap, 1), int(gap.size()), away);
	fputs(line, o); fputs(line, stdout); fclose(o);
}
