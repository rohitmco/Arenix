#include "region_alloc.h"
#include "region_alloc_ext.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK failed: %s (%s:%d)\n", #x, __FILE__, __LINE__); abort(); } } while (0)
static void lifecycle(void){ra_region_t*r=NULL;CHECK(ra_create(NULL,&r)==0&&r);ra_destroy(r);ra_destroy(NULL);for(int i=0;i<128;i++){r=NULL;CHECK(ra_create(NULL,&r)==0&&r);CHECK(ra_alloc(r,32,16));ra_destroy(r);}}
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
static void prefault_preserves_data(void){
    ra_region_t*r=NULL;ra_config_t c={4096,8192};unsigned char*p;
    CHECK(ra_create(&c,&r)==0&&r);
    p=(unsigned char*)ra_alloc(r,128,16);CHECK(p);
    p[0]=0xAB;p[127]=0xCD;
    CHECK(ra_prefault(r)==0);
    CHECK(p[0]==0xAB&&p[127]==0xCD);
    ra_destroy(r);
}
static void small_max_capacity(void){
    ra_region_t*r=NULL;ra_config_t c={0,4096};ra_stats_t s;
    CHECK(ra_create(&c,&r)==0&&r);
    CHECK(ra_get_stats(r,&s)==0&&s.total_capacity==4096);
    ra_destroy(r);
}
static void discarded_mark_rejected(void){
    ra_region_t*r=NULL;ra_config_t c={4096,8192};ra_mark_t a,b,c_mark;
    CHECK(ra_create(&c,&r)==0&&r);
    a=ra_mark(r);
    CHECK(a.token!=NULL);
    CHECK(ra_alloc(r,64,8));
    b=ra_mark(r);
    CHECK(b.token!=NULL);
    CHECK(ra_rewind(r,a)==0);
    /* Grow beyond B's former usage: usage-only validation used to accept B here. */
    CHECK(ra_alloc(r,256,16));
    CHECK(ra_rewind(r,b)==-1);
    /* A new mark on the new branch is valid, and the ancestor A remains valid. */
    c_mark=ra_mark(r);
    CHECK(c_mark.token!=NULL);
    CHECK(ra_rewind(r,c_mark)==0);
    CHECK(ra_rewind(r,a)==0);
    CHECK(ra_rewind(r,b)==-1);
    ra_destroy(r);
}
static void mark_stack_reuse(void){
    ra_region_t*r=NULL;ra_config_t c={4096,8192};ra_mark_t stale;
    CHECK(ra_create(&c,&r)==0&&r);
    stale=ra_mark(r);
    for(size_t i=0;i<200000u;i++){
        ra_mark_t m=ra_mark(r);
        CHECK(m.chunk!=NULL);
        CHECK(ra_alloc(r,8,8));
        CHECK(ra_rewind(r,m)==0);
        if((i%128u)==127u)ra_reset(r);
    }
    CHECK(ra_rewind(r,stale)==-1);
    ra_destroy(r);
}
static void required_hugepage_large_growth(void){
    ra_region_t*r=NULL;ra_config_ex_t c={{64u*1024u,0u},RA_CONFIG_HUGEPAGES_REQUIRED};
    ra_stats_t stats;
    /* Hosts without a reserved hugetlb pool cannot exercise the successful path. */
    if(ra_create_ex(&c,&r)!=0)return;
    CHECK(ra_alloc(r,2u*1024u*1024u+123u,64u));
    CHECK(ra_get_stats(r,&stats)==0);
    CHECK(stats.chunk_count>=2u);
    CHECK(stats.huge_page_chunks==stats.chunk_count);
    ra_destroy(r);
}
static void invalid(void){ra_region_t*r=NULL;ra_config_t c={64,32};ra_config_ex_t bad={{64,128},UINT32_C(0x80000000)};CHECK(ra_create(&c,&r)==-1&&!r);CHECK(ra_create(NULL,NULL)==-1);CHECK(!ra_alloc(NULL,1,8));CHECK(ra_create_ex(&bad,&r)==-1&&!r);}

static void optional_features(void){
    ra_advanced_t*x=NULL;ra_config_t c={4096,0};
    void *h,*cold,*g1,*g2,*e1,*e2,*f1,*f2;
    CHECK(ra_capabilities() & RA_CAP_HINTS);CHECK(ra_capabilities() & RA_CAP_GROUPS);
    CHECK(ra_capabilities() & RA_CAP_EPOCHS);CHECK(ra_capabilities() & RA_CAP_FREE);
    CHECK(ra_advanced_create(&c,2,&x)==0&&x);
    h=ra_alloc_hint(x,32,16,RA_HINT_HOT);cold=ra_alloc_hint(x,32,16,RA_HINT_COLD);
    CHECK(h&&cold&&h!=cold);
    g1=ra_alloc_group(x,42,32,16);g2=ra_alloc_group(x,42,32,16);CHECK(g1&&g2);CHECK((uintptr_t)g2-(uintptr_t)g1<=64u);
    e1=ra_epoch_alloc(x,32,16);CHECK(e1);CHECK(ra_epoch_rotate(x)==0);
    e2=ra_epoch_alloc(x,32,16);CHECK(e2&&e1!=e2);CHECK(ra_epoch_rotate(x)==0);CHECK(ra_epoch_alloc(x,32,16)==e1);
    f1=ra_alloc_reusable(x,48,16);f2=ra_alloc_reusable(x,96,16);CHECK(f1&&f2);
    CHECK(ra_free_reusable(x,f1)==0);CHECK(ra_free_reusable(x,f2)==0);
    CHECK(ra_alloc_reusable(x,64,16)==f2); /* most recently freed first */
    CHECK(ra_free_reusable(x,f2)==0);CHECK(ra_free_reusable(x,f2)==-1);{int foreign=0;CHECK(ra_free_reusable(x,&foreign)==-1);}
    ra_advanced_reset(x);ra_advanced_destroy(x);
}

int main(void){lifecycle();alignment();growth_limit();marks();reset_reuse();prefault_existing_and_future_chunks();explicit_prefault();prefault_preserves_data();small_max_capacity();discarded_mark_rejected();mark_stack_reuse();required_hugepage_large_growth();hugepage_best_effort();reset_pool_reuse();optional_features();invalid();puts("Arenix tests: all 16 groups passed");return 0;}
