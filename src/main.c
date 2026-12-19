/*
 * Arrow Madness / Maze Madness - native Linux reimplementation
 *
 * Reverse-engineered from Maze Madness - Brain Puzzle 2.5.0
 * (com.arrow.madness.games.arrows.escape.puzzle.game).
 *
 * The original is a Unity IL2CPP game shipped for armeabi-v7a only. Its
 * levels are delivered as JSON from a private CDN, so this implementation
 * reproduces the observed rules and generates equivalent, solvable levels
 * procedurally instead of copying the original level files.
 *
 * Rules (observed from the original game):
 *   - A level contains many coloured neon "arrows": polylines on a square
 *     grid, each ending in an arrow head that points the way it can escape.
 *   - Tap an arrow to pull its whole line out of the board in that direction.
 *   - A line cannot escape while another line lies on top of it, or while
 *     another line sits somewhere in its escape route (the ray in front of
 *     the arrow head).
 *   - Remove every arrow to clear the level. Wrong taps cost a heart.
 */

#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "audio.h"

/* ------------------------------------------------------------------ */
/* Small deterministic PRNG so every level number is always the same.  */
/* ------------------------------------------------------------------ */
static unsigned int rng_state;
static void rng_seed(unsigned int s) { rng_state = s ? s : 1u; }
static unsigned int rng_next(void) {
    unsigned int x = rng_state;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    rng_state = x;
    return x;
}
static int rng_range(int n) { return (int)(rng_next() % (unsigned int)n); }

/* ------------------------------------------------------------------ */
/* Game data                                                           */
/* ------------------------------------------------------------------ */
#define MAX_PATHS 320
#define MAX_PTS 220
#define MAX_EXT 700
#define SELECT_PAGE 20
#define MAX_SELECT 999

typedef struct { int x, y; } Point;
typedef struct { float x, y; } FPoint;   /* rendering: keeps sub-cell positions */
typedef enum { D_UP = 0, D_RIGHT = 1, D_DOWN = 2, D_LEFT = 3 } Dir;

typedef struct {
    Point pts[MAX_PTS];
    int n;
    Dir dir;
    int color;
    int z;
    int state;          /* 0 active, 1 sliding out, 2 gone */
    float pull;         /* cells travelled so far while leaving */
    float anim_t;       /* 0..1 animation progress */
    float pull_speed;   /* animation progress per second */
    int steps_total;    /* cells until the whole line has left the board */
    float shake;
} Path;

typedef struct {
    int W, H;
    Path paths[MAX_PATHS];
    int np;
    int level;
    int tier;           /* 0 easy, 1 novice, 2 hard, 3 super hard */
    int hearts;
    int won;
    int lost;
} Level;

static Level level;
static int show_grid = 0;
static float zoom = 1.0f;
static int board_ox, board_oy, cell_size;
static float pan_x = 0, pan_y = 0, pan_target_x = 0, pan_target_y = 0;
/* per-frame occupancy: a grid cell can be drawn by at most one arrow */
static unsigned char drawn[120 * 180];
static int pan_candidate = 0, panning = 0, pan_ui_click = 0;
static int pan_start_x = 0, pan_start_y = 0;
static int level_hint_timer = 0;
static int render_super = 2;     /* adaptive: 2x when fast, 1x when slow */
static Uint32 frame_total = 0, frame_samples = 0;
static int unlocked = 1;    /* highest level the player may play */
/* TEMPORARY: set to 1 to restore sequential level locking. */
static const int lock_levels = 1;
static int paused = 0;
static int level_select_open = 0, select_page = 0;

static void save_progress(int lv);

static const SDL_Color palette[] = {
    { 0, 255, 225, 255},   /* cyan    */
    {255,  40, 190, 255},  /* magenta */
    {255, 220,   0, 255},  /* yellow  */
    {255, 110,   0, 255},  /* orange  */
    { 80, 255,  40, 255},  /* green   */
    { 40, 150, 255, 255},  /* blue    */
    {255,  70,  70, 255},  /* red     */
    {190,  90, 255, 255},  /* purple  */
    {255, 150, 200, 255},  /* pink    */
    {180, 255,   0, 255},  /* lime    */
};
#define NCOLORS ((int)(sizeof(palette)/sizeof(palette[0])))

/* ------------------------------------------------------------------ */
/* 5x7 bitmap font (the SDK has no SDL_ttf / font files).               */
/* ------------------------------------------------------------------ */
typedef struct { char ch; const char *rows[7]; } Glyph;
static const Glyph font_glyphs[] = {
 {'A',{"01110","10001","10001","11111","10001","10001","10001"}},
 {'B',{"11110","10001","10001","11110","10001","10001","11110"}},
 {'C',{"01111","10000","10000","10000","10000","10000","01111"}},
 {'D',{"11110","10001","10001","10001","10001","10001","11110"}},
 {'E',{"11111","10000","10000","11110","10000","10000","11111"}},
 {'F',{"11111","10000","10000","11110","10000","10000","10000"}},
 {'G',{"01111","10000","10000","10111","10001","10001","01111"}},
 {'H',{"10001","10001","10001","11111","10001","10001","10001"}},
 {'I',{"11111","00100","00100","00100","00100","00100","11111"}},
 {'J',{"00111","00010","00010","00010","00010","10010","01100"}},
 {'K',{"10001","10010","10100","11000","10100","10010","10001"}},
 {'L',{"10000","10000","10000","10000","10000","10000","11111"}},
 {'M',{"10001","11011","10101","10101","10001","10001","10001"}},
 {'N',{"10001","11001","10101","10011","10001","10001","10001"}},
 {'O',{"01110","10001","10001","10001","10001","10001","01110"}},
 {'P',{"11110","10001","10001","11110","10000","10000","10000"}},
 {'Q',{"01110","10001","10001","10001","10101","10010","01101"}},
 {'R',{"11110","10001","10001","11110","10100","10010","10001"}},
 {'S',{"01111","10000","10000","01110","00001","00001","11110"}},
 {'T',{"11111","00100","00100","00100","00100","00100","00100"}},
 {'U',{"10001","10001","10001","10001","10001","10001","01110"}},
 {'V',{"10001","10001","10001","10001","10001","01010","00100"}},
 {'W',{"10001","10001","10001","10101","10101","11011","10001"}},
 {'X',{"10001","10001","01010","00100","01010","10001","10001"}},
 {'Y',{"10001","10001","01010","00100","00100","00100","00100"}},
 {'Z',{"11111","00001","00010","00100","01000","10000","11111"}},
 {'0',{"01110","10001","10011","10101","11001","10001","01110"}},
 {'1',{"00100","01100","00100","00100","00100","00100","01110"}},
 {'2',{"01110","10001","00001","00010","00100","01000","11111"}},
 {'3',{"11110","00001","00001","01110","00001","00001","11110"}},
 {'4',{"00010","00110","01010","10010","11111","00010","00010"}},
 {'5',{"11111","10000","10000","11110","00001","00001","11110"}},
 {'6',{"01110","10000","10000","11110","10001","10001","01110"}},
 {'7',{"11111","00001","00010","00100","01000","01000","01000"}},
 {'8',{"01110","10001","10001","01110","10001","10001","01110"}},
 {'9',{"01110","10001","10001","01111","00001","00001","01110"}},
 {'.',{"00000","00000","00000","00000","00000","01100","01100"}},
 {':',{"00000","01100","01100","00000","01100","01100","00000"}},
 {'!',{"00100","00100","00100","00100","00100","00000","00100"}},
 {'-',{"00000","00000","00000","11111","00000","00000","00000"}},
 {'/',{"00001","00001","00010","00100","01000","10000","10000"}},
 {'<',{"00010","00100","01000","10000","01000","00100","00010"}},
 {'>',{"01000","00100","00010","00001","00010","00100","01000"}},
 {'#',{"01010","01010","11111","01010","11111","01010","01010"}},
 {'+',{"00000","00100","00100","11111","00100","00100","00000"}},
 {' ',{"00000","00000","00000","00000","00000","00000","00000"}},
};

