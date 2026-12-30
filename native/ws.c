#include "ws.h"
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <poll.h>
#include <errno.h>
#include "ws_sha.h"

int ws_handshake(struct ws *w,char *buf,size_t size) {
    static const char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    static const unsigned char guid[]="258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    if(!w->upgrade || strlen(w->key)!=24 || strcmp(w->key+22,"==")) return -1;
    for(int i=0;i<22;i++) if(!strchr(alphabet,w->key[i])) return -1;
    struct sha1_state s;
    unsigned char digest[21]={0};
    sha1_init(&s);
    sha1_process(&s,(const unsigned char *)w->key,24);
    sha1_process(&s,guid,sizeof guid-1);
    sha1_done(&s,digest);
    char accept[29];
    for(int i=0,j=0;i<21;i+=3) {
        unsigned n=((unsigned)digest[i]<<16)|(digest[i+1]<<8)|digest[i+2];
        for(int shift=18;shift>=0;shift-=6) accept[j++]=alphabet[(n>>shift)&63];
    }
    accept[27]='='; accept[28]=0;
    int n=snprintf(buf,size,"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n"
        "Connection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n%s\r\n",accept,
        w->protocol?"Sec-WebSocket-Protocol: hydra-realtime-protocol\r\n":"");
    return n>0 && (size_t)n<size?n:-1;
}
static int frame(struct ws *w,int opcode,const unsigned char *data,size_t n) {
    if(n>125 || w->size+2+n>sizeof w->out) return -1;
    w->out[w->size++]=(unsigned char)(128|opcode);
    w->out[w->size++]=(unsigned char)n;
    if(n) memcpy(w->out+w->size,data,n);
    w->size+=n;
    return 0;
}
static int finish(struct ws *w) {
    static const unsigned char auth[]={9,1,0,6,'l','o','c','a','l','1',0,0};
    w->have=0;
    if(w->opcode==8) {
        w->closing=1;
        return frame(w,8,NULL,0);
    }
    if(w->opcode==9) return frame(w,10,w->control,w->pos);
    if(w->opcode<8 && !w->fragmented && !w->auth) {
        w->auth=1;
        return frame(w,2,auth,sizeof auth);
    }
    return 0;
}
static int get_header(struct ws *w) {
    unsigned char *h=w->hdr;
    int last=!!(h[0]&128),op=h[0]&15;
    size_t n=h[1]&127;
    if((h[0]&112) || !(h[1]&128)) return -1;
    if(op>=8) {
        if(!last || n>125 || op>10 || (op==8 && n==1)) return -1;
    } else {
        if(op>2 || (!op)!=w->fragmented) return -1;
        w->fragmented=!last;
    }
    if(n>=126) {
        unsigned bytes=n==126?2:8;
        n=0;
        for(unsigned i=0;i<bytes;i++) n=n*256+h[2+i];
        if(n>1048576 || n<(bytes==2?126:65536)) return -1;
    }
    w->opcode=op; w->left=n; w->pos=0;
    memcpy(w->mask,h+w->have-4,4);
    return n?0:finish(w);
}
static int retry(ssize_t n) {
    return n<0 && (errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR)?0:-1;
}
int ws_tick(struct ws *w,int fd,short ev,time_t now) {
    if(ev&(POLLHUP|POLLERR|POLLNVAL)) return -1;
    if(now-w->last>=30 || (!w->auth && now-w->last>=10)) return -1;
    if(w->size) {
        if(!(ev&POLLOUT)) return 0;
        ssize_t n=send(fd,w->out+w->sent,w->size-w->sent,MSG_NOSIGNAL);
        if(n<=0) return retry(n);
        w->sent+=(size_t)n;
        if(w->sent==w->size) {
            if(w->closing) return -1;
            w->sent=w->size=0;
        }
        return 0;
    }
    if(!(ev&POLLIN)) {
        if(w->auth && now-w->last>=20) {
            w->last=now;
            frame(w,9,NULL,0);
            return frame(w,2,(const unsigned char *)"\x0c",1);
        }
        return 0;
    }
    unsigned char scratch[1024];
    size_t need=2;
    if(w->have>=2) {
        int tag=w->hdr[1]&127;
        need=6+(tag==126?2:tag==127?8:0);
    }
    size_t count=w->left ? (w->left>sizeof scratch?sizeof scratch:w->left):need-w->have;
    ssize_t n=recv(fd,w->left?scratch:w->hdr+w->have,count,0);
    if(n<=0) return retry(n);
    w->last=now;
    if(!w->left) {
        w->have+=(size_t)n;
        if (w->have==2 && !(w->hdr[1]&128)) return -1;
        return w->have==need && need>2 ? get_header(w):0;
    }
    if(w->opcode>=8) for(ssize_t i=0;i<n;i++) {
        w->control[w->pos]=scratch[i]^w->mask[w->pos%4];
        w->pos++;
    }
    w->left-=(size_t)n;
    return w->left?0:finish(w);
}
