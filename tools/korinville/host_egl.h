// host_egl.h -- banc d'essai Linux : un contexte OpenGL ES 3 sans écran (EGL surfaceless, Mesa llvmpipe) et une image PNG.
#pragma once
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>

static GLuint hostFbo;
static int hostW, hostH;

static bool hostGL (int w, int h)
{
	auto gpd = (PFNEGLGETPLATFORMDISPLAYEXTPROC) eglGetProcAddress ("eglGetPlatformDisplayEXT");
	EGLDisplay d = gpd (EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
	if (!eglInitialize (d, nullptr, nullptr)) return false;
	eglBindAPI (EGL_OPENGL_ES_API);
	EGLint ca[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE }, n = 0;
	EGLConfig cf;
	eglChooseConfig (d, ca, &cf, 1, &n);
	EGLint xa[] = { EGL_CONTEXT_MAJOR_VERSION, 3, EGL_NONE };
	EGLContext c = eglCreateContext (d, n ? cf : nullptr, EGL_NO_CONTEXT, xa);
	if (!c || !eglMakeCurrent (d, EGL_NO_SURFACE, EGL_NO_SURFACE, c)) return false;
	hostW = w, hostH = h;
	GLuint t, z;
	glGenTextures (1, &t), glBindTexture (GL_TEXTURE_2D, t), glTexStorage2D (GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
	glGenRenderbuffers (1, &z), glBindRenderbuffer (GL_RENDERBUFFER, z), glRenderbufferStorage (GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
	glGenFramebuffers (1, &hostFbo), glBindFramebuffer (GL_FRAMEBUFFER, hostFbo);
	glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
	glFramebufferRenderbuffer (GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, z);
	return glCheckFramebufferStatus (GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}
static bool hostShot (const char *path)	// (PPM ; topng.py en fait un PNG)
{
	glBindFramebuffer (GL_FRAMEBUFFER, hostFbo);
	std::vector<unsigned char> px ((size_t) hostW * hostH * 4);
	glReadPixels (0, 0, hostW, hostH, GL_RGBA, GL_UNSIGNED_BYTE, px.data ());
	FILE *f = fopen (path, "wb");
	if (!f) return false;
	fprintf (f, "P6 %d %d 255\n", hostW, hostH);
	for (int y = hostH - 1; y >= 0; y--) for (int x = 0; x < hostW; x++) fwrite (&px[(size_t) (y * hostW + x) * 4], 1, 3, f);
	fclose (f);
	return true;
}
static std::vector<unsigned char> hostFile (const char *p)
{
	std::vector<unsigned char> v;
	if (FILE *f = fopen (p, "rb")) {
		fseek (f, 0, SEEK_END), v.resize ((size_t) ftell (f)), rewind (f);
		if (fread (v.data (), 1, v.size (), f) != v.size ()) v.clear ();
		fclose (f);
	}
	return v;
}