static const Glyph *find_glyph(char c) {
    for (unsigned i = 0; i < sizeof(font_glyphs)/sizeof(font_glyphs[0]); i++)
        if (font_glyphs[i].ch == c) return &font_glyphs[i];
    return &font_glyphs[sizeof(font_glyphs)/sizeof(font_glyphs[0]) - 1]; /* space */
}

static void draw_text(SDL_Renderer *r, const char *s, int x, int y, int scale, SDL_Color col) {
    SDL_SetRenderDrawColor(r, col.r, col.g, col.b, col.a);
    int cx = x;
    for (const char *p = s; *p; p++) {
        const Glyph *g = find_glyph(*p);
        for (int row = 0; row < 7; row++)
            for (int b = 0; b < 5; b++)
                if (g->rows[row][b] == '1')
                    SDL_RenderFillRect(r, &(SDL_Rect){cx + b*scale, y + row*scale, scale, scale});
        cx += 6*scale;
    }
}
static int text_width(const char *s, int scale) { return (int)strlen(s) * 6 * scale; }

/* ------------------------------------------------------------------ */
/* Drawing helpers                                                     */
/* ------------------------------------------------------------------ */
static void fill_circle(SDL_Renderer *r, int cx, int cy, int rad) {
    if (rad < 1) return;
    for (int dy = -rad; dy <= rad; dy++) {
        int dx = (int)(sqrt((double)(rad*rad - dy*dy)) + 0.5);
        SDL_RenderDrawLine(r, cx - dx, cy + dy, cx + dx, cy + dy);
    }
}

static void thick_seg(SDL_Renderer *r, int x1, int y1, int x2, int y2, int w) {
    if (w < 1) w = 1;
    SDL_Rect rect;
    if (y1 == y2) {
        int a = x1 < x2 ? x1 : x2, b = x1 > x2 ? x1 : x2;
        rect = (SDL_Rect){a - w/2, y1 - w/2, b - a + w, w};
    } else {
        int a = y1 < y2 ? y1 : y2, b = y1 > y2 ? y1 : y2;
        rect = (SDL_Rect){x1 - w/2, a - w/2, w, b - a + w};
    }
    SDL_RenderFillRect(r, &rect);
}

/* filled triangle, used for the solid arrow head */
static void fill_tri(SDL_Renderer *r, int x1,int y1, int x2,int y2, int x3,int y3) {
    int xs[3] = {x1,x2,x3}, ys[3] = {y1,y2,y3};
    int ord[3] = {0,1,2};
    for (int i=0;i<3;i++) for (int j=i+1;j<3;j++)
        if (ys[ord[j]] < ys[ord[i]]) { int t=ord[i]; ord[i]=ord[j]; ord[j]=t; }
    int top=ord[0], mid=ord[1], bot=ord[2];
    if (ys[bot] <= ys[top]) return;
    for (int y = ys[top]; y <= ys[bot]; y++) {
        float ax, bx;
        if (y <= ys[mid]) {
            float t = (ys[mid]==ys[top]) ? 0.f : (float)(y-ys[top])/(ys[mid]-ys[top]);
            ax = xs[top] + t*(xs[mid]-xs[top]);
            float u = (float)(y-ys[top])/(ys[bot]-ys[top]);
            bx = xs[top] + u*(xs[bot]-xs[top]);
        } else {
            float t = (ys[bot]==ys[mid]) ? 0.f : (float)(y-ys[mid])/(ys[bot]-ys[mid]);
            ax = xs[mid] + t*(xs[bot]-xs[mid]);
            float u = (float)(y-ys[top])/(ys[bot]-ys[top]);
            bx = xs[top] + u*(xs[bot]-xs[top]);
        }
        int lo = (int)fminf(ax,bx), hi = (int)fmaxf(ax,bx);
        SDL_RenderDrawLine(r, lo, y, hi, y);
    }
}

/* ------------------------------------------------------------------ */
/* Level generation                                                    */
/* ------------------------------------------------------------------ */
static int path_contains(const Path *p, int x, int y) {
    for (int i = 0; i < p->n; i++)
        if (p->pts[i].x == x && p->pts[i].y == y) return 1;
    return 0;
}

/* A cell is free only if no line is using it. Lines neither overlap each
 * other nor themselves. */
static int cell_free(const Level *L, int x, int y) {
    for (int i = 0; i < L->np; i++)
        if (L->paths[i].state == 0 && path_contains(&L->paths[i], x, y)) return 0;
    return 1;
}

/* An arrow may never point into its own line: the ray in front of the head
 * must not touch any of that line's own cells. */
static int self_ray_clear(const Point *pts, int n, int W, int H, Point head, Dir d) {
    int x = head.x, y = head.y;
    int dx = (d==D_RIGHT) - (d==D_LEFT);
    int dy = (d==D_DOWN)  - (d==D_UP);
    for (;;) {
        x += dx; y += dy;
        if (x < 0 || x >= W || y < 0 || y >= H) return 1;
        for (int i = 0; i < n; i++)
            if (pts[i].x == x && pts[i].y == y) return 0;
    }
}

static int turn_count(const Point *pts, int n) {
    int turns = 0;
    for (int i=1;i<n-1;i++) {
        int ax=pts[i].x-pts[i-1].x, ay=pts[i].y-pts[i-1].y;
        int bx=pts[i+1].x-pts[i].x, by=pts[i+1].y-pts[i].y;
        if (ax!=bx || ay!=by) turns++;
    }
    return turns;
}

/* Consecutive points of a line must be orthogonally adjacent; a jump would be
 * drawn as one long bar crossing everything between the two points. */
static int path_adjacent(const Point *pts, int n) {
    for (int i=0;i<n-1;i++) {
        int dx = abs(pts[i+1].x - pts[i].x);
        int dy = abs(pts[i+1].y - pts[i].y);
        if (!((dx==1 && dy==0) || (dx==0 && dy==1))) return 0;
    }
    return 1;
}

/* Final safety net: guarantee that no two lines share a grid cell, even if a
 * future generation tweak were to introduce one. The later line is dropped. */
static void remove_overlaps(Level *L) {
    int drop[MAX_PATHS];
    for (int i=0;i<MAX_PATHS;i++) drop[i]=0;
    for (int i=0;i<L->np;i++) {
        if (!path_adjacent(L->paths[i].pts, L->paths[i].n)) drop[i]=1;
        for (int j=i+1;j<L->np;j++) {
            if (drop[i] || drop[j]) continue;
            int hit=0;
            for (int a=0;a<L->paths[i].n && !hit;a++)
                for (int b=0;b<L->paths[j].n;b++)
                    if (L->paths[i].pts[a].x==L->paths[j].pts[b].x &&
                        L->paths[i].pts[a].y==L->paths[j].pts[b].y) { hit=1; break; }
            if (hit) drop[j]=1;
        }
    }
    int w=0;
    for (int i=0;i<L->np;i++) {
        if (drop[i]) continue;
        if (w!=i) L->paths[w]=L->paths[i];
        w++;
    }
    L->np=w;
}

/* The escape route is the ray in front of the arrow head, to the edge. */
static int ray_clear(const Level *L, Point head, Dir d, int ignore_index) {
    int x = head.x, y = head.y;
    int dx = (d==D_RIGHT) - (d==D_LEFT);
    int dy = (d==D_DOWN)  - (d==D_UP);
    for (;;) {
        x += dx; y += dy;
        if (x < 0 || x >= L->W || y < 0 || y >= L->H) return 1;
        for (int i = 0; i < L->np; i++) {
            if (i == ignore_index) continue;
            /* a line that is still sliding out is an obstacle too */
            if (L->paths[i].state != 2 && path_contains(&L->paths[i], x, y)) return 0;
        }
    }
}

static Dir dir_from_delta(int dx, int dy) {
    if (dx > 0) return D_RIGHT;
    if (dx < 0) return D_LEFT;
    if (dy > 0) return D_DOWN;
    return D_UP;
}

