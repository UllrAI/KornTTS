#ifndef TTS_RHOTIC_H
#define TTS_RHOTIC_H
#include "text.h"

static int member(const uint_least32_t *chars, uint32_t c) {
    while (*chars)
        if (*chars++ == c) return 1;
    return 0;
}

static int rhotic(const Unit *u, int i, int n) {
    if (i + 1 >= n || (u[i + 1].han != 0x513f && u[i + 1].han != 0x5152)) return 0;
    if (i + 2 < n && member(U"童科子女孙孫时時歌戏戲媳郎茶", u[i + 2].han)) return 0;
    return member(U"哪这這那会會点點块塊边邊玩门門倍事味花朵字画畫样樣个個劲勁弯彎根圈头頭嘴面阵陣"
                  U"伴空心角声聲串片",
                  u[i].han);
}
#endif
