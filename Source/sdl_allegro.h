#pragma once

#include "platform.h"
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <SDL2/SDL_image.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>

// ─── Types ────────────────────────────────────────────────────────────────

struct BITMAP {
    SDL_Texture* tex;
    int w, h;
};

typedef TTF_Font FONT;
typedef FILE     PACKFILE;

struct DATAFILE {
    void* dat;
    int   type;
    long  size;
};

// ─── SDL internal state ───────────────────────────────────────────────────

static SDL_Window*   _sdl_win = nullptr;
static SDL_Renderer* _sdl_ren = nullptr;

// ─── Allegro globals (not declared in Castle.cpp) ─────────────────────────

static BITMAP* screen        = nullptr;
static FONT*   font          = nullptr;
static char    allegro_error[256] = {};

// ─── Screen dimensions ────────────────────────────────────────────────────

#define SCREEN_W 1024
#define SCREEN_H  768

// ─── GFX mode constants ───────────────────────────────────────────────────

#define GFX_AUTODETECT 0
#define GFX_TEXT       1

// ─── Color packing/unpacking ──────────────────────────────────────────────

static inline int  makecol(int r, int g, int b) { return (r<<16)|(g<<8)|b; }
static inline int  getr(int c) { return (c>>16)&0xFF; }
static inline int  getg(int c) { return (c>>8) &0xFF; }
static inline int  getb(int c) { return  c     &0xFF; }

// Bright pink is Allegro's mask color (transparent) in 16-bit mode
#define _MASK_COLOR  0xFF00FF

// ─── Internal helpers ─────────────────────────────────────────────────────

static inline void _set_target(BITMAP* dst) {
    SDL_SetRenderTarget(_sdl_ren, (dst && dst->tex) ? dst->tex : nullptr);
}

// Set renderer draw color; mask color uses alpha=0 so it erases pixels.
static inline void _draw_color(int c) {
    if (c == _MASK_COLOR) {
        SDL_SetRenderDrawBlendMode(_sdl_ren, SDL_BLENDMODE_NONE);
        SDL_SetRenderDrawColor(_sdl_ren, 255, 0, 255, 0);
    } else {
        SDL_SetRenderDrawBlendMode(_sdl_ren, SDL_BLENDMODE_NONE);
        SDL_SetRenderDrawColor(_sdl_ren, getr(c), getg(c), getb(c), 255);
    }
}

// ─── BITMAP lifecycle ─────────────────────────────────────────────────────