static void gen_level(Level *L, int num) {
    /* A random mix of tiers that drifts towards the harder tiers as the
     * player reaches higher level numbers. */
    float base = (num > 1) ? (float)(num - 1) / 299.0f : 0.0f;
    if (base > 1.0f) base = 1.0f;
    float prog = base * (0.4f + 0.6f * base); /* accelerates late game */
    rng_seed((unsigned)(num * 2246822519u + 0x1234567u));
    float pick = (float)rng_next() / 4294967295.0f;
    float e = 0.42f * (1.0f - prog);
    float nv = e + 0.30f * (1.0f - prog) + 0.06f * prog;
    float hd = nv + 0.28f * (1.0f - prog) + 0.10f * prog;
    int tier = pick < e ? 0 : pick < nv ? 1 : pick < hd ? 2 : 3;

    int W = 8 + tier*2;        /* 8, 10, 12, 14 */
    int H = 11 + tier*3;       /* 11, 14, 17, 20 */
    int target = 4 + tier*2;   /* at least four arrows */
    int maxlen = 12 + tier*12; /* 12, 24, 36, 48 */
    /* boards grow, and more/longer winding arrows appear as levels advance */
    W += (int)(prog * 28.0f);  H += (int)(prog * 42.0f);
    target += (int)(prog * 210.0f);  maxlen += (int)(prog * 70.0f);

    /* Stepped expansions: roughly double the play area at 200, 500 and 750. */
    float board_mult = (num >= 750) ? 2.8f : (num >= 500) ? 2.0f
                     : (num >= 200) ? 1.4f : 1.0f;
    W = (int)(W * board_mult);
    H = (int)(H * board_mult);
    target = (int)(target * (0.6f + 0.4f * board_mult));
    if (W > 110) W = 110;
    if (H > 160) H = 160;
    int path_cap = (W*H > 4000) ? 220 : MAX_PATHS;
    if (target > path_cap) target = path_cap;   /* keep generation quick */
    if (target > MAX_PATHS) target = MAX_PATHS;
    if (maxlen > 160) maxlen = 160;
    if (target < 4) target = 4;

    /* short / medium / long / extra long, with tier-dependent weighting */
    static const int weights[4][4] = {
        {30,30,25,15}, {25,30,28,17}, {18,26,32,24}, {10,22,33,35}
    };
    static const int lolo[4] = {2, 6, 14, 28};
    static const int hihi[4] = {10, 24, 50, 110};

    L->W = W; L->H = H; L->level = num; L->tier = tier;
    L->hearts = 5;
    L->won = 0; L->lost = 0;

    int budget = W * H * 9 / 10;
    int retries = (W*H > 4000) ? 25 : (W*H > 2000) ? 100 : 300;
    int tries   = (W*H > 4000) ? 80 : (W*H > 2000) ? 160 : 300;
    for (int retry = 0; retry < retries; retry++) {
        memset(L->paths, 0, sizeof(L->paths));
        L->np = 0;
        int used = 0;
        rng_seed((unsigned)(num * 2654435761u + 0x9e3779b9u + retry * 7919u));

        for (int i = 0; i < target; i++) {
            int placed = 0;
            for (int attempt = 0; attempt < tries && !placed; attempt++) {
                int cr = rng_range(100), cat = 0, acc = 0;
                for (cat = 0; cat < 4; cat++) {
                    acc += weights[tier][cat];
                    if (cr < acc) break;
                }
                if (cat > 3) cat = 3;
                int hi = hihi[cat] + (cat==3 ? (int)(prog*80.0f)
                                    : cat==2 ? (int)(prog*40.0f)
                                    : cat==1 ? (int)(prog*12.0f) : 0);
                if (hi < lolo[cat]) hi = lolo[cat];
                int len = lolo[cat] + rng_range(hi - lolo[cat] + 1);
                if (i < 2 + tier && maxlen > 40)
                    len = 40 + rng_range(maxlen - 40 + 1);   /* early long lines */
                if (len > maxlen) len = maxlen;
                if (len < 3) len = 3;
                if (used + len > budget) len = budget - used;
                if (len < 2) break;

                Point pts[MAX_PTS];
                int n = 0;
                /* A few very long arrows go first, while the board is empty,
                 * so the board has a real mix of short and long lines. Then
                 * a third are started in the middle and reversed so their
                 * heads point inward from the centre. */
                int long_count = 2 + tier;
                int central_phase = (i >= long_count && i < long_count + target/3);
                int x, y;
                if (central_phase) {
                    x = W/4 + rng_range(W - 2*(W/4));
                    y = H/4 + rng_range(H - 2*(H/4));
                } else {
                    x = rng_range(W); y = rng_range(H);
                }
                /* often start beside an existing line so the arrows nest and
                 * weave into each other, as in the reference image */
                if (!central_phase && L->np > 0 && rng_range(100) < 65) {
                    const Path *near = &L->paths[rng_range(L->np)];
                    Point c = near->pts[rng_range(near->n)];
                    int around[4] = {0,1,2,3};
                    for (int k=3;k>0;k--) { int j=rng_range(k+1); int t=around[k]; around[k]=around[j]; around[j]=t; }
                    for (int k=0;k<4;k++) {
                        int nx=c.x, ny=c.y;
                        if (around[k]==0) ny--; else if (around[k]==1) nx++;
                        else if (around[k]==2) ny++; else nx--;
                        if (nx<0||nx>=W||ny<0||ny>=H) continue;
                        if (!cell_free(L,nx,ny)) continue;
                        x=nx; y=ny; break;
                    }
                }
                if (!cell_free(L, x, y)) continue;
                pts[n++] = (Point){x,y};

                int heading = -1;
                while (n < len && n < MAX_PTS) {
                    int dirs[4] = {0,1,2,3};
                    for (int k=3;k>0;k--) { int j=rng_range(k+1); int t=dirs[k]; dirs[k]=dirs[j]; dirs[j]=t; }
                    int chosen = -1;
                    for (int pass=0; pass<2 && chosen<0; pass++) {
                        for (int k=0;k<4;k++) {
                            int d = dirs[k];
                            if (pass==0 && heading>=0 && (d&1)==(heading&1)) continue;
                            chosen = d; break;
                        }
                    }
                    if (chosen < 0) break;

                    /* a straight run of varying length before the next turn:
                     * short, medium, long or extra long */
                    int rr = rng_range(100), run;
                    if (rr < 25) run = 1 + rng_range(2);        /* 1-2 cells */
                    else if (rr < 65) run = 3 + rng_range(4);   /* 3-6 */
                    else if (rr < 90) run = 7 + rng_range(6);   /* 7-12 */
                    else run = 13 + rng_range(8);               /* 13-20 */
                    if (run > len - n) run = len - n;
                    int dx = (chosen==1)-(chosen==3), dy = (chosen==2)-(chosen==0);
                    int moved = 0;
                    for (int step=0; step<run && n<MAX_PTS; step++) {
                        int nx=x+dx, ny=y+dy;
                        if (nx<0||nx>=W||ny<0||ny>=H) break;
                        if (!cell_free(L,nx,ny)) break;
                        int repeats=0;
                        for (int m=0;m<n;m++) if (pts[m].x==nx && pts[m].y==ny) {repeats=1;break;}
                        if (repeats) break;
                        x=nx; y=ny; pts[n++]=(Point){x,y}; moved++;
                    }
                    if (!moved) break;
                    heading = chosen;
                }
                if (n < 2) continue;
                /* Many walks are reversed so the head (and arrow) ends up in
                 * the middle of the board pointing inward instead of always
                 * heading for the nearest edge. */
                Point s0 = pts[0];
                int central = (s0.x > W/4 && s0.x < (3*W)/4 &&
                               s0.y > H/4 && s0.y < (3*H)/4);
                if (central_phase || rng_range(100) < (central ? 70 : 30)) {
                    for (int a=0, b=n-1; a<b; a++, b--) {
                        Point t = pts[a]; pts[a] = pts[b]; pts[b] = t;
                    }
                }
                /* Try both directions of the walk and keep the longest prefix
                 * whose head can escape. A head near an edge has a short exit
                 * route, so long winding lines survive far more often. */
                int accepted_n = 0;
                Dir accepted_d = D_UP;
                if (!central_phase) {
                    Point best[MAX_PTS];
                    for (int orient=0; orient<2; orient++) {
                        if (orient==1)
                            for (int a=0,b=n-1; a<b; a++,b--) { Point t=pts[a]; pts[a]=pts[b]; pts[b]=t; }
                        for (int plen=n; plen>=2; plen--) {
                            Point h=pts[plen-1], b=pts[plen-2];
                            Dir dd=dir_from_delta(h.x-b.x, h.y-b.y);
                            if (!self_ray_clear(pts,plen,W,H,h,dd)) continue;
                            if (!ray_clear(L,h,dd,-1)) continue;
                            int turns=turn_count(pts,plen);
                            int best_turns=accepted_n ? turn_count(best,accepted_n) : -1;
                            /* prefer a winding line; length breaks ties */
                            if (turns > best_turns || (turns==best_turns && plen>accepted_n)) {
                                accepted_n=plen; accepted_d=dd;
                                memcpy(best,pts,plen*sizeof(Point));
                            }
                            break;
                        }
                    }
                    if (accepted_n) memcpy(pts,best,accepted_n*sizeof(Point));
                }
                if (central_phase) {
                    /* Force a short arrow whose head is the central cell and
                     * points towards the far side of the board, so plenty of
                     * arrows aim inward instead of all heading for the edge. */
                    accepted_n = 0;
                    Point h = pts[n-1];
                    int dd[4];
                    dd[0] = (h.x > W/2) ? D_LEFT : D_RIGHT;
                    dd[1] = (h.y > H/2) ? D_UP : D_DOWN;
                    if (rng_range(2)) { int t=dd[0]; dd[0]=dd[1]; dd[1]=t; }
                    dd[2] = (dd[0]+2)%4;
                    dd[3] = (dd[1]+2)%4;
                    for (int k=0;k<4;k++) {
                        Dir dir = (Dir)dd[k];
                        if (!ray_clear(L, h, dir, -1)) continue;
                        int fx = (dir==D_RIGHT)-(dir==D_LEFT);
                        int fy = (dir==D_DOWN)-(dir==D_UP);
                        /* L-shaped tail gives the inward arrow a bend */
                        int a=2+rng_range(2), b=1+rng_range(2);
                        int px2=-fy, py2=fx;
                        int sx=h.x-fx*a-px2*b, sy=h.y-fy*a-py2*b;
                        Point cand[MAX_PTS];
                        int c=0, ok=1;
                        for (int t=0; t<=b && ok; t++) {
                            int qx=sx+px2*t, qy=sy+py2*t;
                            if (qx<0||qx>=W||qy<0||qy>=H||!cell_free(L,qx,qy)) { ok=0; break; }
                            cand[c++]=(Point){qx,qy};
                        }
                        for (int t=1; t<=a && ok; t++) {
                            int qx=sx+px2*b+fx*t, qy=sy+py2*b+fy*t;
                            if (qx<0||qx>=W||qy<0||qy>=H||!cell_free(L,qx,qy)) { ok=0; break; }
                            cand[c++]=(Point){qx,qy};
                        }
                        if (!ok || c<3) continue;
                        if (cand[c-1].x!=h.x || cand[c-1].y!=h.y) continue;
                        if (!path_adjacent(cand,c)) continue;
                        if (!self_ray_clear(cand,c,W,H,h,dir)) continue;
                        memcpy(pts, cand, c*sizeof(Point));
                        accepted_n=c; accepted_d=dir; break;
                    }
                }
                if (!accepted_n) continue;
                n = accepted_n;
                Dir d = accepted_d;
                if (!path_adjacent(pts, n)) continue;

                Path *p = &L->paths[L->np];
                memcpy(p->pts, pts, n * sizeof(Point));
                p->n = n; p->dir = d; p->color = (i + rng_range(3)) % NCOLORS;
                p->z = i; p->state = 0;
                p->pull = 0; p->anim_t = 0; p->pull_speed = 0; p->steps_total = 0;
                p->shake = 0;
                L->np++;
                used += n;
                placed = 1;
            }
            if (!placed) break;
        }

        /* Later levels: drop short arrows into any remaining gaps so more of
         * the board is actually covered. */
        if (prog > 0.2f) {
            int fillcap = (int)(prog * 240.0f), fillers = 0;
            for (int pass=0; pass<4; pass++)
            for (int cy=0; cy<H && fillers<fillcap && used<budget && L->np<path_cap; cy++) {
                for (int cx=0; cx<W && fillers<fillcap && used<budget && L->np<path_cap; cx++) {
                    if (!cell_free(L,cx,cy)) continue;
                    int ord[4] = {0,1,2,3};
                    for (int k=3;k>0;k--) { int j=rng_range(k+1); int t=ord[k]; ord[k]=ord[j]; ord[j]=t; }
                    for (int k=0;k<4;k++) {
                        int d = ord[k];
                        int fx = (d==1)-(d==3), fy = (d==2)-(d==0);
                        /* build an L-shaped tail so filler arrows have a bend
                         * instead of every one running straight at the edge */
                        Point h = (Point){cx,cy};
                        int a = 2 + rng_range(3), b = 1 + rng_range(2);
                        int px2=-fy, py2=fx;
                        int sx=h.x-fx*a-px2*b, sy=h.y-fy*a-py2*b;
                        Point cand[MAX_PTS];
                        int c = 0, ok = 1;
                        for (int t=0; t<=b && ok; t++) {
                            int qx=sx+px2*t, qy=sy+py2*t;
                            if (qx<0||qx>=W||qy<0||qy>=H||!cell_free(L,qx,qy)) { ok=0; break; }
                            cand[c++]=(Point){qx,qy};
                        }
                        for (int t=1; t<=a && ok; t++) {
                            int qx=sx+px2*b+fx*t, qy=sy+py2*b+fy*t;
                            if (qx<0||qx>=W||qy<0||qy>=H||!cell_free(L,qx,qy)) { ok=0; break; }
                            cand[c++]=(Point){qx,qy};
                        }
                        if (!ok || c<3) continue;
                        if (cand[c-1].x!=h.x || cand[c-1].y!=h.y) continue;
                        Dir dd = (Dir)d;
                        if (!path_adjacent(cand,c)) continue;
                        if (!self_ray_clear(cand,c,W,H,h,dd)) continue;
                        if (!ray_clear(L,h,dd,-1)) continue;
                        Path *p = &L->paths[L->np];
                        memcpy(p->pts, cand, c*sizeof(Point));
                        p->n=c; p->dir=dd; p->color=(L->np+rng_range(3))%NCOLORS;
                        p->z=L->np; p->state=0;
                        p->pull=0; p->anim_t=0; p->pull_speed=0; p->steps_total=0; p->shake=0;
                        L->np++; used+=c; fillers++;
                        break;
                    }
                }
            }
        }
        if (L->np >= 4) break; /* every level has at least four arrows */
    }
    remove_overlaps(L);
    level_hint_timer = (num <= 2) ? 1 : 0;
}

