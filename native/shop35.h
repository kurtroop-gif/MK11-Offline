/* Single reward in the premium catalogue. The description builder requires
   one enabled item even when the subsequent ownership check must see zero. */
static uintptr_t *single35(void *slot,uintptr_t *kind) {
    uintptr_t product[2],availability,table[8],first,item[3];
    if(!r2_copy(product,(uintptr_t)slot,sizeof product) || (uint32_t)product[1]!=1 ||
       !r2_copy(&availability,product[0],sizeof availability) ||
       !r2_copy(table,availability,sizeof table) || table[0]!=R2_TABLE_TAG ||
       (uint32_t)table[7]!=1 || !r2_copy(&first,table[6],sizeof first) ||
       first%sizeof(uintptr_t) || !r2_copy(item,first,sizeof item) || !item[0]) return NULL;
    void *lo=0,*hi=0;
    int prot=0;
    uintptr_t *flags=&((uintptr_t *)first)[1];
    if(sceKernelQueryMemoryProtection(flags,&lo,&hi,&prot) || (prot&3)!=3 ||
       (uintptr_t)flags<(uintptr_t)lo || (uintptr_t)(flags+2)>(uintptr_t)hi) return NULL;
    *kind=item[0];
    return flags;
}
struct restore35 { uintptr_t *flags,kind; unsigned clear; };
static struct restore35 describe35(void *slot) {
    struct restore35 r={0};
    r.flags=single35(slot,&r.kind);
    if(!r.flags) return r;
    if(r.kind==R2_SPENDABLE_TAG) {
        uint32_t id;
        extern int bought34(uint32_t);
        if(!r2_copy(&id,(uintptr_t)(r.flags-1)+R2_ITEM_ID,sizeof id) ||
           !r2_catalogue_id(id)) return r;
        if(bought34(id)) r.clear=3;
        else {
            __atomic_fetch_or(r.flags+1,R2_ENABLED,__ATOMIC_RELAXED);
            __atomic_fetch_or(r.flags,R2_ENABLED,__ATOMIC_RELAXED);
            return r;
        }
    } else {
        /* Only a disabled single reward needs temporary description flags. */
        if(__atomic_load_n(r.flags,__ATOMIC_RELAXED)&R2_ENABLED) return r;
    }
    for(unsigned i=0;i<2;i++)
        if(!(__atomic_fetch_or(r.flags+i,R2_ENABLED,__ATOMIC_RELAXED)&R2_ENABLED))
            r.clear|=1u<<i;
    return r;
}
static void finish35(void *slot,struct restore35 r) {
    uintptr_t kind=0;
    if(!r.clear || single35(slot,&kind)!=r.flags || kind!=r.kind) return;
    for(unsigned i=0;i<2;i++) if(r.clear&(1u<<i))
        __atomic_fetch_and(r.flags+i,~R2_ENABLED,__ATOMIC_RELAXED);
}