static inline BITMAP* create_bitmap(int w, int h) {
    SDL_Texture* tex = SDL_CreateTexture(_sdl_ren,
        SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, w, h);
    if (!tex) return nullptr;
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    // Initialize all pixels to transparent black
    SDL_SetRenderTarget(_sdl_ren, tex);
    SDL_SetRenderDrawBlendMode(_sdl_ren, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(_sdl_ren, 0, 0, 0, 0);
    SDL_RenderClear(_sdl_ren);
    SDL_SetRenderTarget(_sdl_ren, nullptr);
    return new BITMAP{tex, w, h};
}

static inline void destroy_bitmap(BITMAP* b) {
    if (!b) return;
    if (b->tex) SDL_DestroyTexture(b->tex);
    delete b;
}

// ─── Draw operations ──────────────────────────────────────────────────────

static inline void clear_to_color(BITMAP* bmp, int color) {
    _set_target(bmp);
    SDL_SetRenderDrawBlendMode(_sdl_ren, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(_sdl_ren, getr(color), getg(color), getb(color), 255);
    SDL_RenderClear(_sdl_ren);
}

// Straight copy — no transparency
static inline void blit(BITMAP* src, BITMAP* dst,
                         int sx, int sy, int dx, int dy, int w, int h) {
    if (!src || !src->tex) return;
    _set_target(dst);
    SDL_SetTextureBlendMode(src->tex, SDL_BLENDMODE_NONE);
    SDL_Rect sr{sx, sy, w, h}, dr{dx, dy, w, h};
    SDL_RenderCopy(_sdl_ren, src->tex, &sr, &dr);
}

// Draw with mask-color transparency (whole source, natural size)
static inline void draw_sprite(BITMAP* dst, BITMAP* src, int x, int y) {
    if (!src || !src->tex) return;
    _set_target(dst);
    SDL_SetTextureBlendMode(src->tex, SDL_BLENDMODE_BLEND);
    SDL_Rect dr{x, y, src->w, src->h};
    SDL_RenderCopy(_sdl_ren, src->tex, nullptr, &dr);
}

// Draw sub-rect with mask-color transparency
static inline void masked_blit(BITMAP* src, BITMAP* dst,
                                 int sx, int sy, int dx, int dy, int w, int h) {
    if (!src || !src->tex) return;
    _set_target(dst);
    SDL_SetTextureBlendMode(src->tex, SDL_BLENDMODE_BLEND);
    SDL_Rect sr{sx, sy, w, h}, dr{dx, dy, w, h};
    SDL_RenderCopy(_sdl_ren, src->tex, &sr, &dr);
}

static inline void rectfill(BITMAP* bmp, int x1, int y1, int x2, int y2, int color) {
    _set_target(bmp);
    _draw_color(color);
    SDL_Rect r{x1, y1, x2 - x1, y2 - y1};
    SDL_RenderFillRect(_sdl_ren, &r);
}

static inline void hline(BITMAP* bmp, int x1, int y, int x2, int color) {
    _set_target(bmp);
    _draw_color(color);
    SDL_RenderDrawLine(_sdl_ren, x1, y, x2, y);
}

static inline void vline(BITMAP* bmp, int x, int y1, int y2, int color) {
    _set_target(bmp);
    _draw_color(color);
    SDL_RenderDrawLine(_sdl_ren, x, y1, x, y2);
}

static inline void putpixel(BITMAP* bmp, int x, int y, int color) {
    _set_target(bmp);
    _draw_color(color);
    SDL_RenderDrawPoint(_sdl_ren, x, y);
}

// SDL2 double-buffering doesn't preserve the back buffer between frames.
// Re-composite the game buffer onto the window before any direct-to-screen
// drawing (modals, popups) so the background is always current.
static inline void acquire_screen() {
    extern BITMAP* buffer;
    if (buffer && buffer->tex) {
        SDL_SetRenderTarget(_sdl_ren, nullptr);
        SDL_SetTextureBlendMode(buffer->tex, SDL_BLENDMODE_NONE);
        SDL_RenderCopy(_sdl_ren, buffer->tex, nullptr, nullptr);
    }
}

static inline void release_screen() {
    SDL_SetRenderTarget(_sdl_ren, nullptr);
    SDL_RenderPresent(_sdl_ren);
}

// ─── Text rendering ───────────────────────────────────────────────────────

static inline void _render_text(BITMAP* dst, FONT* fnt, const char* text,
                                  int x, int y, int color, bool centered) {
    if (!fnt || !text || !text[0]) return;
    SDL_Color c = {(Uint8)getr(color), (Uint8)getg(color), (Uint8)getb(color), 255};
    SDL_Surface* surf = TTF_RenderText_Solid(fnt, text, c);
    if (!surf) return;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(_sdl_ren, surf);
    int tw = surf->w, th = surf->h;
    SDL_FreeSurface(surf);
    if (!tex) return;
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    _set_target(dst);
    int rx = centered ? x - tw / 2 : x;
    SDL_Rect dr{rx, y, tw, th};
    SDL_RenderCopy(_sdl_ren, tex, nullptr, &dr);
    SDL_DestroyTexture(tex);
}

#define textout(bmp, fnt, str, x, y, col) \
    _render_text(bmp, fnt, str, x, y, col, false)

#define textout_centre(bmp, fnt, str, x, y, col) \
    _render_text(bmp, fnt, str, x, y, col, true)

static inline void textprintf(BITMAP* dst, FONT* fnt, int x, int y, int color,
                               const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    _render_text(dst, fnt, buf, x, y, color, false);
}

static inline int text_length(FONT* fnt, const char* str) {
    if (!fnt || !str || !str[0]) return 0;
    int w = 0, h = 0;
    TTF_SizeText(fnt, str, &w, &h);
    return w;
}

static inline int text_height(FONT* fnt) {
    return fnt ? TTF_FontHeight(fnt) : 16;
}

// ─── Keyboard scancodes ───────────────────────────────────────────────────

#define KEY_A           SDL_SCANCODE_A
#define KEY_B           SDL_SCANCODE_B
#define KEY_C           SDL_SCANCODE_C
#define KEY_D           SDL_SCANCODE_D
#define KEY_E           SDL_SCANCODE_E
#define KEY_F           SDL_SCANCODE_F
#define KEY_G           SDL_SCANCODE_G
#define KEY_H           SDL_SCANCODE_H
#define KEY_I           SDL_SCANCODE_I
#define KEY_J           SDL_SCANCODE_J
#define KEY_K           SDL_SCANCODE_K
#define KEY_L           SDL_SCANCODE_L
#define KEY_M           SDL_SCANCODE_M
#define KEY_N           SDL_SCANCODE_N
#define KEY_O           SDL_SCANCODE_O
#define KEY_P           SDL_SCANCODE_P
#define KEY_Q           SDL_SCANCODE_Q
#define KEY_R           SDL_SCANCODE_R
#define KEY_S           SDL_SCANCODE_S
#define KEY_T           SDL_SCANCODE_T
#define KEY_U           SDL_SCANCODE_U
#define KEY_V           SDL_SCANCODE_V
#define KEY_W           SDL_SCANCODE_W
#define KEY_X           SDL_SCANCODE_X
#define KEY_Y           SDL_SCANCODE_Y
#define KEY_Z           SDL_SCANCODE_Z
#define KEY_ENTER       SDL_SCANCODE_RETURN
#define KEY_ENTER_PAD   SDL_SCANCODE_KP_ENTER
#define KEY_ESC         SDL_SCANCODE_ESCAPE
#define KEY_SPACE       SDL_SCANCODE_SPACE
#define KEY_LEFT        SDL_SCANCODE_LEFT
#define KEY_RIGHT       SDL_SCANCODE_RIGHT
#define KEY_UP          SDL_SCANCODE_UP
#define KEY_DOWN        SDL_SCANCODE_DOWN
#define KEY_F1          SDL_SCANCODE_F1
#define KEY_F2          SDL_SCANCODE_F2
#define KEY_F3          SDL_SCANCODE_F3
#define KEY_F4          SDL_SCANCODE_F4
#define KEY_F5          SDL_SCANCODE_F5
#define KEY_F6          SDL_SCANCODE_F6
#define KEY_F7          SDL_SCANCODE_F7
#define KEY_F8          SDL_SCANCODE_F8
#define KEY_F9          SDL_SCANCODE_F9
#define KEY_F10         SDL_SCANCODE_F10

// Per-scancode event buffer: records key-down events not yet consumed by key[]
static uint8_t _key_event_buf[SDL_NUM_SCANCODES] = {};

// Drain SDL event queue, recording key-down events. Window close maps to ESC.
static inline void _process_sdl_events() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT)
            _key_event_buf[SDL_SCANCODE_ESCAPE] = 1;
        else if (e.type == SDL_KEYDOWN && !e.key.repeat)
            _key_event_buf[e.key.keysym.scancode] = 1;
    }
}