/* ------------------------------------------------------------------ */
/* Game rules                                                          */
/* ------------------------------------------------------------------ */
static int can_escape(const Level *L, int idx) {
    const Path *p = &L->paths[idx];
    Point head = p->pts[p->n-1];
    /* an arrow can never travel into its own line */
    if (!self_ray_clear(p->pts, p->n, L->W, L->H, head, p->dir)) return 0;
    /* lines never overlap, so the only other obstruction is another line
     * sitting in the corridor in front of the arrow head. */
    return ray_clear(L, head, p->dir, idx);
}

static void tap_path(Level *L, int idx) {
    if (L->won || L->lost || paused) return;
    Path *p = &L->paths[idx];
    if (p->state != 0) return;
    if (can_escape(L, idx)) {
        audio_play_click();
        Point h = p->pts[p->n-1];
        int edge = (p->dir==D_LEFT) ? h.x : (p->dir==D_RIGHT) ? L->W-1-h.x
                 : (p->dir==D_UP) ? h.y : L->H-1-h.y;
        p->steps_total = edge + p->n + 1;
        p->pull = 0;
        p->anim_t = 0;
        float duration = 0.9f + 0.07f * (float)p->steps_total;
        if (duration > 3.5f) duration = 3.5f;
        p->pull_speed = 6.0f / duration;   /* fast exits */
        p->state = 1;
    } else {
        audio_play_fail();
        p->shake = 0.35f;
        L->hearts--;
        if (L->hearts <= 0) { L->hearts = 0; L->lost = 1; }
    }
}

