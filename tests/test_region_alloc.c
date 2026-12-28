#include "region_alloc.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK failed: %s (%s:%d)\n", #x, __FILE__, __LINE__); abort(); } } while (0)
static void lifecycle(void){ra_region_t*r=NULL;CHECK(ra_create(NULL,&r)==0&&r);ra_destroy(r);ra_destroy(NULL);}
static void alignment(void){ra_region_t*r=NULL;ra_config_t c={256,4096};CHECK(!ra_create(&c,&r));for(size_t a=1;a<=256;a*=2){unsigned char*p=ra_alloc(r,13,a);CHECK(p&&((uintptr_t)p&(a-1))==0);memset(p,0xA5,13);for(size_t i=0;i<13;i++)CHECK(p[i]==0xA5);}CHECK(!ra_alloc(r,1,3));CHECK(!ra_alloc(r,0,8));ra_destroy(r);}
static void growth_limit(void){ra_region_t*r=NULL;ra_config_t c={64,192};ra_stats_t s;CHECK(!ra_create(&c,&r));CHECK(ra_alloc(r,57,8));CHECK(ra_alloc(r,57,8));CHECK(ra_alloc(r,57,8));CHECK(!ra_alloc(r,1,8));CHECK(!ra_get_stats(r,&s));CHECK(s.chunk_count==3&&s.total_capacity==192);ra_destroy(r);}
static void marks(void){ra_region_t*r=NULL;ra_config_t c={64,512};ra_mark_t m;ra_stats_t s;CHECK(!ra_create(&c,&r));CHECK(ra_alloc(r,24,8));m=ra_mark(r);CHECK(ra_alloc(r,120,16));CHECK(!ra_rewind(r,m));CHECK(!ra_get_stats(r,&s));CHECK(s.used_bytes>=24&&s.used_bytes<64);CHECK(ra_alloc(r,120,16));CHECK(!ra_get_stats(r,&s)&&s.used_bytes>=144);ra_reset(r);CHECK(ra_rewind(r,m)==-1);ra_destroy(r);}
static void reset_reuse(void){ra_region_t*r=NULL;ra_config_t c={128,2048};ra_stats_t a,b;CHECK(!ra_create(&c,&r));for(int i=0;i<8;i++)CHECK(ra_alloc(r,80,16));CHECK(!ra_get_stats(r,&a)&&a.chunk_count>1);ra_reset(r);CHECK(!ra_get_stats(r,&b)&&b.used_bytes==0&&b.chunk_count==a.chunk_count);CHECK(ra_alloc(r,80,16));ra_destroy(r);}
static void prefault_existing_and_future_chunks(void){
    ra_region_t*r=NULL;ra_config_ex_t c={{128,1024},RA_CONFIG_PREFAULT};ra_stats_t s;
    CHECK(ra_create_ex(&c,&r)==0&&r);
    CHECK(ra_get_stats(r,&s)==0&&s.prefaulted_chunks==1);
    CHECK(ra_alloc(r,120,16));
    CHECK(ra_alloc(r,120,16)); /* Forces a second, prefaulted mapping. */
    CHECK(ra_get_stats(r,&s)==0&&s.chunk_count==2&&s.prefaulted_chunks==2);
    ra_destroy(r);
}
static void explicit_prefault(void){
    ra_region_t*r=NULL;ra_config_t c={128,1024};ra_stats_t s;
    CHECK(ra_create(&c,&r)==0);
    CHECK(ra_prefault(r)==0);
    CHECK(ra_get_stats(r,&s)==0&&s.prefaulted_chunks==1);
    CHECK(ra_alloc(r,120,16));
    CHECK(ra_alloc(r,120,16)); /* Growth chunk inherits prefault policy. */
    CHECK(ra_get_stats(r,&s)==0&&s.prefaulted_chunks==2);
    ra_destroy(r);
}
static void hugepage_best_effort(void){
    ra_region_t*r=NULL;ra_config_ex_t c={{4096,16384},RA_CONFIG_HUGEPAGES};ra_stats_t s;
    CHECK(ra_create_ex(&c,&r)==0&&r); /* Normal-page fallback is permitted. */
    CHECK(ra_alloc(r,1024,64));
    CHECK(ra_get_stats(r,&s)==0&&s.chunk_count==1);
    ra_destroy(r);
}
static void reset_pool_reuse(void){
    ra_region_t*r=NULL;ra_config_t c={128,2048};ra_stats_t before,after;
    CHECK(ra_create(&c,&r)==0);
    for(int i=0;i<8;i++)CHECK(ra_alloc(r,80,16));
    CHECK(ra_get_stats(r,&before)==0&&before.chunk_count>1);
    ra_reset(r);
    for(int i=0;i<8;i++)CHECK(ra_alloc(r,80,16));
    CHECK(ra_get_stats(r,&after)==0);
    CHECK(after.chunk_count==before.chunk_count);
    CHECK(after.total_capacity==before.total_capacity);
    ra_destroy(r);
}
static void invalid(void){ra_region_t*r=NULL;ra_config_t c={64,32};ra_config_ex_t bad={{64,128},UINT32_C(0x80000000)};CHECK(ra_create(&c,&r)==-1&&!r);CHECK(ra_create(NULL,NULL)==-1);CHECK(!ra_alloc(NULL,1,8));CHECK(ra_create_ex(&bad,&r)==-1&&!r);}
int main(void){lifecycle();alignment();growth_limit();marks();reset_reuse();prefault_existing_and_future_chunks();explicit_prefault();hugepage_best_effort();reset_pool_reuse();invalid();puts("Arenix tests: all 10 groups passed");return 0;}
