#include "login.h"
#include "ws.h"
#include "profile.h"
#include "krypt_stream.h"
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <poll.h>
#include <time.h>

enum { CLIENTS=6, HEADER=8192, BODY=1048576, TTL=5 };
struct conn {

    char buf[HEADER+1];
    size_t used, left, sent;
    int parsed, route, ag, status;
    time_t since;
    uint32_t uid;
    struct ws ws;
    int kore, fixed, content_ag;
    unsigned char *body;
    size_t received;
    unsigned char *extra;
    size_t length, offset;
    struct krypt_reader *reader;
    struct response26 output;
    uint64_t waiting;
};
static struct conn slots[CLIENTS];
static uint32_t current;
static int count29;
void mk_count29(int n){ __atomic_store_n(&count29,n,__ATOMIC_RELEASE); }
static int joined29(void){ return __atomic_load_n(&count29,__ATOMIC_ACQUIRE)>1; }
static int stopping;
void mk_user(int state, uint32_t uid) {
    __atomic_store_n(&current,state==3 ? uid : 0,__ATOMIC_RELEASE);
}
static uint32_t user(void) { return __atomic_load_n(&current,__ATOMIC_ACQUIRE); }
void mk_stop(void) { __atomic_store_n(&stopping,1,__ATOMIC_RELEASE); }