/* The line is a rope threaded through its own bends, with an infinite straight
 * extension in front of the arrow head. Pulling by s cells simply takes the
 * arc-length slice [s, s+n] of that extended path, so motion is continuous and
 * every bend follows the bend ahead of it. */
static int slide_polyline(const Path *p, float s, FPoint *out) {
    FPoint ext[MAX_EXT];
    int m = 0;
    for (int i = 0; i < p->n && m < MAX_EXT; i++) {
        ext[m].x = (float)p->pts[i].x;
        ext[m].y = (float)p->pts[i].y;
        m++;
    }
    int dx = (p->dir==D_RIGHT) - (p->dir==D_LEFT);
    int dy = (p->dir==D_DOWN)  - (p->dir==D_UP);
    Point h = p->pts[p->n-1];
    int extra = p->steps_total + 3;
    for (int j = 1; j <= extra && m < MAX_EXT; j++) {
        ext[m].x = (float)(h.x + dx*j);
        ext[m].y = (float)(h.y + dy*j);
        m++;
    }

    int a = (int)floorf(s);
    int b = (int)floorf(s + (float)p->n);
    float fa = s - (float)a, fb = (s + (float)p->n) - (float)b;
    if (a < 0) { a = 0; fa = 0; }
    if (b >= m) { b = m-1; fb = 0; }
    if (a >= m-1) { a = m-2; fa = 0; }
    if (b <= a) { b = a + 1; fb = 0; }

    int cnt = 0;
    out[cnt].x = ext[a].x + (ext[a+1].x - ext[a].x)*fa;
    out[cnt].y = ext[a].y + (ext[a+1].y - ext[a].y)*fa;
    cnt++;
    for (int i = a+1; i <= b && cnt < MAX_EXT-1; i++) out[cnt++] = ext[i];
    out[cnt].x = ext[b].x + (ext[b+1].x - ext[b].x)*fb;
    out[cnt].y = ext[b].y + (ext[b+1].y - ext[b].y)*fb;
    cnt++;
    return cnt;
}

static void update_game(Level *L, float dt) {
    int remaining = 0;
    for (int i = 0; i < L->np; i++) {
        Path *p = &L->paths[i];
        if (p->state == 1) {
            p->anim_t += dt * p->pull_speed;
            if (p->anim_t >= 1.0f) { p->anim_t = 1.0f; p->state = 2; }
            float t = p->anim_t;
            float smooth = t*t*(3.0f - 2.0f*t);   /* ease in and out */
            p->pull = smooth * (float)p->steps_total;
        } else if (p->state == 0) remaining++;
        if (p->shake > 0) { p->shake -= dt; if (p->shake < 0) p->shake = 0; }
    }
    if (remaining == 0 && !L->lost && !L->won) {
        L->won = 1;
        if (L->level + 1 > unlocked) {
            unlocked = L->level + 1;
            save_progress(unlocked);
        }
    }
    if (level_hint_timer) level_hint_timer = 0; /* hint is static on early levels */
}

/* ------------------------------------------------------------------ */
/* Rendering                                                           */
/* ------------------------------------------------------------------ */
static void draw_path(SDL_Renderer *r, const Path *p, float alpha, int idx) {
    (void)idx;
    int core = cell_size / 5;
    if (core < 2) core = 2;
    int shake_x = 0;
    if (p->shake > 0) shake_x = (int)(sin(p->shake * 90) * p->shake * 12);

    int dx = (p->dir==D_RIGHT) - (p->dir==D_LEFT);
    int dy = (p->dir==D_DOWN)  - (p->dir==D_UP);

    FPoint cells[MAX_EXT];
    int cnt;
    if (p->state == 1) {
        cnt = slide_polyline(p, p->pull, cells);
    } else {
        for (int i = 0; i < p->n; i++) {
            cells[i].x = (float)p->pts[i].x;
            cells[i].y = (float)p->pts[i].y;
        }
        cnt = p->n;
    }

    /* Claim grid cells in draw order; any cell already claimed this frame is
     * skipped, so no two arrows can ever be drawn on top of each other. */
    int blocked[MAX_EXT];
    for (int k=0;k<cnt;k++) {
        blocked[k]=0;
        int gx=(int)(cells[k].x+0.5f), gy=(int)(cells[k].y+0.5f);
        if (gx<0||gx>=level.W||gy<0||gy>=level.H) continue;
        int at = gy*level.W + gx;
        if (at < (int)sizeof(drawn) && drawn[at]) blocked[k]=1;
        else if (at < (int)sizeof(drawn)) drawn[at]=1;
    }

    SDL_Color c = palette[p->color];
    /* A single opaque stroke with a rounded cap on every vertex gives a crisp
     * tail; translucent overlapping layers were what caused the boxy halo. */
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255);
    for (int i = 0; i < cnt-1; i++) {
        if (blocked[i] || blocked[i+1]) continue;
        int x1 = (int)(board_ox + cells[i].x*cell_size + cell_size*0.5f + shake_x + 0.5f);
        int y1 = (int)(board_oy + cells[i].y*cell_size + cell_size*0.5f + 0.5f);
        int x2 = (int)(board_ox + cells[i+1].x*cell_size + cell_size*0.5f + shake_x + 0.5f);
        int y2 = (int)(board_oy + cells[i+1].y*cell_size + cell_size*0.5f + 0.5f);
        thick_seg(r, x1,y1,x2,y2,core);
    }
    for (int i = 0; i < cnt; i++) {
        if (blocked[i]) continue;
        int cx = (int)(board_ox + cells[i].x*cell_size + cell_size*0.5f + shake_x + 0.5f);
        int cy = (int)(board_oy + cells[i].y*cell_size + cell_size*0.5f + 0.5f);
        fill_circle(r, cx, cy, core/2);
    }

    /* Solid triangular head on the thin shaft, matching the reference arrow.
     * dx/dy come only from p->dir, and that is also the sole travel direction;
     * the line can never leave any other way. */
    if (blocked[cnt-1]) return;
    FPoint h = cells[cnt-1];
    float hx = board_ox + h.x*cell_size + cell_size*0.5f + shake_x;
    float hy = board_oy + h.y*cell_size + cell_size*0.5f;
    float px = -dy, py = dx;
    float tipx = hx + dx*cell_size*0.46f, tipy = hy + dy*cell_size*0.46f;
    float basx = hx - dx*cell_size*0.06f, basy = hy - dy*cell_size*0.06f;
    int x1=(int)(tipx+0.5f), y1=(int)(tipy+0.5f);
    int x2=(int)(basx+px*cell_size*0.30f+0.5f), y2=(int)(basy+py*cell_size*0.30f+0.5f);
    int x3=(int)(basx-px*cell_size*0.30f+0.5f), y3=(int)(basy-py*cell_size*0.30f+0.5f);
    fill_tri(r, x1,y1, x2,y2, x3,y3);
    (void)alpha;
}

static void draw_heart(SDL_Renderer *r, int cx, int cy, int s, int filled) {
    /* the classic implicit heart curve: (x^2+y^2-1)^3 - x^2*y^3 <= 0 */
    if (filled) SDL_SetRenderDrawColor(r, 255, 70, 100, 255);
    else        SDL_SetRenderDrawColor(r, 85, 85, 100, 255);
    float scale = 1.18f;
    for (int py = -s-2; py <= s+2; py++) {
        for (int px = -s-2; px <= s+2; px++) {
            float x = (float)px / (s*scale);
            float y = -(float)py / (s*scale);
            float q = x*x + y*y - 1.0f;
            if (q*q*q - x*x*y*y*y <= 0.0f)
                SDL_RenderFillRect(r, &(SDL_Rect){cx+px, cy+py, 1, 1});
        }
    }
    if (filled) {
        SDL_SetRenderDrawColor(r, 255, 255, 255, 110);
        SDL_RenderFillRect(r, &(SDL_Rect){cx-2, cy-s/2, 2, 2});
    }
}