// key[K]: true if key is physically held OR a key-down event is pending.
// Consumes the pending event on read so one tap exits exactly one wait loop.
struct _KeyState {
    bool operator[](int k) const {
        _process_sdl_events();
        bool held = SDL_GetKeyboardState(nullptr)[k] != 0;
        bool ev   = _key_event_buf[k] != 0;
        _key_event_buf[k] = 0;
        return held || ev;
    }
};
static _KeyState key;

static inline bool keypressed() {
    _process_sdl_events();
    for (int i = 0; i < SDL_NUM_SCANCODES; i++)
        if (_key_event_buf[i]) return true;
    return false;
}

static inline int readkey() {
    for (;;) {
        _process_sdl_events();
        for (int i = 0; i < SDL_NUM_SCANCODES; i++) {
            if (_key_event_buf[i]) {
                _key_event_buf[i] = 0;
                SDL_Keycode kc = SDL_GetKeyFromScancode((SDL_Scancode)i);
                return (kc >= 0 && kc < 128) ? (int)kc : 0;
            }
        }
        SDL_Delay(10);
    }
}

static inline void clear_keybuf() {
    _process_sdl_events();
    memset(_key_event_buf, 0, sizeof(_key_event_buf));
}

// ─── Allegro init / shutdown ──────────────────────────────────────────────

