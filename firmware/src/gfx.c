/* gfx.c - see gfx.h */
#include "gfx.h"
#include "fonts.h"

uint16_t gfx_fb[LCD_H][LCD_W];
static uint16_t lut[256];
static const font_t *const FONTS[] = { &font_small, &font_medium, &font_big };

void gfx_fill(int x, int y, int w, int h, uint16_t c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > LCD_W) w = LCD_W - x;
    if (y + h > LCD_H) h = LCD_H - y;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) gfx_fb[y + j][x + i] = c;
}

static uint16_t blend(uint16_t bg, uint16_t fg, int a, int max) {
    int br = bg >> 11, bg_ = (bg >> 5) & 63, bb = bg & 31;
    int fr = fg >> 11, fg_ = (fg >> 5) & 63, fb = fg & 31;
    return (uint16_t)(((br + (fr - br) * a / max) << 11) | ((bg_ + (fg_ - bg_) * a / max) << 5) | (bb + (fb - bb) * a / max));
}

/* Coverage of a corner pixel, on 4 x 4 points */
void gfx_round(int x, int y, int w, int h, int r, uint16_t c) {
    gfx_fill(x + r, y, w - 2 * r, h, c);
    gfx_fill(x, y + r, r, h - 2 * r, c);
    gfx_fill(x + w - r, y + r, r, h - 2 * r, c);
    for (int j = 0; j < r; j++) for (int i = 0; i < r; i++) {
        int n = 0;
        for (int s = 0; s < 16; s++) {
            int px = 8 * (r - i) - (2 * (s & 3) + 1), py = 8 * (r - j) - (2 * (s >> 2) + 1);
            if (px * px + py * py <= 64 * r * r) n++;
        }
        if (!n) continue;
        int xs[2] = { x + i, x + w - 1 - i }, ys[2] = { y + j, y + h - 1 - j };
        for (int k = 0; k < 4; k++) {
            int X = xs[k & 1], Y = ys[k >> 1];
            if (X >= 0 && X < LCD_W && Y >= 0 && Y < LCD_H) gfx_fb[Y][X] = blend(gfx_fb[Y][X], c, n, 16);
        }
    }
}

