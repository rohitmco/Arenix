#define _POSIX_C_SOURCE 200809L
#include "region_alloc.h"
#include "region_alloc_ext.h"
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define DEFAULT_N 100000u
static uint64_t ns_now(void) { struct timespec t; if (clock_gettime(CLOCK_MONOTONIC, &t) != 0) return 0; return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec; }
static int cmp_u64(const void *a, const void *b) { uint64_t x=*(const uint64_t*)a,y=*(const uint64_t*)b; return (x>y)-(x<y); }
static void report(const char *workload,const char *allocator,uint64_t *samples,size_t n) {
    uint64_t total=0; for(size_t i=0;i<n;i++) total+=samples[i]; qsort(samples,n,sizeof(*samples),cmp_u64);
    printf("%s,%s,%zu,%.2f,%.2f,%.2f,%.2f,%.2f\n",workload,allocator,n,(double)total/n,(double)samples[(n-1)*50/100],(double)samples[(n-1)*99/100],(double)samples[(n-1)*999/1000],(double)samples[n-1]);
}
static size_t size_for(const char *w,size_t i) { if(!strcmp(w,"fixed16"))return 16; if(!strcmp(w,"fixed64"))return 64; if(!strcmp(w,"fixed256"))return 256; return (size_t[]){8,16,24,32,48,64,96,128,256,512}[i%10]; }
static size_t align_for(size_t i) { return (size_t)1u << (3u+(unsigned)(i%5)); }
static int run_alloc(const char *workload,size_t n,int use_region) {
    uint64_t *samples=calloc(n,sizeof(*samples)); void **ptrs=calloc(n,sizeof(*ptrs)); ra_region_t *r=NULL; ra_config_t cfg={1024u*1024u,0}; volatile uintptr_t sink=0;
    if(!samples||!ptrs||(use_region&&ra_create(&cfg,&r))) { free(samples);free(ptrs);return -1; }
    for(size_t i=0;i<n;i++){size_t sz=size_for(workload,i),al=align_for(i);uint64_t t=ns_now();void*p=use_region?ra_alloc(r,sz,al):malloc(sz);samples[i]=ns_now()-t;if(!p){if(use_region)ra_destroy(r);free(samples);free(ptrs);return -1;}ptrs[i]=p;sink^=(uintptr_t)p;}
    report(workload,use_region?"arenix":"libc_malloc",samples,n);
    for(size_t i=0;i<n;i++)if(!use_region)free(ptrs[i]);
    if(use_region)ra_destroy(r);free(samples);free(ptrs);(void)sink;return 0;
}
static int run_rewind(size_t n) {
    ra_region_t*r=NULL;ra_config_t c={1024u*1024u,0};uint64_t*s=calloc(n,sizeof(*s));if(!s||ra_create(&c,&r))return -1;
    for(size_t i=0;i<n;i++){ra_mark_t m=ra_mark(r);uint64_t t=ns_now();for(size_t j=0;j<64;j++)if(!ra_alloc(r,32,16)){ra_reset(r);break;}if(ra_rewind(r,m)!=0){free(s);ra_destroy(r);return -1;}s[i]=ns_now()-t;}
    report("burst64_rewind","arenix",s,n);free(s);ra_destroy(r);return 0;
}

typedef struct node { struct node *next; uint64_t value; } node_t;
static int run_traversal(size_t n,int use_region) {
    const size_t rounds=100u; uint64_t *samples=calloc(rounds,sizeof(*samples));
    node_t **nodes=calloc(n,sizeof(*nodes)); ra_region_t*r=NULL;ra_config_t c={1024u*1024u,0};volatile uint64_t sum=0;
    if(!samples||!nodes||(use_region&&ra_create(&c,&r))){free(samples);free(nodes);return -1;}
    for(size_t i=0;i<n;i++){nodes[i]=use_region?(node_t*)ra_alloc(r,sizeof(node_t),_Alignof(node_t)):(node_t*)malloc(sizeof(node_t));if(!nodes[i])return -1;nodes[i]->next=i?nodes[i-1]:NULL;nodes[i]->value=(uint64_t)i;}
    node_t *head=n?nodes[n-1]:NULL;
    for(size_t k=0;k<rounds;k++){uint64_t t=ns_now();node_t*p=head;while(p){sum+=p->value;p=p->next;}samples[k]=ns_now()-t;}
    report("linked_traversal",use_region?"arenix":"libc_malloc",samples,rounds);
    if(!use_region)for(size_t i=0;i<n;i++)free(nodes[i]);if(r)ra_destroy(r);free(nodes);free(samples);(void)sum;return 0;
}


static int run_optional(size_t n) {
    ra_advanced_t *x=NULL; ra_config_t c={1024u*1024u,0};
    uint64_t *s=calloc(n,sizeof(*s)); volatile uintptr_t sink=0;
    if(!s || ra_advanced_create(&c,3,&x)!=0){free(s);return -1;}
    for(size_t i=0;i<n;i++){uint64_t t=ns_now();void*p=ra_alloc_hint(x,64,64,(i&1u)?RA_HINT_HOT:RA_HINT_COLD);s[i]=ns_now()-t;if(!p)return -1;sink^=(uintptr_t)p;}
    report("hot_cold_hint","arenix",s,n);
    for(size_t i=0;i<n;i++){uint64_t t=ns_now();void*p=ra_alloc_group(x,(uint64_t)(i%4u),64,64);s[i]=ns_now()-t;if(!p)return -1;sink^=(uintptr_t)p;}
    report("colocation_4_groups","arenix",s,n);
    for(size_t i=0;i<n;i++){uint64_t t=ns_now();void*p=ra_epoch_alloc(x,64,64);s[i]=ns_now()-t;if(!p)return -1;sink^=(uintptr_t)p;if((i%256u)==255u && ra_epoch_rotate(x)!=0)return -1;}
    report("epoch_alloc_rotate","arenix",s,n);
    for(size_t i=0;i<n;i++){void*p=ra_alloc_reusable(x,64,64);if(!p)return -1;uint64_t t=ns_now();if(ra_free_reusable(x,p)!=0)return -1;void*q=ra_alloc_reusable(x,64,64);s[i]=ns_now()-t;if(q!=p)return -1;sink^=(uintptr_t)q;}
    report("freelist_lifo_reuse","arenix",s,n);
    ra_advanced_destroy(x);free(s);(void)sink;return 0;
}

int main(int argc,char**argv){size_t n=DEFAULT_N;if(argc>1){char*e;unsigned long long v=strtoull(argv[1],&e,10);if(e==argv[1]||*e||v<100)return 2;n=(size_t)v;}puts("workload,allocator,samples,mean_ns,p50_ns,p99_ns,p999_ns,max_ns");const char*ws[]={"fixed16","fixed64","fixed256","mixed"};for(size_t i=0;i<4;i++){if(run_alloc(ws[i],n,1)||run_alloc(ws[i],n,0))return 1;}if(run_rewind(n/10))return 1;if(run_traversal(n,1)||run_traversal(n,0))return 1;if(run_optional(n))return 1;return 0;}