/* HUD: pause, grid, restart, prev, next */
typedef struct { SDL_Rect rect; const char *label; } Button;
static Button hud_buttons[5];
static SDL_Rect grid_button_rect;
static Button pause_buttons[6];
static SDL_Rect music_slider_rect, sfx_slider_rect;
static int active_slider = 0;   /* 1 = music, 2 = sound effects */
static Button select_buttons[SELECT_PAGE + 3];
static char select_labels[SELECT_PAGE][16];

static void draw_button(SDL_Renderer *r, Button b, int enabled, int highlight) {
    SDL_SetRenderDrawColor(r,
        !enabled ? 48 : highlight ? 122 : 64,
        !enabled ? 50 : highlight ? 70  : 66,
        !enabled ? 62 : highlight ? 205 : 88, 255);
    SDL_RenderFillRect(r, &b.rect);
    draw_text(r, b.label,
              b.rect.x + (b.rect.w - text_width(b.label,3))/2,
              b.rect.y + 9, 3,
              (SDL_Color){!enabled ? 120 : 220, !enabled ? 122 : 225,
                          !enabled ? 135 : 240, 255});
}

static void reset_view(void) {
    pan_x = pan_y = pan_target_x = pan_target_y = 0.0f;
}
static void draw_slider(SDL_Renderer *r, const char *label, SDL_Rect rect, float vol) {
    draw_text(r, label, rect.x - 105, rect.y - 2, 2, (SDL_Color){200,210,230,255});
    SDL_SetRenderDrawColor(r, 70, 72, 95, 255);
    SDL_RenderFillRect(r, &rect);
    SDL_Rect fill = {rect.x, rect.y, (int)(rect.w*vol), rect.h};
    SDL_SetRenderDrawColor(r, 160, 80, 240, 255);
    SDL_RenderFillRect(r, &fill);
    SDL_Rect knob = {rect.x + (int)(rect.w*vol) - 3, rect.y - 4, 6, rect.h + 8};
    SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
    SDL_RenderFillRect(r, &knob);
}

static void restart_level(void) { paused = 0; reset_view(); gen_level(&level, level.level); }
static void prev_level(void) {
    if (level.level > 1) { paused = 0; reset_view(); gen_level(&level, level.level - 1); }
}
static void next_level(void) {
    if (!lock_levels || level.level < unlocked) {
        paused = 0; reset_view(); gen_level(&level, level.level + 1);
    }
}

static int ui_button_at(int mx, int my, int *hit) {
    int count = paused ? 5 : (level.won || level.lost) ? 1 : 0;
    for (int i=0;i<count;i++) {
        SDL_Rect b = paused ? pause_buttons[i].rect : hud_buttons[i].rect;
        if (mx>=b.x && mx<b.x+b.w && my>=b.y && my<b.y+b.h) { *hit=i; return 1; }
    }
    return 0;
}

static void activate_button(int hit) {
    if (paused) {
        if (hit==0) paused=0;
        else if (hit==1) restart_level();
        else if (hit==2) prev_level();
        else if (hit==3) next_level();
        else if (hit==4) {
            select_page = (level.level - 1) / SELECT_PAGE;
            level_select_open = 1;
        }
    } else if (level.won || level.lost) {
        if (hit==0) { if (level.won) next_level(); else restart_level(); }
    }
}

static void tap_at(int mx, int my) {
    if (level.won || level.lost || paused) return;
    int cx = (mx - board_ox) / cell_size;
    int cy = (my - board_oy) / cell_size;
    int best = -1;
    for (int i=0;i<level.np;i++) {
        Path *p = &level.paths[i];
        if (p->state != 0) continue;
        if (path_contains(p, cx, cy))
            if (best < 0 || p->z > level.paths[best].z) best = i;
    }
    if (best >= 0) tap_path(&level, best);
}