/* Decodes one UTF-8 character (up to Latin-1), -1 at the end */
static int next_char(const char **p) {
    const uint8_t *s = (const uint8_t *)*p;
    if (!*s) return -1;
    if (s[0] < 0x80) { (*p)++; return s[0]; }
    if ((s[0] & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) { *p += 2; return ((s[0] & 0x1F) << 6) | (s[1] & 0x3F); }
    do (*p)++; while ((**p & 0xC0) == 0x80);
    return '?';
}

static const glyph_t *find(const font_t *f, int cp) {
    int lo = 0, hi = f->n - 1;
    if (f->g[0].cp != ' ') lo = hi = -1;           /* "big" is not sorted: linear search */
    for (; lo >= 0 && lo <= hi;) {
        int m = (lo + hi) / 2;
        if (f->g[m].cp == cp) return &f->g[m];
        if (f->g[m].cp < cp) lo = m + 1; else hi = m - 1;
    }
    for (int i = 0; i < f->n; i++) if (f->g[i].cp == cp) return &f->g[i];
    return 0;
}

int gfx_text(int x, int y, font_id_t id, const char *s, uint16_t c) {
    const font_t *f = FONTS[id];
    int x0 = x, cp;
    while ((cp = next_char(&s)) >= 0) {
        const glyph_t *g = find(f, cp);
        if (!g && !(g = find(f, '?'))) continue;
        const uint8_t *b = f->bits + g->off;
        int stride = (g->w + 1) / 2;
        for (int r = 0; r < g->h; r++) for (int i = 0; i < g->w; i++) {
            int a = b[r * stride + i / 2];
            a = i & 1 ? a & 15 : a >> 4;
            int X = x + g->dx + i, Y = y + g->dy + r;
            if (a && X >= 0 && X < LCD_W && Y >= 0 && Y < LCD_H) gfx_fb[Y][X] = blend(gfx_fb[Y][X], c, a, 15);
        }
        x += g->adv;
    }
    return x - x0;
}

static void mask(int x, int y, int w, int h, const uint8_t *b, uint16_t c) {
    for (int r = 0; r < h; r++) for (int i = 0; i < w; i++) {
        int a = b[r * ((w + 1) / 2) + i / 2], X = x + i, Y = y + r;
        a = i & 1 ? a & 15 : a >> 4;
        if (a && X >= 0 && X < LCD_W && Y >= 0 && Y < LCD_H) gfx_fb[Y][X] = blend(gfx_fb[Y][X], c, a, 15);
    }
}

void gfx_icon(int x, int y, icon_t i, uint16_t c) {
    if (i < IC_COUNT) mask(x, y, ICON_SIZE, ICON_SIZE, &icon_bits[(int)i * ICON_SIZE * ICON_SIZE / 2], c);
}

void gfx_cell(int x, int y, uint8_t ch, uint16_t fg, uint16_t bg) {
    gfx_fill(x, y, MONO_W, MONO_H, bg);
    if (ch <= ' ' || (ch > 0x7E && ch < 0xA1)) return;
    int n = ch < 0x7F ? ch - 0x20 : ch - 0xA0 + 0x5F;
    mask(x, y, MONO_W, MONO_H, &mono_bits[n * MONO_W * MONO_H / 2], fg);
}

int gfx_width(font_id_t id, const char *s) {
    int w = 0, cp;
    while ((cp = next_char(&s)) >= 0) {
        const glyph_t *g = find(FONTS[id], cp);
        if (!g) g = find(FONTS[id], '?');
        if (g) w += g->adv;
    }
    return w;
}
int gfx_height(font_id_t id) { return FONTS[id]->height; }

void gfx_set_palette(int tint) {
    static const uint8_t T[4][3] = { {255, 255, 255}, {255, 130, 0}, {60, 255, 80}, {40, 220, 255} };
    const uint8_t *t = T[tint & 3];
    for (int v = 0; v < 256; v++)
        lut[v] = rgb565((uint8_t)(v * t[0] / 255), (uint8_t)(v * t[1] / 255), (uint8_t)(v * t[2] / 255));
}

void gfx_linux_image(const uint8_t *src, int x0, int y0, int w, int h) {
    if (w == CPU_FB_VISIBLE_W) {
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) gfx_fb[y0 + y][x0 + x] = lut[src[y * CPU_FB_W + x]];
        return;
    }
    /* Bilinear interpolation, positions in 1/256 pixel, pixel centers aligned */
    int sx = CPU_FB_VISIBLE_W * 256 / w, sy = CPU_FB_H * 256 / h;
    for (int y = 0; y < h; y++) {
        int fy = y * sy + sy / 2 - 128;
        if (fy < 0) fy = 0;
        if (fy > (CPU_FB_H - 1) * 256) fy = (CPU_FB_H - 1) * 256;
        int iy = fy >> 8, wy = fy & 255;
        const uint8_t *a = src + iy * CPU_FB_W, *b = iy < CPU_FB_H - 1 ? a + CPU_FB_W : a;
        uint16_t *d = &gfx_fb[y0 + y][x0];
        for (int x = 0; x < w; x++) {
            int fx = x * sx + sx / 2 - 128;
            if (fx < 0) fx = 0;
            if (fx > (CPU_FB_VISIBLE_W - 1) * 256) fx = (CPU_FB_VISIBLE_W - 1) * 256;
            int ix = fx >> 8, wx = fx & 255, nx = ix < CPU_FB_VISIBLE_W - 1 ? ix + 1 : ix;
            int t = a[ix] * (256 - wx) + a[nx] * wx, u = b[ix] * (256 - wx) + b[nx] * wx;
            d[x] = lut[(t * (256 - wy) + u * wy) >> 16];
        }
    }
}