enum { RANKS73=-1, UNKNOWN, PUBLIC, AUTH, ACCESS, LOGOUT, KRYPT, BATCH, PURCHASE, SHOP, ITEMS, DEFAULTS, REALTIME, PROFILE_PUT, STATS, MATCH24, CALENDAR24, PORTALS24, EVENTS24, COMPLETE24, UNLOCK31, ACTIVATE32, SUMMON37, INITIAL24, STARTERS24, CREATE24, UPDATE24, DELETE24, FETCH24, BOOST61, REROLL63, SOCKET63, CLEAR65, RECOVER69 };
extern int custom24(uint32_t,int,int,const void *,size_t,unsigned char **,size_t *,struct response26 *);
extern int towers24(uint32_t,int,int,const void *,size_t,unsigned char **,size_t *,struct response26 *);
extern int stats20(uint32_t,const void *,size_t,unsigned char **,size_t *);
extern void reap23(void);
extern int active19(uint32_t uid);
extern void logout19(uint32_t uid);
static int route(struct conn *c,char *request) {
    char *path=strchr(request,' ');
    if (!path) return UNKNOWN;
    *path++=0;
    char *end=strchr(path,' ');
    if (!end || (strcmp(end," HTTP/1.1") && strcmp(end," HTTP/1.0"))) return UNKNOWN;
    *end=0;
    if (!strncmp(path,"http://",7)) {
        path=strchr(path+7,'/');
        if (!path) return UNKNOWN;
    }
    if(!strcmp(request,"POST") && !strcmp(path,"/ssc/invoke/inventory_recover_item")){
        return RECOVER69;
    }
    if (!strcmp(request,"POST") && !strcmp(path,"/ssc/invoke/inventory_create_initial_inventory")) return INITIAL24;
    if (!strcmp(request,"POST") && !strcmp(path,"/ssc/invoke/inventory_update_initial_inventory")) return STARTERS24;
    if (!strcmp(request,"POST") && !strcmp(path,"/ssc/invoke/inventory_create_loadout")) return CREATE24;
    if (!strcmp(request,"PUT") && !strcmp(path,"/ssc/invoke/inventory_update_loadouts")) return UPDATE24;
    if (!strcmp(request,"PUT") && !strcmp(path,"/ssc/invoke/inventory_delete_loadout")) return DELETE24;
    if (!strcmp(request,"GET") && !strcmp(path,"/ssc/invoke/inventory_fetch_loadouts")) return FETCH24;
    if (!strcmp(request,"GET") && (c->fixed=profile_route(path))>=0) return DEFAULTS;
    char *query=strchr(path,'?');
    if (query) *query=0;
    if(!strcmp(request,"POST") && !strcmp(path,"/ssc/invoke/inventory_clear_new_item_indicators")) return CLEAR65;
    if(!strcmp(request,"POST") && !strcmp(path,"/ssc/invoke/inventory_change_socket_type")) return REROLL63;
    if(!strcmp(request,"POST") && !strcmp(path,"/ssc/invoke/inventory_socket_item")) return SOCKET63;
    if(!strcmp(request,"POST") && !strcmp(path,"/ssc/invoke/inventory_xp_boost_upgrade_item")) return BOOST61;
    if (!strcmp(request,"POST") && !strcmp(path,"/ssc/invoke/match_completed")) return MATCH24;
    if (!strcmp(request,"GET") && !strcmp(path,"/objects/types/eventcalendardata/search_queries/versiontime/run")) return CALENDAR24;
    if (!strcmp(request,"POST") && !strcmp(path,"/ssc/invoke/portal_character_unlock_stage")) return UNLOCK31;
    if (!strcmp(request,"POST") && !strcmp(path,"/ssc/invoke/portal_character_activate")) return ACTIVATE32;
    if (!strcmp(request,"POST") && !strcmp(path,"/ssc/invoke/portal_key_activate")) return SUMMON37;
    if (!strcmp(request,"POST") && !strcmp(path,"/ssc/invoke/portal_get_all_leaderboard_ranks")) return RANKS73;
    if (!strcmp(request,"POST") && !strcmp(path,"/ssc/invoke/portal_get_data")) return PORTALS24;
    if (!strcmp(request,"POST") && !strcmp(path,"/ssc/invoke/portal_event_completed")) return COMPLETE24;
    if (!strcmp(request,"POST") && !strcmp(path,"/ssc/invoke/portal_get_persistent_event_data")) return EVENTS24;
    if (!strcmp(request,"PUT") && !strcmp(path,"/ssc/invoke/profile_update_stats")) return STATS;
    if (!strcmp(request,"PUT") && c->uid && !strncmp(path,"/profiles/",10)) {
        char expected[32];
        snprintf(expected,sizeof expected,"/profiles/%u",(unsigned)c->uid);
        return !strcmp(path,expected)?PROFILE_PUT:UNKNOWN;
    }
    if (!strcmp(request,"GET") && (c->fixed=profile_route(path))>=0) return DEFAULTS;
    if (!strcmp(request,"GET") && !strcmp(path,"/ssc/invoke/inventory_fetch_items")) return ITEMS;
    if (!strcmp(request,"GET") && !strcmp(path,"/ssc/invoke/premium_shop_products")) return SHOP;
    if (!strcmp(request,"GET") && !strcmp(path,"/ssc/invoke/progression_get_krypt_data")) return KRYPT;
    if (!strcmp(request,"GET") && (!strcmp(path,"/realtime") || !strcmp(path,"/"))) return REALTIME;
    if (!strcmp(request,"GET") && (!strcmp(path,"/ssc/invoke/get_gamedata_configuration") ||
        !strcmp(path,"/ssc/invoke/latest_tweakvar") ||
        !strcmp(path,"/ssc/invoke/download_legal_docs_map"))) return PUBLIC;
    if (!strcmp(request,"POST") && !strcmp(path,"/ssc/invoke/inventory_update")) return PURCHASE;
    if (!strcmp(request,"POST") && !strcmp(path,"/ssc/invoke/krypt_batch_update")) return BATCH;
    if (!strcmp(request,"POST") && !strcmp(path,"/auth")) return AUTH;
    if (!strcmp(path,"/access")) {
        if (!strcmp(request,"POST")) return ACCESS;
        if (!strcmp(request,"DELETE")) return LOGOUT;
    }
    return UNKNOWN;
}
static int parse(struct conn *c, size_t header) {
    char *p=strstr(c->buf,"\r\n");
    if (!p) return 400;
    *p=0;
    c->route=route(c,c->buf);
    p+=2;
    int seen=0;
    while (*p!='\r') {
        char *end=strstr(p,"\r\n");
        if (!end) return 400;
        *end=0;
        char *v=strchr(p,':');
        if (!v || v==p) return 400;
        *v++=0;
        for (char *s=p;s<v-1;s++) {
            if (*s>='A' && *s<='Z') *s+='a'-'A';
        }
        while (*v==' ' || *v=='\t') ++v;
        if (!strcmp(p,"content-type") || !strcmp(p,"x-nrs-kore-response") || !strcmp(p,"upgrade") || !strcmp(p,"accept"))
            for (char *s=v;s<end;s++) if (*s>='A' && *s<='Z') *s+='a'-'A';
        if (!strcmp(p,"x-nrs-kore-response") && !strcmp(v,"true")) c->kore=1;
        if (!strcmp(p,"content-type") && (!strcmp(v,"application/x-ag-binary") ||
            !strncmp(v,"application/x-ag-binary;",24))) c->content_ag=1;
        if (!strcmp(p,"sec-websocket-key")) {
            if (strlen(v)!=24 || *c->ws.key) return 400;
            memcpy(c->ws.key,v,25);
        }
        if (!strcmp(p,"upgrade") && !strcmp(v,"websocket")) c->ws.upgrade=1;
        if (!strcmp(p,"sec-websocket-protocol") && *v) c->ws.protocol=1;
        if (!strcmp(p,"transfer-encoding")) return 413;
        if (!strcmp(p,"content-length")) {
            if (seen++ || !*v) return 400;
            for (;*v;v++) {
                if (*v<'0' || *v>'9') return 400;
                c->left=c->left*10+(unsigned)(*v-'0');
                if (c->left>BODY) return 413;
            }
        }
        if (!strcmp(p,"accept") && strstr(v,"x-ag-binary")) c->ag=1;
        p=end+2;
    }
    size_t have=c->used-header;
    if (have>c->left) return 400;
    if(c->route>=BOOST61 || (c->route>=INITIAL24 && c->route<=DELETE24) || c->route==MATCH24 || c->route==BATCH || c->route==PURCHASE || c->route==STATS || c->route==PORTALS24 || c->route==EVENTS24 || c->route==COMPLETE24 || c->route==UNLOCK31 || c->route==ACTIVATE32 || c->route==SUMMON37) {
        if(!c->content_ag || (!c->kore && c->route!=DELETE24)) return 415;
        if(!c->left) return 413;
        c->body=profile_alloc((int)c->left);
        if(!c->body) { probe_log("WRITE body allocation failed\n"); return 503; }
        memcpy(c->body,c->buf+header,have);
        c->received=have;
    }
    c->left-=have;
    c->parsed=1;
    return 0;
}
struct ag { unsigned char b[1024]; size_t n; int failed; };
static void emit(struct ag *a, int tag, size_t len, const char *s) {
    size_t n=s ? len : 0;
    if (len>255 || a->n+2+n>sizeof a->b) { a->failed=1; return; }
    a->b[a->n++]=(unsigned char)tag;
    a->b[a->n++]=(unsigned char)len;
    if (s) memcpy(a->b+a->n,s,n);
    a->n+=n;
}
static void str(struct ag *a,const char *s) { emit(a,0x30,strlen(s),s); }
static void map(struct ag *a,int n) { emit(a,0x60,n,NULL); }
static void pair(struct ag *a,const char *k,const char *v) { str(a,k); str(a,v); }
extern int totals38(uint32_t,unsigned *);
static void stat38(struct ag *a,const char *key,unsigned value) {
    str(a,key);
    if(a->n+5>sizeof a->b) { a->failed=1; return; }
    a->b[a->n++]=0x15;
    for(int shift=24;shift>=0;shift-=8) a->b[a->n++]=(unsigned char)(value>>shift);
}
static void access_body(struct ag *a,uint32_t uid,uint16_t port) {
    char id[12], url[48];
    snprintf(id,sizeof id,"%u",(unsigned)uid);
    snprintf(url,sizeof url,"ws://127.0.0.1:%u/realtime",(unsigned)port);
    map(a,4); pair(a,"token","offline-access-token-1");
    str(a,"configuration"); map(a,1); str(a,"realtime"); map(a,2);
    pair(a,"enabled","true"); str(a,"servers"); map(a,1);
    str(a,"default"); map(a,1); str(a,"node1"); map(a,1); pair(a,"ws",url);
    str(a,"account"); map(a,1); pair(a,"id",id);
    unsigned v[7]={0};
    int found=totals38(uid,v);
    str(a,"profile"); map(a,3+found); pair(a,"id",id); pair(a,"account_id",id); pair(a,"hid",id);
    if(!found) return;
    str(a,"data"); map(a,1); str(a,"game"); map(a,2);
    str(a,"sp"); map(a,3);
    stat38(a,"TOTAL_MATCHES",v[0]);
    stat38(a,"TOTAL_FATALITIES",v[1]);
    stat38(a,"TOTAL_MERCY_PERFORMED",v[2]);
    str(a,"any"); map(a,4);
    stat38(a,"TOTAL_BRUTALITIES",v[3]);
    stat38(a,"TOTAL_BRUTALITIES_NO_COUCH",v[4]);
    stat38(a,"TOTAL_FATALITIES_NO_COUCH",v[5]);
    stat38(a,"TOTAL_MERCY_PERFORMED_NO_COUCH",v[6]);
}
static uint64_t last_ticket;
static int ahead(const struct conn *c) {
    for(int i=0;i<CLIENTS;i++)
        if(slots[i].waiting && (!c->waiting || slots[i].waiting<c->waiting)) return 1;
    return 0;
}

