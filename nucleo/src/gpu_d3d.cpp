// Direct3D 11, para Windows.
#ifdef _WIN32
#include "video.h"
#include <d3d11.h>
#include <d3d11_4.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;

namespace {
struct Kind {
	DXGI_FORMAT store, plain, srgb;
	int bytes;
};
Kind kind_of(Format f)
{
	switch (f) {
	case Format::bgra: return {DXGI_FORMAT_B8G8R8A8_TYPELESS, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, 4};
	case Format::rgba: return {DXGI_FORMAT_R8G8B8A8_TYPELESS, DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, 4};
	case Format::r8: return {DXGI_FORMAT_R8_UNORM, DXGI_FORMAT_R8_UNORM, DXGI_FORMAT_R8_UNORM, 1};
	case Format::rg8: return {DXGI_FORMAT_R8G8_UNORM, DXGI_FORMAT_R8G8_UNORM, DXGI_FORMAT_R8G8_UNORM, 2};
	case Format::half: return {DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT, 8};
	}
	return {};
}
struct D3dTexture : Texture {
	ComPtr<ID3D11Texture2D> t;
	ComPtr<ID3D11ShaderResourceView> read[2]; // tal cual, en luz lineal
	ComPtr<ID3D11RenderTargetView> write[2];
	bool changes = false;
};
constexpr char HEAD[] = R"(
#define TEX(n, uv) t##n.SampleLevel(s0, uv, 0)
cbuffer All : register(b0) { float4 v[4]; float4 p[8]; };
Texture2D t0 : register(t0);
Texture2D t1 : register(t1);
Texture2D t2 : register(t2);
Texture2D t3 : register(t3);
SamplerState s0 : register(s0);
)";
constexpr char VERTEX[] = "void main(uint i : SV_VertexID, out float4 pos : SV_Position, out float2 at : AT) { pos = float4(v[i].xy, 0, 1); at = v[i].zw; }";

class D3d : public Gpu {
public:
	ComPtr<IDXGIFactory2> factory;
	ComPtr<ID3D11Device> dev;
	ComPtr<ID3D11DeviceContext> ctx;
	ComPtr<ID3D11VertexShader> vertex;
	ComPtr<ID3D11Buffer> constants;
	ComPtr<ID3D11SamplerState> samplers[2][2];
	ComPtr<ID3D11RasterizerState> raster;
	std::map<Blend, ComPtr<ID3D11BlendState>> blends;
	std::recursive_mutex lock;
	Str label;
	ComPtr<ID3D11Fence> fence;
	ComPtr<ID3D11DeviceContext4> marker;
	uint64_t marks = 0;
	int tw = 0, th = 0, depth = 0;
	ID3D11RenderTargetView *views[2] = {};