static inline int allegro_init() {
    return SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) == 0 ? 0 : -1;
}

static inline void install_keyboard() {}
static inline void install_mouse()    {}
static inline void install_timer()    {}
static inline void text_mode(int)     {}
static inline int  set_color_depth(int) { return 0; }

static inline int set_gfx_mode(int mode, int w, int h, int, int) {
    if (mode == GFX_TEXT) return 0;
    _sdl_win = SDL_CreateWindow("Castle Adventure",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, 0);
    if (!_sdl_win) {
        snprintf(allegro_error, sizeof(allegro_error), "%s", SDL_GetError());
        return -1;
    }
    _sdl_ren = SDL_CreateRenderer(_sdl_win, -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_TARGETTEXTURE);
    if (!_sdl_ren) {
        snprintf(allegro_error, sizeof(allegro_error), "%s", SDL_GetError());
        return -1;
    }
    TTF_Init();
    IMG_Init(0);  // BMP support is built-in; no external-library flag needed
    screen = new BITMAP{nullptr, w, h};
    return 0;
}

#define allegro_message(fmt, ...) fprintf(stderr, fmt, ##__VA_ARGS__)

// ─── Allegro utility macros ───────────────────────────────────────────────

#ifndef ABS
#define ABS(x) ((x) < 0 ? -(x) : (x))
#endif

// Allegro rest() = sleep for ms milliseconds
static inline void rest(uint32_t ms) { SDL_Delay(ms); }

// ─── Timer stubs (Step 6 will implement the real replacement) ────────────

#define LOCK_VARIABLE(x)    ((void)0)
#define LOCK_FUNCTION(x)    ((void)0)
#define install_int(fn, ms) ((void)0)
#define END_OF_FUNCTION(fn)
#define END_OF_MAIN()

// ─── Datafile loading ─────────────────────────────────────────────────────

// Names in the same order as data.h (index 89 = MY_FONT, loaded as TTF)
static const char* const _dat_names[110] = {
    "BLANK","CHARACTER","FLOOR",
    "ITEM000","ITEM001","ITEM002","ITEM003","ITEM004","ITEM005","ITEM006","ITEM007",
    "ITEM008","ITEM009","ITEM010","ITEM011","ITEM012","ITEM013","ITEM014","ITEM015",
    "ITEM016","ITEM017","ITEM018","ITEM019","ITEM020","ITEM021",
    "MON0000","MON0001","MON0002","MON0003","MON0004","MON0005","MON0006","MON0007",
    "MON1000","MON1001","MON1002","MON1003","MON1004","MON1005","MON1006","MON1007",
    "MON2000","MON2001","MON2002","MON2003","MON2004","MON2005","MON2006","MON2007",
    "MON3000","MON3001","MON3002","MON3003","MON3004","MON3005","MON3006","MON3007",
    "MON4000","MON4001","MON4002","MON4003","MON4004","MON4005","MON4006","MON4007",
    "MON5000","MON5001","MON5002","MON5003","MON5004","MON5005","MON5006","MON5007",
    "MON6000","MON6001","MON6002","MON6003","MON6004","MON6005","MON6006","MON6007",
    "MON7000","MON7001","MON7002","MON7003","MON7004","MON7005","MON7006","MON7007",
    nullptr,  // [89] MY_FONT — loaded separately as TTF
    "TILE000","TILE001","TILE002","TILE003","TILE004","TILE005","TILE006","TILE007",
    "TILE008","TILE009","TILE010","TILE011","TILE012","TILE013","TILE014","TILE015",
    "TILE016","TILE017","TILE018","TILE019"
};

