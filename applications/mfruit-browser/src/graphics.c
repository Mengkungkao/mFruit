// GTK 4.18 asks EGL for a graphics mode and does not say for which OpenGL. EGL
// takes that as OpenGL ES 1, and Raspberry Pi OS's Mesa 26.2 has no mode for
// that any more, so GTK would draw with the processor, and WebKit with it: 16
// pictures a second where the screen shows 71 (docs/testing/browser-speed.md).
//
// GTK calls EGL through variables of libepoxy. This puts a function in front
// of one of them, which fills in OpenGL ES 2 where nothing is said.
#include "graphics.h"

#include <epoxy/egl.h>
#include <glib.h>

enum { MOST = 64 };

static PFNEGLCHOOSECONFIGPROC choose;

static EGLBoolean EGLAPIENTRY choose_with_kind(EGLDisplay display, const EGLint *asked, EGLConfig *configs,
                                               EGLint size, EGLint *count)
{
    EGLint wanted[MOST + 3];
    int length = 0;
    while (asked != NULL && asked[length] != EGL_NONE) {
        if (asked[length] == EGL_RENDERABLE_TYPE || length + 2 > MOST)
            return choose(display, asked, configs, size, count);
        wanted[length] = asked[length];
        wanted[length + 1] = asked[length + 1];
        length += 2;
    }
    wanted[length] = EGL_RENDERABLE_TYPE;
    wanted[length + 1] = EGL_OPENGL_ES2_BIT;
    wanted[length + 2] = EGL_NONE;
    return choose(display, wanted, configs, size, count);
}

void graphics_prepare(void)
{
    g_return_if_fail(choose == NULL);
    // EGL's own, as libepoxy's variable still holds a function that would look
    // for it at the first call and put it in place of ours.
    choose = (PFNEGLCHOOSECONFIGPROC)epoxy_eglGetProcAddress("eglChooseConfig");
    if (choose != NULL)
        epoxy_eglChooseConfig = choose_with_kind;
}