	bool open(Str &why)
	{
		why = "No pude iniciar la tarjeta gráfica.";
		CreateDXGIFactory1(IID_PPV_ARGS(&factory));
		if (!factory)
			return false;
		// La primera es la que el sistema o la persona eligió para este programa.
		ComPtr<IDXGIAdapter1> adapter;
		factory->EnumAdapters1(0, &adapter);
		const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
		D3D_FEATURE_LEVEL got;
		if (FAILED(D3D11CreateDevice(adapter.Get(), adapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, 3, D3D11_SDK_VERSION, &dev, &got, &ctx)) &&
			!(soft = SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, 3, D3D11_SDK_VERSION, &dev, &got, &ctx))))
			return false;
		ComPtr<ID3D11Multithread> many;
		if (SUCCEEDED(ctx.As(&many)))
			many->SetMultithreadProtected(TRUE);
		ComPtr<ID3D11Device5> newer;
		if (FAILED(dev.As(&newer)) || FAILED(ctx.As(&marker)) || FAILED(newer->CreateFence(0, D3D11_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))))
			fence = nullptr;
		DXGI_ADAPTER_DESC1 a = {};
		if (adapter)
			adapter->GetDesc1(&a);
		soft |= a.VendorId == 0x1414;
		char s[256] = "";
		WideCharToMultiByte(CP_UTF8, 0, a.Description, -1, s, sizeof s, nullptr, nullptr);
		label = Str(s) + ", Direct3D 11";
		ComPtr<ID3DBlob> code;
		if (!compile("vertices", Str(HEAD) + VERTEX, "vs_4_0", code))
			return false;
		dev->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &vertex);
		D3D11_BUFFER_DESC b = {sizeof(float) * 48, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0};
		dev->CreateBuffer(&b, nullptr, &constants);
		for (int i = 0; i < 2; i++)
			for (int w = 0; w < 2; w++) {
				D3D11_SAMPLER_DESC d = {};
				d.Filter = i ? D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT : D3D11_FILTER_MIN_MAG_MIP_POINT;
				d.AddressU = d.AddressV = d.AddressW = w ? D3D11_TEXTURE_ADDRESS_WRAP : D3D11_TEXTURE_ADDRESS_CLAMP;
				d.ComparisonFunc = D3D11_COMPARISON_NEVER;
				d.MaxLOD = D3D11_FLOAT32_MAX;
				dev->CreateSamplerState(&d, &samplers[i][w]);
			}
		D3D11_RASTERIZER_DESC r = {};
		r.FillMode = D3D11_FILL_SOLID, r.CullMode = D3D11_CULL_NONE, r.ScissorEnable = TRUE, r.DepthClipEnable = TRUE;
		dev->CreateRasterizerState(&r, &raster);
		for (Blend k : {Blend::none, Blend::normal, Blend::add, Blend::subtract, Blend::screen, Blend::multiply, Blend::lighten, Blend::darken}) {
			D3D11_BLEND_DESC d = {};
			auto &t = d.RenderTarget[0];
			t.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
			t.BlendEnable = k != Blend::none;
			t.BlendOp = t.BlendOpAlpha = D3D11_BLEND_OP_ADD;
			t.SrcBlend = t.SrcBlendAlpha = D3D11_BLEND_ONE;
			t.DestBlend = t.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
			switch (k) {
			case Blend::add: t.DestBlend = D3D11_BLEND_ONE; break;
			case Blend::subtract: t.BlendOp = D3D11_BLEND_OP_REV_SUBTRACT, t.DestBlend = D3D11_BLEND_ONE; break;
			case Blend::screen: t.DestBlend = D3D11_BLEND_INV_SRC_COLOR; break;
			case Blend::multiply: t.SrcBlend = D3D11_BLEND_DEST_COLOR; break;
			case Blend::lighten: t.BlendOp = D3D11_BLEND_OP_MAX, t.DestBlend = D3D11_BLEND_ONE; break;
			case Blend::darken: t.BlendOp = D3D11_BLEND_OP_MIN, t.DestBlend = D3D11_BLEND_ONE; break;
			default: break;
			}
			dev->CreateBlendState(&d, &blends[k]);
		}
		// Con la tarjeta llena, sin turno preferente la grabación llega tarde y repite imágenes. El trabajo es de medio milisegundo:
		// en las pruebas el juego no pierde cuadros. No se pide el turno de tiempo real (5), que Windows solo da con permisos de
		// administrador: corta al juego a mitad de un cuadro en vez de esperar su turno.
		auto turn = reinterpret_cast<LONG(WINAPI *)(HANDLE, int)>(reinterpret_cast<void *>(GetProcAddress(LoadLibraryW(L"gdi32.dll"), "D3DKMTSetProcessSchedulingPriorityClass")));
		bool turned = turn && turn(GetCurrentProcess(), 4) == 0;
		ComPtr<IDXGIDevice> dxgi;
		if (SUCCEEDED(dev.As(&dxgi)))
			dxgi->SetGPUThreadPriority(7);
		note(Level::info, "Turno en la tarjeta: %s", turned ? "alto" : "normal");
		why.clear();
		return true;
	}
	bool compile(const char *name, const Str &code, const char *model, ComPtr<ID3DBlob> &out)
	{
		ComPtr<ID3DBlob> errors;
		if (SUCCEEDED(D3DCompile(code.data(), code.size(), name, nullptr, nullptr, "main", model, D3DCOMPILE_OPTIMIZATION_LEVEL2, 0, &out, &errors)))
			return true;
		note(Level::error, "sombreado %s: %s", name, errors ? (const char *)errors->GetBufferPointer() : "error desconocido");
		return false;
	}
	void enter() override
	{
		lock.lock();
		if (depth++ == 0) {
			ID3D11Buffer *b = constants.Get();
			ctx->VSSetShader(vertex.Get(), nullptr, 0);
			ctx->VSSetConstantBuffers(0, 1, &b);
			ctx->PSSetConstantBuffers(0, 1, &b);
			ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
			ctx->IASetInputLayout(nullptr);
			ctx->RSSetState(raster.Get());
		}
	}
	void leave() override
	{
		depth--;
		lock.unlock();
	}
	void rest() override
	{
		std::lock_guard<std::recursive_mutex> l(lock);
		ComPtr<IDXGIDevice3> d;
		ctx->ClearState();
		ctx->Flush();
		if (SUCCEEDED(dev.As(&d)))
			d->Trim();
	}
	Str name() override { return label; }
	bool soft = false; // dibuja el procesador: Windows no ofrecía ninguna tarjeta
	bool lost() override
	{
		if (HRESULT r = dev->GetDeviceRemovedReason(); r != S_OK) {
			note(Level::warning, "La tarjeta gráfica se reinició (0x%08lx).", r);
			return true;
		}
		// Mientras se instala un controlador no hay tarjeta. Al terminar aparece, y conviene pasarse a ella.
		if (!soft || factory->IsCurrent())
			return false;
		factory = nullptr;
		if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))
			return true;
		ComPtr<IDXGIAdapter1> a;
		DXGI_ADAPTER_DESC1 d;
		for (UINT i = 0; factory->EnumAdapters1(i, &a) != DXGI_ERROR_NOT_FOUND; i++)
			if (SUCCEEDED(a->GetDesc1(&d)) && d.VendorId != 0x1414 && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
				note(Level::info, "Ya hay una tarjeta gráfica: dejo de dibujar con el procesador.");
				return true;
			}
		return false;
	}
	void views_of(D3dTexture &t, bool target)
	{
		Kind k = kind_of(t.format);
		for (int i = 0; i < 2; i++) {
			D3D11_SHADER_RESOURCE_VIEW_DESC r = {};
			r.Format = i ? k.srgb : k.plain;
			r.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
			r.Texture2D.MipLevels = 1;
			dev->CreateShaderResourceView(t.t.Get(), &r, &t.read[i]);
			if (target) {
				D3D11_RENDER_TARGET_VIEW_DESC w = {};
				w.Format = r.Format;
				w.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
				dev->CreateRenderTargetView(t.t.Get(), &w, &t.write[i]);
			}
		}
	}
	Tex create(int w, int h, Format f, bool target, const void *data, int stride) override
	{
		Using u;
		auto t = std::make_shared<D3dTexture>();
		t->w = w, t->h = h, t->format = f;
		Kind k = kind_of(f);
		D3D11_TEXTURE2D_DESC d = {UINT(w), UINT(h), 1, 1, k.store, {1, 0}, D3D11_USAGE_DEFAULT, UINT(D3D11_BIND_SHADER_RESOURCE | (target ? D3D11_BIND_RENDER_TARGET : 0)), 0, 0};
		D3D11_SUBRESOURCE_DATA s = {data, UINT(stride ? stride : w * k.bytes), 0};
		if (FAILED(dev->CreateTexture2D(&d, data ? &s : nullptr, &t->t)))
			return nullptr;
		views_of(*t, target);
		if (target && !data) {
			const float none[4] = {};
			ctx->ClearRenderTargetView(t->write[0].Get(), none);
		}
		return t;
	}
	void update(Texture &x, const void *data, int stride) override
	{
		Using u;
		ctx->UpdateSubresource(static_cast<D3dTexture &>(x).t.Get(), 0, nullptr, data, UINT(stride), 0);
	}
	Tex wrap(void *texture) override
	{
		auto *from = static_cast<ID3D11Texture2D *>(texture);
		D3D11_TEXTURE2D_DESC d;
		from->GetDesc(&d);
		auto t = std::make_shared<D3dTexture>();
		t->w = int(d.Width), t->h = int(d.Height), t->t = from;
		return t;
	}
	void aim(ID3D11RenderTargetView *plain, ID3D11RenderTargetView *srgb, int w, int h, const Color *clear)
	{
		// Una textura no se puede leer y escribir a la vez.
		ID3D11ShaderResourceView *none[4] = {};
		ctx->PSSetShaderResources(0, 4, none);
		views[0] = plain, views[1] = srgb, tw = w, th = h;
		D3D11_VIEWPORT v = {0, 0, float(w), float(h), 0, 1};
		ctx->RSSetViewports(1, &v);
		clip(0, 0, w, h);
		if (clear)
			ctx->ClearRenderTargetView(plain, &clear->r);
	}
	void target(Texture &x, const Color *clear) override
	{
		auto &t = static_cast<D3dTexture &>(x);
		aim(t.write[0].Get(), t.write[1].Get(), t.w, t.h, clear);
	}
	struct Window : Surface {
		D3d &g;
		ComPtr<IDXGISwapChain1> chain;
		ComPtr<ID3D11RenderTargetView> view;
		int w = 0, h = 0;
		HANDLE room = nullptr; // Windows avisa aquí cuando cabe otra imagen
		bool fits = false; // ya avisó y todavía no se usó
		UINT flags = 0;
		explicit Window(D3d &g) : g(g) {}
		~Window() override
		{
			if (room)
				CloseHandle(room);
		}
		bool ready() override { return !room || fits || (fits = WaitForSingleObject(room, 0) == WAIT_OBJECT_0); }
		void open()
		{
			ComPtr<ID3D11Texture2D> t;
			if (SUCCEEDED(chain->GetBuffer(0, IID_PPV_ARGS(&t))))
				g.dev->CreateRenderTargetView(t.Get(), nullptr, &view);
		}
		void resize(int nw, int nh) override
		{
			Using u;
			if (nw == w && nh == h)
				return;
			w = nw, h = nh;
			g.ctx->OMSetRenderTargets(0, nullptr, nullptr);
			view.Reset();
			chain->ResizeBuffers(0, UINT(w), UINT(h), DXGI_FORMAT_UNKNOWN, flags);
			open();
		}
		/// Sin esperar al monitor: esa espera detenía también lo que se graba, se transmite y las órdenes de la ventana.
		bool show() override
		{
			if (chain->Present(0, DXGI_PRESENT_DO_NOT_WAIT) == DXGI_ERROR_WAS_STILL_DRAWING)
				return false;
			fits = false;
			return true;
		}
	};
	void target(Surface &x, int w, int h, const Color &clear) override
	{
		auto &s = static_cast<Window &>(x);
		s.resize(w, h);
		aim(s.view.Get(), s.view.Get(), w, h, &clear);
	}
	void clip(int x, int y, int w, int h) override
	{
		D3D11_RECT r = {x, y, x + w, y + h};
		ctx->RSSetScissorRects(1, &r);
	}
	void draw(const Draw &d) override
	{
		if (!d.shader.made) {
			ComPtr<ID3DBlob> code;
			ComPtr<ID3D11PixelShader> made;
			if (compile(d.shader.name, Str(HEAD) + d.shader.body + "\nfloat4 main(float4 pos : SV_Position, float2 at : AT) : SV_Target { return paint(at); }", "ps_4_0", code))
				dev->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &made);
			d.shader.made = std::make_shared<ComPtr<ID3D11PixelShader>>(made);
		}
		D3D11_MAPPED_SUBRESOURCE m;
		if (FAILED(ctx->Map(constants.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m)))
			return;
		auto *v = static_cast<float *>(m.pData);
		for (int i = 0; i < 4; i++, v += 4)
			v[0] = d.quad.xy[i][0] / tw * 2 - 1, v[1] = 1 - d.quad.xy[i][1] / th * 2, v[2] = d.quad.uv[i][0], v[3] = d.quad.uv[i][1];
		std::copy(d.p.begin(), d.p.end(), v);
		ctx->Unmap(constants.Get(), 0);
		ID3D11ShaderResourceView *r[4] = {};
		for (int i = 0; i < 4 && d.tex[i]; i++)
			r[i] = static_cast<const D3dTexture *>(d.tex[i])->read[d.linear].Get();
		ID3D11SamplerState *s = samplers[d.smooth][d.wrap].Get();
		ctx->OMSetRenderTargets(1, &views[d.linear], nullptr);
		ctx->OMSetBlendState(blends[d.blend].Get(), nullptr, ~0u);
		ctx->PSSetShader(static_cast<ComPtr<ID3D11PixelShader> *>(d.shader.made.get())->Get(), nullptr, 0);
		ctx->PSSetShaderResources(0, 4, r);
		ctx->PSSetSamplers(0, 1, &s);
		ctx->Draw(4, 0);
	}
	struct Copy : Readback {
		D3d &g;
		ComPtr<ID3D11Texture2D> t;
		explicit Copy(D3d &g) : g(g) {}
		void copy(const Texture &x) override { g.ctx->CopyResource(t.Get(), static_cast<const D3dTexture &>(x).t.Get()); }
		const uint8_t *map(int &stride) override
		{
			D3D11_MAPPED_SUBRESOURCE m;
			if (FAILED(g.ctx->Map(t.Get(), 0, D3D11_MAP_READ, 0, &m)))
				return nullptr;
			stride = int(m.RowPitch);
			return static_cast<const uint8_t *>(m.pData);
		}
		void unmap() override { g.ctx->Unmap(t.Get(), 0); }
		bool ready() override
		{
			D3D11_MAPPED_SUBRESOURCE m;
			HRESULT r = g.ctx->Map(t.Get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m);
			if (SUCCEEDED(r))
				g.ctx->Unmap(t.Get(), 0);
			return r != DXGI_ERROR_WAS_STILL_DRAWING;
		}
	};
	std::unique_ptr<Readback> readback(int w, int h, Format f) override
	{
		auto c = std::make_unique<Copy>(*this);
		D3D11_TEXTURE2D_DESC d = {UINT(w), UINT(h), 1, 1, kind_of(f).store, {1, 0}, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0};
		dev->CreateTexture2D(&d, nullptr, &c->t);
		return c->t ? std::move(c) : nullptr;
	}
	std::unique_ptr<Surface> surface(uint64_t window, int w, int h) override
	{
		Using u;
		auto s = std::make_unique<Window>(*this);
		s->w = w, s->h = h;
		DXGI_SWAP_CHAIN_DESC1 d = {};
		d.Width = UINT(w), d.Height = UINT(h);
		d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
		d.SampleDesc.Count = 1;
		d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
		d.BufferCount = 3; // con dos, uno está en el monitor y el otro en la fila: no queda dónde dibujar
		d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
		d.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
		HWND h_ = HWND(uintptr_t(window));
		HRESULT r = factory->CreateSwapChainForHwnd(dev.Get(), h_, &d, nullptr, nullptr, &s->chain);
		if (FAILED(r)) {
			// Windows 10 antiguo o ventana que no lo admite.
			d.BufferCount = 1, d.Flags = 0;
			d.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
			r = factory->CreateSwapChainForHwnd(dev.Get(), h_, &d, nullptr, nullptr, &s->chain);
		}
		if (FAILED(r))
			return nullptr;
		s->flags = d.Flags;
		if (ComPtr<IDXGISwapChain2> x; d.Flags && SUCCEEDED(s->chain.As(&x)))
			x->SetMaximumFrameLatency(2), s->room = x->GetFrameLatencyWaitableObject();
		factory->MakeWindowAssociation(h_, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
		s->open();
		return s;
	}
	void flush() override { ctx->Flush(); }
	void *device() override { return dev.Get(); }
};
std::unique_ptr<D3d> one;
} // namespace

