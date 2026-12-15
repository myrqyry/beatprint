#pragma once
/* Caller-owned, source-scoped artwork palette. All colors are opaque
 * sRGB encoded 0xAABBGGRR (OBS color convention), not linear RGB.
 * No pixel buffers, filenames, identity or control authority. */
#include <stdint.h>
#include <stdbool.h>
enum synapse_artwork_color {
    SYNAPSE_ARTWORK_ACCENT, SYNAPSE_ARTWORK_SURFACE,
    SYNAPSE_ARTWORK_SECONDARY, SYNAPSE_ARTWORK_THEME_ACCENT,
    SYNAPSE_ARTWORK_HIGHLIGHT, SYNAPSE_ARTWORK_TEXT,
    SYNAPSE_ARTWORK_COLOR_COUNT
};
typedef struct synapse_artwork_palette_v1 {
    uint32_t version,size;
    uint64_t timestamp_ns;
    uint32_t colors[SYNAPSE_ARTWORK_COLOR_COUNT];
} synapse_artwork_palette_v1;
typedef bool (*synapse_artwork_palette_reader_v1)(const char *uuid,synapse_artwork_palette_v1 *,uint32_t size);
static inline bool synapse_artwork_palette_valid(const synapse_artwork_palette_v1 *p,uint64_t now){
    if(!p||p->version!=1||p->size!=sizeof(*p)||!p->timestamp_ns||
       now<p->timestamp_ns||now-p->timestamp_ns>=500000000ULL)return false;
    for(int i=0;i<SYNAPSE_ARTWORK_COLOR_COUNT;++i)
        if((p->colors[i]>>24)!=255)return false;
    return true;
}
#ifdef __cplusplus
static_assert(sizeof(synapse_artwork_palette_v1)==40);
#endif
