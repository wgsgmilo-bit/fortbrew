#ifndef FB_HERO_H
#define FB_HERO_H

#include "render.h"
#include <stdint.h>

#define HERO_STYLES 6
#define HERO_ITEM_GUN 0
#define HERO_ITEM_PICKAXE 1

typedef struct HeroStyle {
    const char *name;
    uint16_t skin, hair, shirt, pants, accent, pack, shoe, gear;
} HeroStyle;

extern const HeroStyle HERO_STYLE_TABLE[HERO_STYLES];

/*
 * One shared low-poly hero mesh, used for every character and every outfit.
 * Outfits only change the palette. This is original Fortbrew geometry.
 */
void hero_draw(const Camera *cam, float x, float z, float yaw, int style,
               float anim_phase, float anim_amount, float hop,
               int firing, int item, float scale);

#endif
