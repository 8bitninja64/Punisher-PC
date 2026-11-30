/* Exhaust/reclaim the actual allocator with a synthetic image occupying the
 * title's observed physical interval. No guest code or assets are loaded.
 * The independent page oracle checks ownership, not allocation order. */
#include "kernel.h"
#include "xbox_memory_layout.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef void (*recomp_func_t)(void);
recomp_func_t recomp_lookup(uint32_t va){(void)va;return NULL;}
recomp_func_t recomp_lookup_manual(uint32_t va){(void)va;return NULL;}
static unsigned checks,failures;
#define CHECK(x) do{++checks;if(!(x)){if(++failures<=16)printf("FAIL %d: %s\n",__LINE__,#x);}}while(0)
enum { PAGE=4096, PAGES=16384, USABLE=16352 };
static unsigned char initial[PAGES],owned[PAGES];
static uint32_t blocks[PAGES];
static int allowed(unsigned p){return p>0&&p<USABLE&&!(p>=0x10&&p<0xDD9);}
static unsigned char *bytes(uint32_t va){return (unsigned char *)((uintptr_t)va+xbox_GetMemoryOffset());}
static void take(uint32_t va){
 unsigned p=(va-XBOX_CONTIG_BASE)/PAGE;
 CHECK(va>=XBOX_CONTIG_BASE&&!(va&(PAGE-1))&&p<PAGES);
 if(p>=PAGES){++failures;return;}
 CHECK(allowed(p)&&!initial[p]&&!owned[p]);owned[p]=1;
 CHECK(xbox_ContiguousBlockSize(va)==PAGE);
 CHECK(xbox_ContiguousBlockSize(va+PAGE-1)==1);
 for(unsigned i=0;i<PAGE;++i)if(bytes(va)[i]){CHECK(0);break;}
 memset(bytes(va),0xA7,PAGE);
}
int main(int argc,char **argv){
 if(argc!=2&&(argc!=3||strcmp(argv[2],"--no-reclaim")))return 2;
 /* Negative control must fail this same oracle; production code is unchanged. */
 _putenv_s("RECOMP_HEAP_RECLAIM",argc==3?"":"1");_putenv_s("RECOMP_CONTIG_AVOID_IMAGE","2");
 FILE *f=fopen(argv[1],"rb");if(!f)return 2;
 fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);
 if(n<=0||n>1048576){fclose(f);return 2;}
 void *data=malloc(n);if(!data||fread(data,1,n,f)!=(size_t)n)return 2;
 fclose(f);int ok=xbox_MemoryLayoutInit(data,n);free(data);if(!ok)return 2;
 /* Only synthetic loader metadata changes; no original image is modified. */
 g_xbox_image_lo=0x10000;g_xbox_image_hi=0xDD8608;
 const volatile uint8_t *map=xbox_ContiguousPageMap();
 unsigned expected=0;uint32_t baseline=xbox_ContiguousInUseBytes();
 for(unsigned p=0;p<PAGES;++p){initial[p]=map[p];if(allowed(p)&&!initial[p])++expected;}
 unsigned first_count=0;
 for(unsigned cycle=0;cycle<3;++cycle){
  unsigned count=0;uint32_t va;
  /* General requests preserve 15..16 MiB; constrained requests may use it. */
  while((va=xbox_ContiguousAlloc(PAGE,PAGE))!=0){if(count>=PAGES)return 3;take(va);blocks[count++]=va;}
  while((va=xbox_ContiguousAllocEx(PAGE,PAGE,0,0xFFFFFF))!=0){if(count>=PAGES)return 3;take(va);blocks[count++]=va;}
  CHECK(count==expected);CHECK(xbox_ContiguousInUseBytes()==baseline+count*PAGE);
  if(!cycle)first_count=count;else CHECK(count==first_count);
  for(unsigned p=0;p<PAGES;++p)CHECK(map[p]==(owned[p]?1:initial[p]));
  /* Refusals must leave every live page's data and ownership unchanged. */
  CHECK(!xbox_ContiguousAllocEx(PAGE,PAGE,0x10000,0x10FFF));
  CHECK(!xbox_ContiguousAllocEx(PAGE,PAGE,USABLE*PAGE,0xFFFFFFFF));
  CHECK(!xbox_ContiguousAllocEx(0xFFFFFFFF,0x80000000,0,0xFFFFFFFF));
  for(unsigned i=0;i<count;++i){CHECK(bytes(blocks[i])[0]==0xA7&&bytes(blocks[i])[PAGE-1]==0xA7);}
  /* Free nonadjacent physical pages: total free space cannot satisfy 8 KiB. */
  unsigned freed=0;
  for(unsigned i=0;i<count;++i)if(((blocks[i]-XBOX_CONTIG_BASE)/PAGE)%2==0){CHECK(xbox_ContiguousFree(blocks[i]));owned[(blocks[i]-XBOX_CONTIG_BASE)/PAGE]=0;++freed;}
  CHECK(!xbox_ContiguousAllocEx(2*PAGE,PAGE,0,0xFFFFFFFF));
  CHECK(xbox_ContiguousInUseBytes()==baseline+(count-freed)*PAGE);
  for(unsigned i=0;i<count;++i)if(((blocks[i]-XBOX_CONTIG_BASE)/PAGE)%2){CHECK(bytes(blocks[i])[0]==0xA7);CHECK(xbox_ContiguousFree(blocks[i]));owned[(blocks[i]-XBOX_CONTIG_BASE)/PAGE]=0;}
  CHECK(xbox_ContiguousInUseBytes()==baseline);
  for(unsigned p=0;p<PAGES;++p)CHECK(map[p]==initial[p]);
  /* Adjacent pages coalesce naturally; an aligned 2.4-MiB surface fits again. */
  va=xbox_ContiguousAlloc(2457600,65536);CHECK(va&&!(va&65535));
  if(va){CHECK(xbox_ContiguousBlockSize(va)==2457600);CHECK(xbox_ContiguousFree(va));}
  printf("cycle=%u pages=%u live_after_free=%u high_water=%u\n",cycle,count,xbox_ContiguousInUseBytes(),xbox_ContiguousAllocatedBytes());
 }
 printf("contiguous pressure: %u checks, %u failures\n",checks,failures);
 return failures?1:0;
}