static void render(SDL_Renderer *r, SDL_Window *win) {
    int w, h;
    SDL_GetWindowSize(win, &w, &h);

    /* Draw at twice the window resolution, then downscale with linear
     * filtering. Positions are rounded at 2x, so the exiting lines move in
     * half-pixel output steps and edges look smooth instead of blocky. */
    const int SUPER = render_super;
    static SDL_Texture *scene = NULL;
    static int tw = 0, th = 0;
    if (!scene || tw != w*SUPER || th != h*SUPER) {
        if (scene) SDL_DestroyTexture(scene);
        scene = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA8888,
                                  SDL_TEXTUREACCESS_TARGET, w*SUPER, h*SUPER);
        if (scene) SDL_SetTextureScaleMode(scene, SDL_ScaleModeLinear);
        tw = w*SUPER; th = h*SUPER;
    }
    if (scene) {
        SDL_SetRenderTarget(r, scene);
        SDL_RenderSetScale(r, (float)SUPER, (float)SUPER);
    }

    SDL_SetRenderDrawColor(r, 14, 16, 34, 255);
    SDL_RenderClear(r);

    /* board geometry, refreshed when window/zoom changes */
    int topbar = 86;
    int avail_w = w - 40, avail_h = h - topbar - 60;
    cell_size = (int)floorf(fminf((float)avail_w / level.W, (float)avail_h / level.H) * zoom);
    if (cell_size < 4) cell_size = 4;
    board_ox = (int)((w - cell_size*level.W)/2 + pan_x + 0.5f);
    board_oy = (int)(topbar + (avail_h - cell_size*level.H)/2 + pan_y + 0.5f);

    /* faint dot grid, as in the original; the # button adds full lines */
    SDL_SetRenderDrawColor(r, 55, 60, 95, 110);
    for (int y=0;y<level.H;y++)
        for (int x=0;x<level.W;x++)
            SDL_RenderFillRect(r, &(SDL_Rect){board_ox+x*cell_size+cell_size/2-1,
                                              board_oy+y*cell_size+cell_size/2-1, 2, 2});
    if (show_grid) {
        SDL_SetRenderDrawColor(r, 50, 55, 85, 90);
        for (int x=0;x<=level.W;x++)
            SDL_RenderDrawLine(r, board_ox+x*cell_size, board_oy,
                               board_ox+x*cell_size, board_oy+level.H*cell_size);
        for (int y=0;y<=level.H;y++)
            SDL_RenderDrawLine(r, board_ox, board_oy+y*cell_size,
                               board_ox+level.W*cell_size, board_oy+y*cell_size);
    }

    memset(drawn, 0, sizeof(drawn));
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < level.np; i++) {
            int sliding = level.paths[i].state == 1;
            if ((pass == 0) == sliding) continue;
            if (level.paths[i].state == 2) continue;
            draw_path(r, &level.paths[i], 1.0f, i);
        }

    /* top bar */
    SDL_SetRenderDrawColor(r, 34, 35, 47, 255);
    SDL_RenderFillRect(r, &(SDL_Rect){0,0,w,56});

    char buf[64];
    snprintf(buf, sizeof(buf), "LV.%d", level.level);
    draw_text(r, buf, 16, 18, 3, (SDL_Color){170,175,195,255});

    int nh = level.hearts, spacing = 36;
    for (int i=0;i<nh;i++)
        draw_heart(r, w/2 - (nh-1)*spacing/2 + i*spacing, 30, 10, i < level.hearts);

    /* small grid toggle on the right */
    grid_button_rect = (SDL_Rect){w-46, 14, 34, 30};
    SDL_SetRenderDrawColor(r, show_grid ? 122 : 64, show_grid ? 70 : 66,
                           show_grid ? 205 : 88, 255);
    SDL_RenderFillRect(r, &grid_button_rect);
    draw_text(r, "#", grid_button_rect.x + (34 - text_width("#",2))/2,
              grid_button_rect.y + 9, 2, (SDL_Color){220,225,240,255});

    /* hints / overlays */
    if (level_hint_timer && !level.won && !level.lost && !paused) {
        const char *s = "TAP AN ARROW TO ESCAPE";
        draw_text(r, s, (w-text_width(s,3))/2, h-46, 3, (SDL_Color){235,150,255,255});
    }

    if (level_select_open) {
        SDL_SetRenderDrawColor(r, 0, 0, 0, 215);
        SDL_RenderFillRect(r, &(SDL_Rect){0,0,w,h});
        int pw=620, ph=470, px=(w-pw)/2, py=(h-ph)/2;
        SDL_SetRenderDrawColor(r, 24, 26, 48, 255);
        SDL_RenderFillRect(r, &(SDL_Rect){px,py,pw,ph});
        SDL_SetRenderDrawColor(r, 235, 90, 255, 255);
        SDL_RenderFillRect(r, &(SDL_Rect){px,py,pw,6});
        draw_text(r, "SELECT LEVEL", px+(pw-text_width("SELECT LEVEL",4))/2, py+32, 4,
                  (SDL_Color){255,255,255,255});
        char pg[32];
        int maxpage = (MAX_SELECT + SELECT_PAGE - 1) / SELECT_PAGE;
        snprintf(pg, sizeof(pg), "PAGE %d/%d", select_page+1, maxpage);
        draw_text(r, pg, px+(pw-text_width(pg,2))/2, py+70, 2,
                  (SDL_Color){180,190,215,255});
        int cols=5, bw=100, bh=52, gap=12;
        int gx = px + (pw - (cols*bw + (cols-1)*gap))/2;
        int gy = py + 108;
        for (int i=0;i<SELECT_PAGE;i++) {
            int lv = select_page*SELECT_PAGE + i + 1;
            SDL_Rect rect = {gx + (i%cols)*(bw+gap), gy + (i/cols)*(bh+gap), bw, bh};
            if (lv > MAX_SELECT) {
                SDL_SetRenderDrawColor(r, 40,42,55,255);
                SDL_RenderFillRect(r, &rect);
                continue;
            }
            snprintf(select_labels[i], sizeof(select_labels[i]), "%d", lv);
            select_buttons[i] = (Button){rect, select_labels[i]};
            int en = !lock_levels || lv <= unlocked;
            draw_button(r, select_buttons[i], en, lv == level.level);
        }
        select_buttons[20] = (Button){{px+35,  py+ph-66, 165, 46}, "<PAGE"};
        select_buttons[21] = (Button){{px+227, py+ph-66, 165, 46}, "PAGE>"};
        select_buttons[22] = (Button){{px+419, py+ph-66, 165, 46}, "BACK"};
        draw_button(r, select_buttons[20], select_page>0, 0);
        draw_button(r, select_buttons[21], select_page<maxpage-1, 0);
        draw_button(r, select_buttons[22], 1, 0);
    } else if (paused) {
        SDL_SetRenderDrawColor(r, 0, 0, 0, 200);
        SDL_RenderFillRect(r, &(SDL_Rect){0,0,w,h});
        int pw=480, ph=530, px=(w-pw)/2, py=(h-ph)/2;
        SDL_SetRenderDrawColor(r, 24, 26, 48, 255);
        SDL_RenderFillRect(r, &(SDL_Rect){px,py,pw,ph});
        SDL_SetRenderDrawColor(r, 235, 90, 255, 255);
        SDL_RenderFillRect(r, &(SDL_Rect){px,py,pw,6});
        draw_text(r, "PAUSED", px+(pw-text_width("PAUSED",5))/2, py+42, 5,
                  (SDL_Color){255,255,255,255});
        char info[64];
        snprintf(info, sizeof(info), "LV.%d", level.level);
        draw_text(r, info, px+(pw-text_width(info,2))/2, py+110, 2,
                  (SDL_Color){180,190,215,255});
        pause_buttons[0]=(Button){{px+35, py+170, 195, 50}, "RESUME"};
        pause_buttons[1]=(Button){{px+250,py+170, 195, 50}, "RESTART"};
        pause_buttons[2]=(Button){{px+35, py+238, 195, 50}, "PREV"};
        pause_buttons[3]=(Button){{px+250,py+238, 195, 50}, "NEXT"};
        draw_button(r, pause_buttons[0], 1, 0);
        draw_button(r, pause_buttons[1], 1, 0);
        draw_button(r, pause_buttons[2], level.level>1, 0);
        draw_button(r, pause_buttons[3], !lock_levels || level.level<unlocked, 0);
        pause_buttons[4] = (Button){{px+35, py+300, 410, 50}, "LEVEL SELECT"};
        draw_button(r, pause_buttons[4], 1, 0);
        music_slider_rect = (SDL_Rect){px+150, py+372, 250, 14};
        sfx_slider_rect   = (SDL_Rect){px+150, py+430, 250, 14};
        draw_slider(r, "MUSIC", music_slider_rect, audio_get_music_volume());
        draw_slider(r, "SOUND", sfx_slider_rect, audio_get_sfx_volume());
    } else if (level.won || level.lost) {
        SDL_SetRenderDrawColor(r, 0, 0, 0, 190);
        SDL_RenderFillRect(r, &(SDL_Rect){0,0,w,h});
        int pw = 480, ph = 300;
        int px = (w-pw)/2, py = (h-ph)/2;
        SDL_SetRenderDrawColor(r, 24, 26, 48, 255);
        SDL_RenderFillRect(r, &(SDL_Rect){px,py,pw,ph});
        SDL_SetRenderDrawColor(r, level.won ? 0 : 255, level.won ? 230 : 70, level.won ? 200 : 90, 255);
        SDL_RenderFillRect(r, &(SDL_Rect){px,py,pw,6});

        const char *title = level.won ? "LEVEL CLEAR!" : "OUT OF HEARTS";
        draw_text(r, title, px + (pw-text_width(title,5))/2, py+50, 5,
                  (SDL_Color){255,255,255,255});
        const char *sub = level.won ? "NICE THINKING" : "TRY AGAIN";
        draw_text(r, sub, px + (pw-text_width(sub,2))/2, py+125, 2,
                  (SDL_Color){180,190,215,255});

        SDL_Rect btn = {px+pw/2-110, py+185, 220, 56};
        SDL_SetRenderDrawColor(r, 120, 60, 220, 255);
        SDL_RenderFillRect(r, &btn);
        const char *act = level.won ? "NEXT" : "RETRY";
        draw_text(r, act, btn.x + (220-text_width(act,4))/2, btn.y+16, 4,
                  (SDL_Color){255,255,255,255});
        hud_buttons[0] = (Button){btn, act}; /* reuse slot 0 as the overlay button */
    }

    if (scene) {
        SDL_RenderSetScale(r, 1.0f, 1.0f);
        SDL_SetRenderTarget(r, NULL);
        SDL_RenderCopy(r, scene, NULL, NULL);
    }
    SDL_RenderPresent(r);
}

/* ------------------------------------------------------------------ */
/* Progress persistence                                                */
/* ------------------------------------------------------------------ */
static int load_progress(void) {
    char *path = SDL_GetPrefPath("io.github.DoYouKnowMyNamePlz", "OpenArrowPuzzle");
    if (!path) return 1;
    char full[512];
    snprintf(full, sizeof(full), "%sprogress.txt", path);
    FILE *f = fopen(full, "r");
    int lv = 1;
    if (f) { if (fscanf(f, "%d", &lv) != 1 || lv < 1) lv = 1; fclose(f); }
    SDL_free(path);
    unlocked = lv;
    return lv;
}
static void save_progress(int lv) {
    char *path = SDL_GetPrefPath("io.github.DoYouKnowMyNamePlz", "OpenArrowPuzzle");
    if (!path) return;
    char full[512];
    snprintf(full, sizeof(full), "%sprogress.txt", path);
    FILE *f = fopen(full, "w");
    if (f) { fprintf(f, "%d\n", lv); fclose(f); }
    SDL_free(path);
}