static inline BITMAP* _load_sprite(const char* name) {
    char path[256];
    snprintf(path, sizeof(path), "data/%s.bmp", name);
    SDL_Surface* surf = IMG_Load(path);
    if (!surf) {
        fprintf(stderr, "Warning: could not load %s: %s\n", path, IMG_GetError());
        return nullptr;
    }
    // Pink (255,0,255) is the Allegro 16-bit mask color → transparent
    SDL_SetColorKey(surf, SDL_TRUE, SDL_MapRGB(surf->format, 255, 0, 255));
    int w = surf->w, h = surf->h;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(_sdl_ren, surf);
    SDL_FreeSurface(surf);
    if (!tex) return nullptr;
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    return new BITMAP{tex, w, h};
}

static inline DATAFILE* load_datafile(const char* /*path*/) {
    DATAFILE* df = new DATAFILE[110]();
    for (int i = 0; i < 110; i++) {
        if (i == 89 || !_dat_names[i]) continue;
        df[i].dat = (void*)_load_sprite(_dat_names[i]);
    }
    // Load a monospace TTF font to replace the original bitmap font
    static const char* const font_paths[] = {
        "data/font.ttf",
        "/System/Library/Fonts/Menlo.ttc",
        "/Library/Fonts/Courier New.ttf",
        nullptr
    };
    FONT* fnt = nullptr;
    for (int i = 0; font_paths[i] && !fnt; i++)
        fnt = TTF_OpenFont(font_paths[i], 14);
    if (!fnt)
        fprintf(stderr, "Warning: no usable font found; text will be invisible\n");
    df[89].dat = (void*)fnt;
    font = fnt;   // also set the Allegro global 'font'
    return df;
}

static inline void unload_datafile(DATAFILE* df) {
    if (!df) return;
    for (int i = 0; i < 110; i++) {
        if (!df[i].dat) continue;
        if (i == 89) TTF_CloseFont((FONT*)df[i].dat);
        else         destroy_bitmap((BITMAP*)df[i].dat);
    }
    delete[] df;
}

// ─── Pack-file I/O (plain binary — no LZss in save/load files) ───────────

static inline PACKFILE* pack_fopen(const char* name, const char* mode) {
    FILE* f = fopen(name, mode[0] == 'r' ? "rb" : "wb");
    if (!f) fprintf(stderr, "pack_fopen: could not open '%s'\n", name);
    return f;
}
static inline int  pack_fclose(PACKFILE* f)       { return fclose(f); }
static inline int  pack_putc(int c, PACKFILE* f)  { return fputc(c, f); }
static inline int  pack_getc(PACKFILE* f)          { return fgetc(f); }

static inline void pack_iputl(long v, PACKFILE* f) {
    uint8_t b[4] = {
        (uint8_t)(v),
        (uint8_t)(v >> 8),
        (uint8_t)(v >> 16),
        (uint8_t)(v >> 24)
    };
    fwrite(b, 1, 4, f);
}

static inline long pack_igetl(PACKFILE* f) {
    uint8_t b[4] = {};
    fread(b, 1, 4, f);
    return (long)(b[0] | (b[1] << 8) | (b[2] << 16) | (b[3] << 24));
}

// ─── File utilities ───────────────────────────────────────────────────────

static inline int exists(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}
