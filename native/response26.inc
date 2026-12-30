/* The SQLite transaction finishes before the socket sees HTTP 200. A
 * response larger than the per-slot cache spills only its dynamic tail. */
static int flush26(struct response26 *r) {
    size_t pos=0;
    while(pos<r->buffered) {
        ssize_t n=write(r->file-1,r->block+pos,r->buffered-pos);
        if(n<0 && errno==EINTR) continue;
        if(n<=0) return -1;
        pos+=(size_t)n;
    }
    r->buffered=0;
    return 0;
}
static int append26(struct response26 *r,const unsigned char *src,size_t n) {
    if(!src || r->sealed || n>UINT32_MAX-r->stored) return -1;
    if(r->stored<sizeof r->cache) {
        size_t k=sizeof r->cache-r->stored;
        if(k>n) k=n;
        memcpy(r->cache+r->stored,src,k);
        r->stored+=k; src+=k; n-=k;
    }
    if(n && !r->file) {
        /* Dedicated private slot, never follow a stale path after a crash. */
        snprintf(r->path,sizeof r->path,ROOT "/.response-%u.tmp",r->slot);
        if(unlink(r->path) && errno!=ENOENT) return -1;
        int fd=open(r->path,O_RDWR|O_CREAT|O_EXCL|O_NOFOLLOW,0600);
        if(fd<0) return -1;
        r->file=fd+1;
    }
    while(n) {
        size_t k=sizeof r->block-r->buffered;
        if(k>n) k=n;
        memcpy(r->block+r->buffered,src,k);
        r->stored+=k; r->buffered+=k; src+=k; n-=k;
        if(r->buffered==sizeof r->block && flush26(r)) return -1;
    }
    return 0;
}
static struct fragment26 *reserve26(struct response26 *r) {
    if(r->count>=sizeof r->parts/sizeof *r->parts) return NULL;
    struct fragment26 *f=&r->parts[r->count++];
    f->at=r->stored;
    return f;
}
static int tag26(struct fragment26 *f,unsigned tag,unsigned count) {
    if(!f) return -1;
    unsigned w=count<256?1:count<65536?2:4;
    f->bytes=f->header;
    f->size=1+w;
    f->header[0]=(unsigned char)(tag+(w==4?2:w-1));
    for(unsigned i=w;i;i--) { f->header[i]=(unsigned char)count; count>>=8; }
    return 0;
}
static int static26(struct response26 *r,const unsigned char *p,size_t size) {
    struct fragment26 *f=reserve26(r);
    if(!f) return -1;
    f->bytes=p;
    f->size=size;
    return 0;
}
static int seal26(struct stream *s) {
    struct response26 *r=s->out;
    if(r->file && (flush26(r) || lseek(r->file-1,0,SEEK_SET)!=0)) return -1;
    size_t size=r->stored;
    for(unsigned i=0;i<r->count;i++) {
        if(!r->parts[i].bytes || r->parts[i].size>UINT32_MAX-size) return -1;
        size+=r->parts[i].size;
    }
    if(!size) return -1;
    r->remaining=s->size=size;
    r->sealed=1;
    return 0;
}
int read26(struct response26 *r,void *dst,size_t cap,size_t *used) {
    unsigned char *p=dst;
    *used=0;
    while(cap && r->remaining) {
        struct fragment26 *f=r->next<r->count?&r->parts[r->next]:NULL;
        size_t n=cap<r->remaining?cap:r->remaining;
        if(f && f->at==r->pos) {
            if(n>f->size-r->part_pos) n=f->size-r->part_pos;
            memcpy(p,f->bytes+r->part_pos,n);
            r->part_pos+=n;
            if(r->part_pos==f->size) { r->part_pos=0; r->next++; }
        } else {
            size_t span=(f?f->at:r->stored)-r->pos;
            if(n>span) n=span;
            if(!n) return -1;
            if(r->pos<sizeof r->cache) {
                if(n>sizeof r->cache-r->pos) n=sizeof r->cache-r->pos;
                memcpy(p,r->cache+r->pos,n);
            } else {
                ssize_t got=read(r->file-1,p,n);
                if(got<0 && errno==EINTR) continue;
                if(got<=0) return -1;
                n=(size_t)got;
            }
            r->pos+=n;
        }
        *used+=n; p+=n; cap-=n; r->remaining-=n;
    }
    return r->remaining?0:1;
}
void close26(struct response26 *r) {
    if(r->file) {
        close(r->file-1);
        unlink(r->path);
        r->file=0;
    }
    r->sealed=0;
    r->remaining=0;
}