/* ------------------------------------------------------------------ */
/* Main                                                                */
/* ------------------------------------------------------------------ */
int main(int argc, char **argv) {
    (void)argc; (void)argv;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window *win = SDL_CreateWindow("Open Arrow Puzzle",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 800, 1000,
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (!win) { fprintf(stderr, "Window failed: %s\n", SDL_GetError()); return 1; }
    SDL_Renderer *r = SDL_CreateRenderer(win, -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC | SDL_RENDERER_TARGETTEXTURE);
    if (!r) { fprintf(stderr, "Renderer failed: %s\n", SDL_GetError()); return 1; }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    audio_init();
    if (getenv("OAUDIO_DEBUG")) audio_debug();

    int current = load_progress();
    gen_level(&level, current);

    int running = 1;
    Uint32 prev = SDL_GetTicks();
    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) running = 0;
            else if (ev.type == SDL_KEYDOWN) {
                SDL_Keycode k = ev.key.keysym.sym;
                int maxpage = (MAX_SELECT + SELECT_PAGE - 1) / SELECT_PAGE;
                if (level_select_open) {
                    if (k==SDLK_ESCAPE || k==SDLK_RETURN || k==SDLK_SPACE) level_select_open=0;
                    else if (k==SDLK_LEFT && select_page>0) select_page--;
                    else if (k==SDLK_RIGHT && select_page<maxpage-1) select_page++;
                }
                else if (k == SDLK_q) running = 0;
                else if (k == SDLK_ESCAPE || k == SDLK_p) paused = !paused;
                else if (paused) {
                    if (k == SDLK_RETURN || k == SDLK_SPACE) paused = 0;
                    else if (k == SDLK_r) restart_level();
                    else if (k == SDLK_LEFT) prev_level();
                    else if (k == SDLK_RIGHT) next_level();
                } else if (level.won || level.lost) {
                    if (k == SDLK_RETURN || k == SDLK_SPACE) {
                        if (level.won) next_level(); else restart_level();
                    } else if (k == SDLK_r) restart_level();
                    else if (k == SDLK_LEFT) prev_level();
                    else if (k == SDLK_RIGHT && level.won) next_level();
                } else {
                    if (k == SDLK_r) restart_level();
                    else if (k == SDLK_g) show_grid = !show_grid;
                    else if (k == SDLK_LEFT) prev_level();
                    else if (k == SDLK_RIGHT) next_level();
                    else if (k == SDLK_PLUS || k == SDLK_EQUALS) { zoom += 0.1f; if (zoom>2.5f) zoom=2.5f; }
                    else if (k == SDLK_MINUS) { zoom -= 0.1f; if (zoom<0.6f) zoom=0.6f; }
                }
            } else if (ev.type == SDL_MOUSEWHEEL && !paused) {
                zoom += ev.wheel.y > 0 ? 0.1f : -0.1f;
                if (zoom > 2.5f) zoom = 2.5f;
                if (zoom < 0.6f) zoom = 0.6f;
            } else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
                int mx = ev.button.x, my = ev.button.y;
                int hit = -1;
                if (level_select_open) {
                    int maxpage = (MAX_SELECT + SELECT_PAGE - 1) / SELECT_PAGE;
                    for (int i=0;i<SELECT_PAGE+3;i++) {
                        SDL_Rect b = select_buttons[i].rect;
                        if (mx>=b.x && mx<b.x+b.w && my>=b.y && my<b.y+b.h) { hit=i; break; }
                    }
                    if (hit >= 0 && hit < SELECT_PAGE) {
                        int lv = select_page*SELECT_PAGE + hit + 1;
                        if (lv <= MAX_SELECT && (!lock_levels || lv <= unlocked)) {
                            paused = 0; level_select_open = 0; reset_view();
                            gen_level(&level, lv);
                        }
                    } else if (hit == 20 && select_page > 0) select_page--;
                    else if (hit == 21 && select_page < maxpage-1) select_page++;
                    else if (hit == 22) level_select_open = 0;
                    pan_candidate = 0; pan_ui_click = 1;
                } else if (paused || level.won || level.lost) {
                    int on_slider = 0;
                    if (paused) {
                        SDL_Rect *sr = NULL;
                        if (mx>=music_slider_rect.x && mx<music_slider_rect.x+music_slider_rect.w &&
                            my>=music_slider_rect.y-6 && my<music_slider_rect.y+music_slider_rect.h+6) {
                            sr = &music_slider_rect; active_slider = 1;
                        } else if (mx>=sfx_slider_rect.x && mx<sfx_slider_rect.x+sfx_slider_rect.w &&
                                   my>=sfx_slider_rect.y-6 && my<sfx_slider_rect.y+sfx_slider_rect.h+6) {
                            sr = &sfx_slider_rect; active_slider = 2;
                        }
                        if (sr) {
                            float v = (float)(mx - sr->x) / (float)sr->w;
                            if (v<0) v=0;
                            if (v>1) v=1;
                            if (active_slider==1) audio_set_music_volume(v);
                            else audio_set_sfx_volume(v);
                            on_slider = 1;
                        }
                    }
                    if (!on_slider && ui_button_at(mx, my, &hit)) activate_button(hit);
                    pan_candidate = 0; pan_ui_click = 1;
                } else {
                    SDL_Rect gb = grid_button_rect;
                    if (mx>=gb.x && mx<gb.x+gb.w && my>=gb.y && my<gb.y+gb.h) {
                        show_grid = !show_grid;
                        pan_candidate = 0; pan_ui_click = 1;
                    } else {
                        pan_candidate = 1; panning = 0; pan_ui_click = 0;
                        pan_start_x = mx; pan_start_y = my;
                    }
                }
            } else if (ev.type == SDL_MOUSEMOTION && active_slider &&
                       (ev.motion.state & SDL_BUTTON_LMASK)) {
                SDL_Rect *sr = active_slider==1 ? &music_slider_rect : &sfx_slider_rect;
                float v = (float)(ev.motion.x - sr->x) / (float)sr->w;
                if (v<0) v=0;
                if (v>1) v=1;
                if (active_slider==1) audio_set_music_volume(v);
                else audio_set_sfx_volume(v);
            } else if (ev.type == SDL_MOUSEMOTION && pan_candidate &&
                       (ev.motion.state & SDL_BUTTON_LMASK)) {
                int dx = ev.motion.x - pan_start_x;
                int dy = ev.motion.y - pan_start_y;
                if (dx*dx + dy*dy > 36) panning = 1;
                if (panning) {
                    float bw = (float)(cell_size * level.W), bh = (float)(cell_size * level.H);
                    pan_target_x += (float)ev.motion.xrel;
                    pan_target_y += (float)ev.motion.yrel;
                    if (pan_target_x < -bw) pan_target_x = -bw;
                    if (pan_target_x > bw) pan_target_x = bw;
                    if (pan_target_y < -bh) pan_target_y = -bh;
                    if (pan_target_y > bh) pan_target_y = bh;
                }
            } else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT) {
                if (pan_candidate && !panning && !pan_ui_click)
                    tap_at(ev.button.x, ev.button.y);
                pan_candidate = 0; panning = 0; pan_ui_click = 0; active_slider = 0;
            }
        }
        Uint32 now = SDL_GetTicks();
        float dt = (now - prev) / 1000.0f;
        prev = now;
        if (dt > 0.1f) dt = 0.1f;
        if (!paused) update_game(&level, dt);
        /* ease the board towards the drag target so panning glides even when
         * mouse events arrive irregularly */
        float pk = 1.0f - expf(-dt * 20.0f);
        pan_x += (pan_target_x - pan_x) * pk;
        pan_y += (pan_target_y - pan_y) * pk;
        render(r, win);

        /* Keep the animation fluid: drop to 1x supersampling if frames get
         * expensive, raise it back when there is headroom. */
        frame_total += (SDL_GetTicks() - now);
        frame_samples++;
        if (frame_samples >= 60) {
            int avg = (int)(frame_total / frame_samples);
            if (avg > 20 && render_super > 1) render_super--;
            else if (avg < 9 && render_super < 2) render_super++;
            frame_total = 0; frame_samples = 0;
        }
    }

    audio_shutdown();
    SDL_DestroyRenderer(r);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
