#pragma once
// OpenGL 4.6 core - deklaracje funkcji.
//  Linux: libOpenGL (GLVND) eksportuje wszystkie funkcje GL i kieruje je do sterownika aktywnego kontekstu EGL.
//  Windows: opengl32.dll ma tylko GL 1.1 - funkcje sa wskaznikami ladowanymi po utworzeniu kontekstu WGL
//           (gfx/gl_funcs.h, generowane przez tools/gen_gl_loader.py).
#ifdef _WIN32
#ifndef APIENTRY
#define APIENTRY __stdcall  // bez tego glcorearb.h dolaczylby <windows.h> (makra near/far/min/max)
#endif
#include <GL/glcorearb.h>
#include "gfx/gl_funcs.h"
#else
#ifndef GL_GLEXT_PROTOTYPES
#define GL_GLEXT_PROTOTYPES 1
#endif
#include <GL/glcorearb.h>
#endif
