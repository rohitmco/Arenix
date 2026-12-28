#include "region_alloc_ext.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdalign.h>

#define RA_FREE_MAGIC UINT64_C(0x4152454e49584652)
typedef struct group_entry { uint64_t id; ra_region_t *region; struct group_entry *next; } group_entry_t;
typedef struct free_node { void *raw; void *user; size_t size; size_t alignment; uint64_t magic; struct free_node *next; struct free_node *all_next; int in_use; } free_node_t;
struct ra_advanced {
    ra_config_t config;
    ra_region_t *hot, *cold;
    group_entry_t *groups;
    ra_region_t **epochs;
    size_t epoch_count, epoch_index;
    free_node_t *free_top, *all_blocks;
};
static size_t norm_align(size_t a) { return a ? a : alignof(max_align_t); }
static int valid_align(size_t a) { return a && !(a & (a - 1u)); }
static ra_region_t *new_region(const ra_config_t *c) { ra_region_t *r=NULL; return ra_create(c,&r)==0?r:NULL; }
int ra_advanced_create(const ra_config_t *config,size_t epoch_count,ra_advanced_t **out) {
    ra_advanced_t *x; size_t i; if(!out)return -1;*out=NULL;
    if (epoch_count == 0u) epoch_count = 3u;
    if (epoch_count > 1024u) return -1;
    x=calloc(1,sizeof(*x));if(!x)return -1;
    x->config=config?*config:(ra_config_t){0,0};x->epoch_count=epoch_count;
    x->hot=new_region(&x->config);x->cold=new_region(&x->config);
    x->epochs=calloc(epoch_count,sizeof(*x->epochs));
    if(!x->hot||!x->cold||!x->epochs)goto fail;
    for(i=0;i<epoch_count;i++){x->epochs[i]=new_region(&x->config);if(!x->epochs[i])goto fail;}
    *out=x;return 0;
fail: ra_advanced_destroy(x);return -1;
}
void ra_advanced_destroy(ra_advanced_t*x){size_t i;group_entry_t*g;free_node_t*f;if(!x)return;
    ra_destroy(x->hot);ra_destroy(x->cold);if(x->epochs){for(i=0;i<x->epoch_count;i++)ra_destroy(x->epochs[i]);free(x->epochs);}
    g=x->groups;while(g){group_entry_t*n=g->next;ra_destroy(g->region);free(g);g=n;}
    f=x->all_blocks;while(f){free_node_t*n=f->all_next;if(f->magic==RA_FREE_MAGIC){f->magic=0;free(f->raw);free(f);}f=n;}free(x);
}
void *ra_alloc_hint(ra_advanced_t*x,size_t s,size_t a,ra_hint_t h){if(!x)return NULL;if(h==RA_HINT_HOT)return ra_alloc(x->hot,s,a);if(h==RA_HINT_COLD)return ra_alloc(x->cold,s,a);return NULL;}
void *ra_alloc_group(ra_advanced_t*x,uint64_t id,size_t s,size_t a){group_entry_t*g;if(!x)return NULL;for(g=x->groups;g;g=g->next)if(g->id==id)return ra_alloc(g->region,s,a);
    g=calloc(1,sizeof(*g));if(!g)return NULL;g->region=new_region(&x->config);if(!g->region){free(g);return NULL;}g->id=id;g->next=x->groups;x->groups=g;return ra_alloc(g->region,s,a);}
void *ra_epoch_alloc(ra_advanced_t*x,size_t s,size_t a){return x?ra_alloc(x->epochs[x->epoch_index],s,a):NULL;}
int ra_epoch_rotate(ra_advanced_t*x){if(!x)return -1;x->epoch_index=(x->epoch_index+1u)%x->epoch_count;ra_reset(x->epochs[x->epoch_index]);return 0;}
void *ra_alloc_reusable(ra_advanced_t*x,size_t s,size_t a){free_node_t**link,*n;size_t al=norm_align(a);uintptr_t p;if(!x||!s||!valid_align(al))return NULL;
    /* LIFO policy: walk from the most recently freed block and take the first
       block satisfying both size and alignment. */
    for(link=&x->free_top;(n=*link)!=NULL;link=&n->next){p=(uintptr_t)n->user;if(n->magic==RA_FREE_MAGIC&&!n->in_use&&n->size>=s&&(p&(al-1u))==0){*link=n->next;n->next=NULL;n->in_use=1;return n->user;}}
    {size_t extra=sizeof(free_node_t)+al-1u;void*raw; if(s>SIZE_MAX-extra)return NULL;raw=malloc(s+extra);if(!raw)return NULL;n=calloc(1,sizeof(*n));if(!n){free(raw);return NULL;}p=(uintptr_t)raw+sizeof(*n);p=(p+(al-1u))&~(uintptr_t)(al-1u);n->raw=raw;n->user=(void*)p;n->size=s;n->alignment=al;n->magic=RA_FREE_MAGIC;n->in_use=1;n->all_next=x->all_blocks;x->all_blocks=n;return n->user;}}
int ra_free_reusable(ra_advanced_t*x,void*ptr){free_node_t*n;if(!x||!ptr)return -1;
    for(n=x->all_blocks;n;n=n->all_next)if(n->user==ptr){if(n->magic!=RA_FREE_MAGIC||!n->in_use)return -1;n->in_use=0;n->next=x->free_top;x->free_top=n;return 0;}
    return -1;
}
void ra_advanced_reset(ra_advanced_t*x){group_entry_t*g;size_t i;if(!x)return;ra_reset(x->hot);ra_reset(x->cold);for(g=x->groups;g;g=g->next)ra_reset(g->region);for(i=0;i<x->epoch_count;i++)ra_reset(x->epochs[i]);x->epoch_index=0;}