ID3D11Texture2D *texture_of(const Texture &t) { return static_cast<const D3dTexture &>(t).t.Get(); }
Tex plane_of(void *texture, int w, int h, Format f)
{
	auto t = std::make_shared<D3dTexture>();
	t->w = w, t->h = h, t->format = f, t->t = static_cast<ID3D11Texture2D *>(texture);
	D3D11_RENDER_TARGET_VIEW_DESC d = {};
	d.Format = kind_of(f).plain;
	d.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
	if (FAILED(one->dev->CreateRenderTargetView(t->t.Get(), &d, &t->write[0])))
		return nullptr;
	t->write[1] = t->write[0];
	return t;
}

Tex shared_texture(int w, int h, Format f, void **handle)
{
	Using u;
	auto t = std::make_shared<D3dTexture>();
	t->w = w, t->h = h, t->format = f;
	D3D11_TEXTURE2D_DESC d = {UINT(w), UINT(h), 1, 1, kind_of(f).store, {1, 0}, D3D11_USAGE_DEFAULT, UINT(D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET), 0, D3D11_RESOURCE_MISC_SHARED};
	ComPtr<IDXGIResource> r;
	if (FAILED(one->dev->CreateTexture2D(&d, nullptr, &t->t)) || FAILED(t->t.As(&r)) || FAILED(r->GetSharedHandle(handle)))
		return nullptr;
	one->views_of(*t, false);
	return t;
}

uint64_t mark_drawn()
{
	return one->fence && SUCCEEDED(one->marker->Signal(one->fence.Get(), one->marks + 1)) ? ++one->marks : 0;
}
bool wait_drawn(uint64_t mark)
{
	if (one->fence->GetCompletedValue() >= mark)
		return true;
	static thread_local HANDLE done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
	// Si una espera anterior se cansó, su aviso puede llegar ahora: por eso se vuelve a mirar.
	for (int i = 0; i < 4 && one->fence->GetCompletedValue() < mark; i++)
		if (FAILED(one->fence->SetEventOnCompletion(mark, done)) || WaitForSingleObject(done, 500) == WAIT_TIMEOUT)
			break;
	return one->fence->GetCompletedValue() >= mark;
}

bool open_gpu(Str &why)
{
	one = std::make_unique<D3d>();
	return one->open(why);
}
void close_gpu() {}
Gpu &gpu() { return *one; }
#endif
