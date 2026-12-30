/* PS4 MultiplePortalsUpdated_CALLBACK consumes an array of changed records. */
static int activate32(struct stream *s,Value req){
    char id[264],old[256],oldid[264];
    int64_t index,revision;
    if(!copy_text(field(req,"activatePortalId"),id,sizeof id) || strncmp(id,"offline-",8) ||
       !integer(field(req,"stageIndex"),&index) || index!=0 || !lookup24(id+8)) return 422;
    struct stream a={0},b={0};
    Value obj={0},prev={0},deactivate=field(req,"deactivatePortalId");
    int rc=503;
    if(fetch24(id+8,&a,&obj)) goto done;
    if(!same(field(obj,"id"),id) || !paid32(field(field(obj,"data"),"stages"))){rc=422;goto done;}
    if(select32(NULL,0) || selection32(old,sizeof old,&revision)) goto done;
    int switcher=strcmp(old,id+8)!=0;
    snprintf(oldid,sizeof oldid,"offline-%s",old);
    if(switcher && deactivate.tag && deactivate.tag!=1 && !same(deactivate,"") &&
        !same(deactivate,oldid)){rc=409;goto done;}
    if(switcher && (fetch24(old,&b,&prev) || !paid32(field(field(prev,"data"),"stages")))) goto done;
    if(select32(id+8,1) || put(s,kore_start,sizeof kore_start) || header(s,0x50,1+switcher) ||
       (switcher && record24(s,old,0,1,field(prev,"data"),0)) ||
       record24(s,id+8,0,1,field(obj,"data"),0) || put(s,kore_end,sizeof kore_end)) goto done;
    rc=200;
done:
    profile_free(a.p); profile_free(b.p);
    return rc;
}
