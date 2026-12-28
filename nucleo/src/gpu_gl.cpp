// OpenGL 3.3 por EGL, para Linux.
#ifndef _WIN32
#include "gpu.h"
#include "x11.h"
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <GL/glext.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <cstring>

#ifndef GL_TEXTURE_SRGB_DECODE_EXT
#define GL_TEXTURE_SRGB_DECODE_EXT 0x8A48
#define GL_DECODE_EXT 0x8A49
#define GL_SKIP_DECODE_EXT 0x8A4A
#endif

namespace {
struct GlTexture : Texture {
	GLuint id = 0, fbo = 0;
	~GlTexture() override
	{
		Using u;
		if (fbo)
			glDeleteFramebuffers(1, &fbo);
		glDeleteTextures(1, &id);
	}
};
struct Kind {
	GLint inner;
	GLenum format, type;
	int bytes;
};
Kind kind_of(Format f)
{
	switch (f) {
	case Format::bgra: return {GL_SRGB8_ALPHA8, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, 4};
	case Format::rgba: return {GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE, 4};
	case Format::r8: return {GL_R8, GL_RED, GL_UNSIGNED_BYTE, 1};
	case Format::rg8: return {GL_RG8, GL_RG, GL_UNSIGNED_BYTE, 2};
	case Format::half: return {GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, 8};
	}
	return {};
}
constexpr char HEAD[] = R"(#version 330 core
#define float2 vec2
#define float3 vec3
#define float4 vec4
#define lerp mix
#define frac fract
#define saturate(x) clamp(x, 0.0, 1.0)
#define atan2 atan
#define TEX(n, uv) textureLod(t##n, uv, 0.0)
)";
constexpr char VERTEX[] = "uniform float4 v[4];\nout float2 at;\nvoid main() { gl_Position = float4(v[gl_VertexID].xy, 0.0, 1.0); at = v[gl_VertexID].zw; }";

struct GlShader {
	GLuint program = 0;
	GLint v = -1, p = -1;
	~GlShader()
	{
		if (program)
			glDeleteProgram(program);
	}
};

class Gl : public Gpu {
public:
	EGLDisplay display = EGL_NO_DISPLAY;
	EGLConfig config = nullptr;
	EGLContext context = EGL_NO_CONTEXT;
	EGLSurface rest = EGL_NO_SURFACE, now = EGL_NO_SURFACE;
	std::recursive_mutex lock;
	int depth = 0, height = 0;
	bool flip = false;
	GLuint vao = 0, samplers[2][2][2] = {};
	int tw = 0, th = 0;