static int reply(struct conn *c,int code,uint16_t port) {
    struct ag a={0};
    /* Queue completed requests instead of nesting transactions on the
       shared handle. Auth and WebSocket traffic can still make progress. */
    if(!code && ((krypt_busy() && c->route!=KRYPT) || ahead(c)) && c->route!=PUBLIC &&
       c->route!=AUTH && c->route!=REALTIME && c->route!=UNKNOWN) {
        c->waiting=++last_ticket;
        return 0;
    }
    if (!code) {
        code=200;
        switch(c->route) {
        case RECOVER69: case CLEAR65: case REROLL63: case SOCKET63: case BOOST61: case MATCH24: case BATCH: case PURCHASE: case STATS:
            if(!c->uid || c->uid!=user()) { probe_log("WRITE invalid UID\n"); code=503; }
            else if(c->route==STATS) code=stats20(c->uid,c->body,c->received,&c->extra,&c->length);
            else code=profile_batch(c->uid,c->route==RECOVER69?7:c->route==CLEAR65?6:c->route==REROLL63?4:c->route==SOCKET63?5:c->route==BOOST61?3:c->route==MATCH24?2:c->route==PURCHASE,c->body,c->received,&c->extra,&c->length,&c->output);
            profile_free(c->body); c->body=NULL;
            break;
        case CALENDAR24: case PORTALS24: case EVENTS24: case COMPLETE24: case UNLOCK31: case ACTIVATE32: case SUMMON37:
            if(!c->uid || c->uid!=user()) code=503;
            else code=towers24(c->uid,c->route-CALENDAR24,c->kore,c->body,c->received,&c->extra,&c->length,&c->output);
            profile_free(c->body); c->body=NULL;
            break;
        case INITIAL24: case STARTERS24: case CREATE24: case UPDATE24: case DELETE24: case FETCH24:
            if(!c->uid || c->uid!=user()) code=503;
            else code=custom24(c->uid,c->route-INITIAL24,c->kore,c->body,c->received,&c->extra,&c->length,&c->output);
            profile_free(c->body); c->body=NULL;
            break;
        case ITEMS:
            if(!c->uid || c->uid!=user() || profile_inventory(c->uid,c->kore,&c->extra,&c->length,&c->output)) code=503;
            break;
        case DEFAULTS:
            if(!c->uid || c->uid!=user() || profile_default(c->uid,c->fixed,c->kore,&c->extra,&c->length,&c->output)) code=503;
            break;
        case SHOP: {
            time_t now=time(NULL);
            if(!c->uid || c->uid!=user() || now<0 || profile_shop(c->uid,(uint32_t)(now/86400),c->kore,&c->extra,&c->length,&c->output)) code=503;
            break;
        }
        case KRYPT:
            if(!c->uid || c->uid!=user() || !(c->reader=krypt_begin(c->uid,c->kore,&c->length))) code=503;
            break;
        case REALTIME: {
            if (!c->uid || user()!=c->uid) { code=503; break; }
            int n=ws_handshake(&c->ws,c->buf,sizeof c->buf);
            if(n<0) { code=400; break; }
            probe_log("WebSocket 101\n");
            c->status=101; c->used=(size_t)n;
            return 0;
        }
        case AUTH:
            if(joined29() && active19(c->uid)) { code=503; break; }
            map(&a,2); pair(&a,"token","offline-auth-token-1"); pair(&a,"type","ps4"); break;
        case ACCESS:
            if (!c->uid) {
                probe_log("ACCESS no UID at accept\n"); code=503;
            } else if (user()!=c->uid) {
                probe_log("ACCESS UID changed\n"); code=503;
            } else if (joined29() && active19(c->uid)) code=503;
            else if (profile_open(c->uid)) code=503;
            else access_body(&a,c->uid,port);
            break;
        case RANKS73:
            if(!c->uid || c->uid!=user() || !active19(c->uid)) { code=503; break; }
            if(c->kore) { map(&a,2); str(&a,"body"); map(&a,1); str(&a,"response"); }
            emit(&a,0x50,0,NULL);
            if(c->kore) { str(&a,"metadata"); map(&a,1); pair(&a,"msg","ONLINE_RESULT_SUCCESS"); }
            break;
        case PROFILE_PUT:
            if (c->uid!=user() || !active19(c->uid)) code=503;
            else if (c->ag) map(&a,0);
            break;
        case LOGOUT: if(c->uid==user()) logout19(c->uid); /* fall through */
        case PUBLIC: if(c->ag) map(&a,0); break;
        default: code=404;
        }
    }
    reap23();
    if (a.failed) return -1;
    if(code!=200) close26(&c->output);
    int binary=a.n!=0 || c->extra || c->reader || c->output.sealed;
    if (!binary) { memcpy(a.b,"{}",2); a.n=2; }
    int n=snprintf(c->buf,sizeof c->buf,
        "HTTP/1.1 %d %s\r\nContent-Type: application/%s\r\nContent-Length: %u\r\nConnection: close\r\n\r\n",
        code,code==200?"OK":"Error",binary?"x-ag-binary":"json",(unsigned)(a.n+c->length));
    if (n<0 || (size_t)n+a.n>HEADER) return -1;
    memcpy(c->buf+n,a.b,a.n);
    c->used=(size_t)n+a.n;
    /* Request reception and response transmission have separate idle budgets.
       The poll timestamp can predate the entire SQLite transaction. */
    struct timespec ready56;
    if(clock_gettime(CLOCK_MONOTONIC,&ready56)==0) c->since=ready56.tv_sec;
    c->status=code;
    return 0;
}
static int again(void) { return errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR; }
static int step(struct conn *c,int fd,uint16_t port,time_t now) {
    if (c->status) {
        if ((c->output.sealed || c->route==KRYPT || c->extra || c->status==101 || (c->route==ACCESS && c->status==200)) && c->uid!=user()) return -1;
        if(c->output.sealed && c->sent==c->used) {
            if(read26(&c->output,c->buf,HEADER,&c->used)<0 || !c->used) return -1;
            c->sent=0;
        }
        if(c->reader && c->sent==c->used) {
            int last=krypt_read(c->reader,c->buf,HEADER,&c->used);
            if(last<0 || !c->used) return -1;
            c->sent=0;
            if(last) krypt_end(&c->reader);
        }
        if(c->extra && c->sent==c->used) {
            ssize_t sent=send(fd,c->extra+c->offset,c->length-c->offset,MSG_NOSIGNAL);
            if(sent<=0) return sent<0 && again()?0:-1;
            c->offset+=(size_t)sent;
            return c->offset==c->length?-1:0;
        }
        ssize_t n=send(fd,c->buf+c->sent,c->used-c->sent,MSG_NOSIGNAL);
        if (n<=0) return n<0 && again()?0:-1;
        c->sent+=(size_t)n;
        if(c->route==KRYPT || c->output.sealed) c->since=now;
        if (c->sent==c->used && c->status==101) {
            c->ws.last=c->since;
            return 0;
        }
        return c->sent==c->used && !c->extra && !c->reader && !c->output.remaining ? -1:0;
    }
    size_t off=c->parsed?0:c->used;
    size_t size=HEADER-off;
    if (c->parsed && c->left<size) size=c->left;
    ssize_t n=recv(fd,c->buf+off,size,0);
    if (n<=0) return n<0 && again()?0:-1;
    if (c->parsed) {
        if(c->body) {
            memcpy(c->body+c->received,c->buf,(size_t)n);
            c->received+=(size_t)n;
        }
        c->left-=(size_t)n;
    }
    else {
        c->used+=(size_t)n;
        c->buf[c->used]=0;
        char *end=strstr(c->buf,"\r\n\r\n");
        if (!end) return c->used==HEADER?reply(c,431,port):0;
        int code=parse(c,(size_t)(end-c->buf)+4);
        if (code) return reply(c,code,port);
    }
    return c->left?0:reply(c,0,port);
}
#include <sys/time.h>
static int net_step(const char *op,int rc) {
    (void)op;
    return rc;
}
/* Poll drives I/O. Bound the wait if readiness changes before the call. */
static int timeouts(int fd,int listener) {
    const struct timeval tv={.tv_sec=0,.tv_usec=100000};
    if (net_step(listener?"listener SO_RCVTIMEO":"client SO_RCVTIMEO",
                 setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv))<0) return -1;
    if (!listener && net_step("client SO_SNDTIMEO",
                 setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv))<0) return -1;
    return 0;
}
/* One caller-owned worker, fixed connection slots, bounded SQLite responses. */
int mk_serve(uint16_t port) {
    int fd=net_step("socket",socket(AF_INET,SOCK_STREAM,0));
    if (fd<0) return -1;
    struct sockaddr_in addr={0};
#ifdef __ORBIS__
    addr.sin_len=sizeof addr;
#endif
    addr.sin_family=AF_INET;
    addr.sin_addr.s_addr=htonl(0x7f000001);
    addr.sin_port=htons(port);
    int yes=1;
    if (timeouts(fd,1)<0 || net_step("SO_REUSEADDR",setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof yes))<0 ||
        net_step("bind",bind(fd,(struct sockaddr*)&addr,sizeof addr))<0 || net_step("listen",listen(fd,CLIENTS))<0) {
        close(fd); return -2;
    }
    if(profile_init()) { close(fd); return -6; }
    probe_log("READY loopback 8081\n");
    struct pollfd f[CLIENTS+1]={{fd,POLLIN,0}};
    for(int i=1;i<=CLIENTS;i++) f[i].fd=-1;
    int result=0;
    while (!__atomic_load_n(&stopping,__ATOMIC_ACQUIRE)) {
        int ready=poll(f,CLIENTS+1,100);
        if (ready<0 && errno==EINTR) continue;
        struct timespec ts;
        if (ready<0 || (f[0].revents&(POLLERR|POLLHUP|POLLNVAL)) ||
            clock_gettime(CLOCK_MONOTONIC,&ts)<0) { if(ready<0) net_step("poll",ready); result=-3; break; }
        int vacant=0;
        for (int i=1;i<=CLIENTS;i++) {
            struct conn *c=&slots[i-1];
            if (f[i].fd>=0) {
                short ev=f[i].revents;
                if (c->waiting) {
                    if(c->uid!=user() || (ev&(POLLERR|POLLNVAL|POLLHUP))) {
                        close(f[i].fd); f[i].fd=-1;
                    } else if(!krypt_busy() && !ahead(c)) {
                        c->since=ts.tv_sec;
                        if(reply(c,0,port)<0) { close(f[i].fd); f[i].fd=-1; }
                        else f[i].events=POLLOUT;
                        c->waiting=0;
                    }
                } else if (c->status==101 && c->sent==c->used) {
                    if (!c->uid || c->uid!=user() || ws_tick(&c->ws,f[i].fd,ev,ts.tv_sec)<0) {
                        close(f[i].fd); f[i].fd=-1;
                    } else f[i].events=c->ws.size?POLLOUT:POLLIN;
                } else if (((c->reader || c->output.sealed) && c->uid!=user()) || ts.tv_sec-c->since>=TTL || (ev&(POLLERR|POLLNVAL)) ||
                    ((ev&(POLLIN|POLLOUT|POLLHUP)) && step(c,f[i].fd,port,ts.tv_sec)<0)) {
                    close(f[i].fd); f[i].fd=-1;
                } else f[i].events=c->waiting?0:c->status?POLLOUT:POLLIN;
            }
            if(f[i].fd<0) { c->waiting=0; close26(&c->output); krypt_end(&c->reader); profile_free(c->body); c->body=NULL; profile_free(c->extra); c->extra=NULL; vacant=i; }
        }
        if (vacant && (f[0].revents&POLLIN)) {
            int client=accept(fd,NULL,NULL);
            if(client<0) { if(again() || errno==ECONNABORTED) continue; net_step("accept",client); result=-4; break; }
            if(timeouts(client,0)<0) { close(client); result=-5; break; }
            struct conn *c=&slots[vacant-1];
            memset(c,0,sizeof *c); c->output.slot=(unsigned)vacant; c->since=ts.tv_sec; c->uid=user();
            f[vacant]=(struct pollfd){client,POLLIN,0};
        }
        f[0].events=0;
        for(int i=1;i<=CLIENTS;i++) if(f[i].fd<0) f[0].events=POLLIN;
    }
    for(int i=0;i<=CLIENTS;i++) if(f[i].fd>=0) close(f[i].fd);
    for(int i=0;i<CLIENTS;i++) { slots[i].waiting=0; close26(&slots[i].output); krypt_end(&slots[i].reader); profile_free(slots[i].body); slots[i].body=NULL; profile_free(slots[i].extra); slots[i].extra=NULL; }
    profile_shutdown();
    return result;
}
