// ntscene: renders the launcher's background scene (scene::CoreScene, the game's own CCore) into a
// 960x640 off-screen framebuffer for N ticks and saves a PNG. Self-test for CoreScene.
//   ntscene [--portable] [--config file] [--assets dir] [--out file.png] [--ticks N] [--size WxH]
//           [--alpha A] [--kick K]
// Exit code: 0 ok, 1 GL/window failure, 2 game files missing (CoreScene::init failed), 3 the image
// is empty (nothing drawn).
#define GLES1_NO_WRAP
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_opengl.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/Config.h"
#include "core/FileIO.h"
#include "core/Paths.h"
#include "ios/platform_paths.h"
#include "platform/CoreScene.h"
#include "stb_image_write.h"

static std::string arg(int argc, char** argv, const char* k, const char* def) {
    for (int i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], k)) return argv[i + 1];
    return def;
}
static bool has(int argc, char** argv, const char* k) {
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], k)) return true;
    return false;
}

typedef void(APIENTRY* PFN_GenFB)(GLsizei, GLuint*);
typedef void(APIENTRY* PFN_BindFB)(GLenum, GLuint);
typedef void(APIENTRY* PFN_FBTex)(GLenum, GLenum, GLenum, GLuint, GLint);

int main(int argc, char** argv) {
    if (has(argc, argv, "--portable")) nt::Paths::forcePortable(true);
    nt::Config cfg;
    std::string cfgFile = arg(argc, argv, "--config", "");
    cfg.load(cfgFile.empty() ? nt::Paths::configFile() : cfgFile);
    std::string assets = arg(argc, argv, "--assets", "");
    if (assets.empty()) assets = cfg.assetsDir();
    std::string out = arg(argc, argv, "--out", "ntscene.png");
    int ticks = atoi(arg(argc, argv, "--ticks", "60").c_str());
    int W = 960, H = 640;
    sscanf(arg(argc, argv, "--size", "960x640").c_str(), "%dx%d", &W, &H);
    float alpha = (float)atof(arg(argc, argv, "--alpha", "1").c_str());
    float kick = (float)atof(arg(argc, argv, "--kick", "0").c_str());

    if (!SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()); return 1; }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_Window* win = SDL_CreateWindow("ntscene", 64, 64, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    SDL_GLContext ctx = win ? SDL_GL_CreateContext(win) : nullptr;
    if (!ctx) { fprintf(stderr, "GL: %s\n", SDL_GetError()); return 1; }
    SDL_GL_MakeCurrent(win, ctx);
    ios::setAssetsDir(assets);

    // the "launcher" framebuffer: an RGBA texture W x H, cleared to the launcher's dark background
    auto genFB = (PFN_GenFB)SDL_GL_GetProcAddress("glGenFramebuffers");
    auto bindFB = (PFN_BindFB)SDL_GL_GetProcAddress("glBindFramebuffer");
    auto fbTex = (PFN_FBTex)SDL_GL_GetProcAddress("glFramebufferTexture2D");
    if (!genFB || !bindFB || !fbTex) { fprintf(stderr, "no FBOs\n"); return 1; }
    GLuint tex = 0, fb = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, 0x8058, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindTexture(GL_TEXTURE_2D, 0);
    genFB(1, &fb);
    bindFB(0x8D40, fb);
    fbTex(0x8D40, 0x8CE0, GL_TEXTURE_2D, tex, 0);

    scene::CoreScene sc;
    if (!sc.init()) { fprintf(stderr, "CoreScene::init failed (game files in %s?)\n", assets.c_str()); return 2; }
    if (kick > 0) sc.kick(kick);
    // a sentinel state the scene must leave untouched
    glViewport(7, 9, 11, 13);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, W, H);
    glClearColor(0.02f, 0.01f, 0.05f, 1.0f);
    for (int i = 0; i < ticks; i++) {
        sc.tick();
        glClear(GL_COLOR_BUFFER_BIT);
        sc.render(0, 0, W, H, alpha);
    }
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    GLint boundFb = 0;
    glGetIntegerv(0x8CA6, &boundFb);
    bool stateOk = vp[0] == 7 && vp[1] == 9 && vp[2] == 11 && vp[3] == 13 && glIsEnabled(GL_SCISSOR_TEST) &&
                   (GLuint)boundFb == fb;
    std::vector<uint8_t> px((size_t)W * H * 4), img((size_t)W * H * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    long lit = 0;
    for (int y = 0; y < H; y++) {
        memcpy(&img[(size_t)y * W * 4], &px[(size_t)(H - 1 - y) * W * 4], (size_t)W * 4);
        for (int x = 0; x < W; x++) {
            uint8_t* p = &img[((size_t)y * W + x) * 4];
            p[3] = 255;
            if (p[0] + p[1] + p[2] > 120) lit++;
        }
    }
    stbi_write_png(out.c_str(), W, H, 4, img.data(), W * 4);
    printf("ntscene: %d ticks, %dx%d, %.1f%% lit pixels, GL state restored: %s -> %s\n", ticks, W, H,
           100.0 * lit / ((double)W * H), stateOk ? "yes" : "NO", out.c_str());
    sc.shutdown();
    SDL_GL_DestroyContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    if (!stateOk) return 4;
    return lit > 0 ? 0 : 3;
}
