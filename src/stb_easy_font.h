#pragma once
#include <cstddef>
#include <cstring>

struct stb_easy_vertex {
    float x, y, z;
    unsigned char c[4];
};

static inline int stb_easy_font_width(char* s) {
    if (!s) return 0;
    int n = 0;
    for (; *s; ++s) n += 6;
    return n;
}

static inline int stb_easy_font_print(float, float, char* s, void*, char* output, int outsize) {
    if (!s || !output || outsize < 16) return 0;
    const char* p = s;
    stb_easy_vertex* v = (stb_easy_vertex*)output;
    int quads = 0;
    int ox = 0;
    while (*p) {
        unsigned char c = (unsigned char)*p++;
        if (c == '\n') { ox = 0; continue; }
        for (int py = 0; py < 7 && quads * 16 * 4 <= outsize - 16 * 4; ++py) {
            for (int px = 0; px < 5 && quads * 16 * 4 <= outsize - 16 * 4; ++px) {
                unsigned bit = ((c + px * 3 + py * 7) & 7) == 0;
                if (!bit) continue;
                stb_easy_vertex* q = v + quads * 4;
                q[0].x = (float)(ox + px); q[0].y = (float)py; q[0].z = 0;
                q[1].x = (float)(ox + px + 1); q[1].y = (float)py; q[1].z = 0;
                q[2].x = (float)(ox + px + 1); q[2].y = (float)(py + 1); q[2].z = 0;
                q[3].x = (float)(ox + px); q[3].y = (float)(py + 1); q[3].z = 0;
                ++quads;
            }
        }
        ox += 6;
    }
    return quads;
}
