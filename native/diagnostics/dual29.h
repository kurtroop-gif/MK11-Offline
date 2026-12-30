/* The existing Hydra session belongs to one local UID. Keep it across
   controller joins and list reordering, never transfer it on logout. */
struct pad29 { int uid, state; };
static int primary29(int *owner, const struct pad29 *pads, int count, int foreground) {
    if(count<1 || count>4) return -1;
    int wanted=*owner ? *owner : (count==1 ? pads[0].uid : foreground);
    if(wanted<=0) return -1;
    int index=-1;
    for(int i=0;i<count;i++) {
        if(pads[i].uid!=wanted) continue;
        if(index>=0) return -1;
        index=i;
    }
    if(index>=0 && pads[index].state==3) *owner=wanted;
    return index;
}