	bool open(Str &why)
	{
		auto get = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
		display = get ? get(EGL_PLATFORM_X11_KHR, x_display(), nullptr) : eglGetDisplay((EGLNativeDisplayType)x_display());
		if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr)) {
			why = "No pude iniciar la tarjeta gráfica.";
			return false;
		}
		eglBindAPI(EGL_OPENGL_API);
		const EGLint want[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT | EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 0, EGL_NONE};
		// La vista previa pide una configuración con el mismo formato que las ventanas normales.
		std::vector<EGLConfig> all(256);
		EGLint n = 0, visual = 0;
		eglChooseConfig(display, want, all.data(), 256, &n);
		const EGLint usual = (EGLint)XVisualIDFromVisual(DefaultVisual(x_display(), DefaultScreen(x_display())));
		for (int i = 0; i < n; i++)
			if (eglGetConfigAttrib(display, all[i], EGL_NATIVE_VISUAL_ID, &visual) && visual == usual) {
				config = all[i];
				break;
			}
		if (!config && n)
			config = all[0];
		const EGLint version[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3, EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
		const EGLint tiny[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
		context = config ? eglCreateContext(display, config, EGL_NO_CONTEXT, version) : EGL_NO_CONTEXT;
		if (context == EGL_NO_CONTEXT) {
			why = "Tu tarjeta gráfica no es compatible con el motor.";
			return false;
		}
		rest = eglCreatePbufferSurface(display, config, tiny);
		enter();
		glGenVertexArrays(1, &vao);
		for (int s = 0; s < 2; s++)
			for (int d = 0; d < 2; d++)
				for (int w = 0; w < 2; w++) {
					GLuint &x = samplers[s][d][w];
					glGenSamplers(1, &x);
					for (GLenum k : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER})
						glSamplerParameteri(x, k, s ? GL_LINEAR : GL_NEAREST);
					for (GLenum k : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
						glSamplerParameteri(x, k, w ? GL_REPEAT : GL_CLAMP_TO_EDGE);
					glSamplerParameteri(x, GL_TEXTURE_SRGB_DECODE_EXT, d ? GL_DECODE_EXT : GL_SKIP_DECODE_EXT);
				}
		glGetError();
		leave();
		return true;
	}
	void enter() override
	{
		lock.lock();
		if (depth++ == 0) {
			eglBindAPI(EGL_OPENGL_API);
			eglMakeCurrent(display, rest, rest, context);
			now = rest;
			glBindVertexArray(vao);
			glDisable(GL_DEPTH_TEST);
			glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
			glPixelStorei(GL_PACK_ALIGNMENT, 1);
		}
	}
	void leave() override
	{
		if (--depth == 0)
			eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
		lock.unlock();
	}
	Str name() override
	{
		Using u;
		return Str((const char *)glGetString(GL_RENDERER)) + ", OpenGL " + (const char *)glGetString(GL_VERSION);
	}
	Tex create(int w, int h, Format f, bool target, const void *data, int stride) override
	{
		Using u;
		auto t = std::make_shared<GlTexture>();
		t->w = w, t->h = h, t->format = f;
		Kind k = kind_of(f);
		glGenTextures(1, &t->id);
		glBindTexture(GL_TEXTURE_2D, t->id);
		glPixelStorei(GL_UNPACK_ROW_LENGTH, stride ? stride / k.bytes : 0);
		glTexImage2D(GL_TEXTURE_2D, 0, k.inner, w, h, 0, k.format, k.type, data);
		glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
		if (target) {
			glGenFramebuffers(1, &t->fbo);
			glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->id, 0);
			glClearColor(0, 0, 0, 0);
			glDisable(GL_SCISSOR_TEST);
			glClear(GL_COLOR_BUFFER_BIT);
		}
		return t;
	}
	void update(Texture &x, const void *data, int stride) override
	{
		Using u;
		auto &t = static_cast<GlTexture &>(x);
		Kind k = kind_of(t.format);
		glBindTexture(GL_TEXTURE_2D, t.id);
		glPixelStorei(GL_UNPACK_ROW_LENGTH, stride / k.bytes);
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, t.w, t.h, k.format, k.type, data);
		glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
	}
	void target(Texture &x, const Color *clear) override
	{
		auto &t = static_cast<GlTexture &>(x);
		glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
		place(t.w, t.h, false, clear);
	}
	void place(int w, int h, bool upside, const Color *clear)
	{
		tw = w, th = h, flip = upside;
		glDisable(GL_SCISSOR_TEST);
		glViewport(0, 0, w, h);
		if (clear) {
			glDisable(GL_FRAMEBUFFER_SRGB);
			glClearColor(clear->r, clear->g, clear->b, clear->a);
			glClear(GL_COLOR_BUFFER_BIT);
		}
	}
	struct Window : Surface {
		Gl &g;
		EGLSurface s;
		Window(Gl &g, EGLSurface s) : g(g), s(s) {}
		~Window() override
		{
			Using u;
			if (g.now == s)
				eglMakeCurrent(g.display, g.rest, g.rest, g.context), g.now = g.rest;
			eglDestroySurface(g.display, s);
		}
		void resize(int, int) override {}
		bool show() override { return eglSwapBuffers(g.display, s), true; }
	};
	void target(Surface &x, int w, int h, const Color &clear) override
	{
		auto &s = static_cast<Window &>(x);
		if (now != s.s) {
			eglMakeCurrent(display, s.s, s.s, context);
			eglSwapInterval(display, 0);
			now = s.s;
		}
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		place(w, h, true, &clear);
	}
	void clip(int x, int y, int w, int h) override
	{
		glEnable(GL_SCISSOR_TEST);
		glScissor(x, flip ? th - y - h : y, w, h);
	}
	GlShader &ready(Shader &s)
	{
		if (!s.made) {
			auto g = std::make_shared<GlShader>();
			auto build = [&](GLenum type, const Str &code) {
				GLuint x = glCreateShader(type);
				const char *c = code.c_str();
				glShaderSource(x, 1, &c, nullptr);
				glCompileShader(x);
				GLint ok = 0;
				glGetShaderiv(x, GL_COMPILE_STATUS, &ok);
				if (!ok) {
					char log[2048] = "";
					glGetShaderInfoLog(x, sizeof log, nullptr, log);
					note(Level::error, "sombreado %s: %s", s.name, log);
				}
				glAttachShader(g->program, x);
				glDeleteShader(x);
			};
			g->program = glCreateProgram();
			build(GL_VERTEX_SHADER, Str(HEAD) + VERTEX);
			build(GL_FRAGMENT_SHADER, Str(HEAD) + "in float2 at;\nout float4 result;\nuniform float4 p[8];\nuniform sampler2D t0;\nuniform sampler2D t1;\nuniform sampler2D t2;\nuniform sampler2D t3;\n" + s.body +
				"\nvoid main() { result = paint(at); }");
			glLinkProgram(g->program);
			glUseProgram(g->program);
			g->v = glGetUniformLocation(g->program, "v");
			g->p = glGetUniformLocation(g->program, "p");
			for (int i = 0; i < 4; i++)
				glUniform1i(glGetUniformLocation(g->program, ("t" + std::to_string(i)).c_str()), i);
			s.made = g;
		}
		return *static_cast<GlShader *>(s.made.get());
	}
	void draw(const Draw &d) override
	{
		GlShader &s = ready(d.shader);
		glUseProgram(s.program);
		float v[4][4];
		for (int i = 0; i < 4; i++) {
			float y = d.quad.xy[i][1] / th * 2 - 1;
			v[i][0] = d.quad.xy[i][0] / tw * 2 - 1, v[i][1] = flip ? -y : y, v[i][2] = d.quad.uv[i][0], v[i][3] = d.quad.uv[i][1];
		}
		glUniform4fv(s.v, 4, v[0]);
		glUniform4fv(s.p, 8, d.p.data());
		for (int i = 0; i < 4 && d.tex[i]; i++) {
			glActiveTexture(GL_TEXTURE0 + i);
			glBindTexture(GL_TEXTURE_2D, static_cast<const GlTexture *>(d.tex[i])->id);
			glBindSampler(i, samplers[d.smooth][d.linear][d.wrap]);
		}
		glActiveTexture(GL_TEXTURE0);
		d.linear ? glEnable(GL_FRAMEBUFFER_SRGB) : glDisable(GL_FRAMEBUFFER_SRGB);
		if (d.blend == Blend::none)
			glDisable(GL_BLEND);
		else {
			glEnable(GL_BLEND);
			GLenum how = GL_FUNC_ADD, from = GL_ONE, to = GL_ONE_MINUS_SRC_ALPHA;
			switch (d.blend) {
			case Blend::add: to = GL_ONE; break;
			case Blend::subtract: how = GL_FUNC_REVERSE_SUBTRACT, to = GL_ONE; break;
			case Blend::screen: to = GL_ONE_MINUS_SRC_COLOR; break;
			case Blend::multiply: from = GL_DST_COLOR; break;
			case Blend::lighten: how = GL_MAX, to = GL_ONE; break;
			case Blend::darken: how = GL_MIN, to = GL_ONE; break;
			default: break;
			}
			glBlendEquationSeparate(how, GL_FUNC_ADD);
			glBlendFuncSeparate(from, to, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		}
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	}
	struct Copy : Readback {
		GLuint buffer = 0;
		int w, h;
		Kind k;
		Copy(int w, int h, Format f) : w(w), h(h), k(kind_of(f))
		{
			glGenBuffers(1, &buffer);
			glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer);
			glBufferData(GL_PIXEL_PACK_BUFFER, w * h * k.bytes, nullptr, GL_STREAM_READ);
			glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
		}
		~Copy() override
		{
			Using u;
			glDeleteBuffers(1, &buffer);
		}
		void copy(const Texture &t) override
		{
			glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<const GlTexture &>(t).fbo);
			glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer);
			glReadPixels(0, 0, w, h, k.format, k.type, nullptr);
			glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
		}
		const uint8_t *map(int &stride) override
		{
			stride = w * k.bytes;
			glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer);
			return static_cast<const uint8_t *>(glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, w * h * k.bytes, GL_MAP_READ_BIT));
		}
		void unmap() override
		{
			glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
			glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
		}
	};
	std::unique_ptr<Readback> readback(int w, int h, Format f) override
	{
		Using u;
		return std::make_unique<Copy>(w, h, f);
	}
	std::unique_ptr<Surface> surface(uint64_t window, int, int) override
	{
		Using u;
		EGLSurface s = eglCreateWindowSurface(display, config, (EGLNativeWindowType)window, nullptr);
		return s == EGL_NO_SURFACE ? nullptr : std::make_unique<Window>(*this, s);
	}
	void flush() override { glFlush(); }
};
std::unique_ptr<Gl> one;
} // namespace

bool open_gpu(Str &why)
{
	one = std::make_unique<Gl>();
	return one->open(why);
}
void close_gpu()
{
	// El proceso termina enseguida: el sistema libera lo demás.
	if (one)
		eglTerminate(one->display);
}
Gpu &gpu() { return *one; }
#endif
