#!/usr/bin/env python3
"""Generuje src/gfx/gl_funcs.h + gl_funcs.cpp: wskazniki funkcji OpenGL dla Windows.

Windows (opengl32.dll) eksportuje tylko OpenGL 1.1 - pozostale funkcje trzeba pobrac z
wglGetProcAddress po utworzeniu kontekstu. Skrypt zbiera nazwy gl* uzyte w zrodlach silnika
i w backendzie ImGui, sprawdza je w third_party/gl/GL/glcorearb.h i tworzy:
  extern PFNGLxxxPROC er75gl_glXxx;  #define glXxx er75gl_glXxx
Uruchom po dodaniu nowej funkcji GL:  python3 tools/gen_gl_loader.py
"""
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HDR = os.path.join(ROOT, "third_party", "gl", "GL", "glcorearb.h")
SRC_DIRS = [os.path.join(ROOT, "src")]
EXTRA = [os.path.join(ROOT, "third_party", "imgui", "backends", "imgui_impl_opengl3.cpp")]

known = set(re.findall(r"GLAPI\s+[^;]*?APIENTRY\s+(gl[A-Z]\w*)\s*\(", open(HDR).read()))
used = set()
files = list(EXTRA)
for d in SRC_DIRS:
    for dp, _, fns in os.walk(d):
        files += [os.path.join(dp, f) for f in fns if f.endswith((".cpp", ".h")) and not f.startswith("gl_funcs")]
for f in files:
    used |= set(re.findall(r"\b(gl[A-Z]\w*)\s*\(", open(f, encoding="utf-8", errors="ignore").read()))
names = sorted(used & known)

h = ["#pragma once",
     "// WYGENEROWANE przez tools/gen_gl_loader.py - nie edytowac recznie.",
     "// Windows: wskazniki funkcji OpenGL pobierane po utworzeniu kontekstu (opengl32.dll ma tylko GL 1.1).",
     "#ifdef _WIN32",
     "bool er75LoadGL(void* (*getProc)(const char*), const char** firstMissing);"]
for n in names:
    h.append("extern PFN%sPROC er75gl_%s;" % (n.upper(), n))
    h.append("#define %s er75gl_%s" % (n, n))
h.append("#endif")
c = ["// WYGENEROWANE przez tools/gen_gl_loader.py - nie edytowac recznie.",
     "#ifdef _WIN32",
     '#include "gfx/gl.h"',
     ""]
for n in names:
    c.append("PFN%sPROC er75gl_%s = nullptr;" % (n.upper(), n))
c += ["",
      "bool er75LoadGL(void* (*getProc)(const char*), const char** firstMissing) {",
      "    int missing = 0;",
      "    if (firstMissing) *firstMissing = nullptr;"]
for n in names:
    c.append('    er75gl_%s = reinterpret_cast<PFN%sPROC>(getProc("%s"));' % (n, n.upper(), n))
    c.append('    if (!er75gl_%s && missing++ == 0 && firstMissing) *firstMissing = "%s";' % (n, n))
c += ["    return missing == 0;", "}", "#endif", ""]
open(os.path.join(ROOT, "src", "gfx", "gl_funcs.h"), "w").write("\n".join(h) + "\n")
open(os.path.join(ROOT, "src", "gfx", "gl_funcs.cpp"), "w").write("\n".join(c))
print("funkcji GL:", len(names))
