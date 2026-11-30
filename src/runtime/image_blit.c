#include "image_blit.h"
#include <string.h>

int probe_image_blit(ProbeImageBlit *s, uint32_t sub, uint32_t m, uint32_t p,
                    uint8_t *physical, size_t size, void (*prepare)(uint32_t,uint32_t,uint32_t,uint32_t),
                    void (*written)(uint32_t,uint32_t)) {
    if (sub != 2 && sub != 3) return 0;
    if (m == 0) {
        if (sub == 2) s->blit_object=p; else s->surface_object=p;
        return p==(sub==2?0x10u:0x11u);
    }
    if (sub == 3 && s->surface_object == 0x11) {
        switch (m) {
        case 0x300:s->format=p;return 1;
        case 0x304:s->pitches=p;return 1;
        case 0x308:s->source=p;return 1;
        case 0x30C:s->destination=p;return 1;
        default:return 0;
        }
    }
    if (sub != 2 || s->blit_object != 0x10) return 0;
    switch (m) {
    case 0x2FC:s->operation=p;return 1;
    case 0x300:s->input=p;return 1;
    case 0x304:s->output=p;return 1;
    case 0x308:break;
    default:return 0;
    }
    uint32_t width=p&65535, height=p>>16;
    if (!width || !height) return 1;
    if (s->surface_object!=0x11 || s->operation!=3) return -1;
    uint32_t bpp=s->format==1?1:s->format==4?2:
                 (s->format==0xA||s->format==0xB)?4:0;
    if (!bpp) return -1;
    uint32_t sp=s->pitches&65535, dp=s->pitches>>16;
    uint32_t sx=s->input&65535, sy=s->input>>16;
    uint32_t dx=s->output&65535, dy=s->output>>16;
    uint64_t bytes=(uint64_t)width*bpp;
    uint64_t src=(uint64_t)s->source+(uint64_t)sy*sp+(uint64_t)sx*bpp;
    uint64_t dst=(uint64_t)s->destination+(uint64_t)dy*dp+(uint64_t)dx*bpp;
    if ((uint64_t)(sx+width)*bpp>sp || (uint64_t)(dx+width)*bpp>dp ||
        src+(uint64_t)(height-1)*sp+bytes>size ||
        dst+(uint64_t)(height-1)*dp+bytes>size) return -1;
    /* Complete queued raster work/readbacks before the CPU image transfer.
     * The backend's finish also invalidates CPU-visible target snapshots. */
    uint64_t source_span=(uint64_t)(height-1)*sp+bytes;
    uint64_t destination_span=(uint64_t)(height-1)*dp+bytes;
    if(src>UINT32_MAX || dst>UINT32_MAX || source_span>UINT32_MAX || destination_span>UINT32_MAX) return -1;
    if (prepare) prepare((uint32_t)src,(uint32_t)source_span,(uint32_t)dst,(uint32_t)destination_span);
    for (uint32_t y=0;y<height;++y)
        memmove(physical+(size_t)dst+(size_t)y*dp,
                physical+(size_t)src+(size_t)y*sp,(size_t)bytes);
    if(written)written((uint32_t)dst,(uint32_t)destination_span);
    return 1;
}
