extern void mk_user(int, unsigned);
extern void mk_count29(int);
extern int native_start(void), native_stop(void);
#include "loadout_bindings.h"
#include "offsets_cusa11379.h"
#include "storage.h"
#include <stddef.h>
#include "kernel_io.h"
#include <string.h>
#include <stdint.h>

#ifndef STATE_DIR
#define STATE_DIR "/data/mk11_offline"
#endif

static int load_status = STORAGE_ERROR;

#if MK_CAPTURE_ADDR != 0 && MK_PRESETS_OFFSET != 0 && MK_KRYPT_OFFSET != 0
int on_save(void) { if (load_status == STORAGE_ERROR) return -1; return -1; }
#endif
#if MK_RESTORE_ADDR != 0 && MK_PRESETS_OFFSET != 0 && MK_KRYPT_OFFSET != 0
int on_restore(void) {
    if ((load_status != STORAGE_OK && load_status != STORAGE_BACKUP) ||
        !MK_RESTORE_ADDR || !MK_PRESETS_OFFSET || !MK_KRYPT_OFFSET) return -1;
    return -1;
}
#endif
#ifndef MK11_ENABLE_OFFSETS_INI
#define MK11_ENABLE_OFFSETS_INI 1
#endif

static void boot_write(int fd,const char *text,size_t size) { (void)fd; (void)text; (void)size;
}

#include <orbis/libkernel.h>
#include <Detour.h>
extern void *Detour_DetourFunction64(Detour *,uint64_t,void *);
extern size_t Detour_GetInstructionSize(Detour *,uint64_t,size_t);

static uintptr_t image;
static unsigned setdisp_calls;

static int reserve(unsigned *c,unsigned lim) {
    unsigned k=__atomic_load_n(c,__ATOMIC_RELAXED);
    while(k<lim) {
        if(__atomic_compare_exchange_n(c,&k,k+1,0,__ATOMIC_RELAXED,__ATOMIC_RELAXED)) return 1;
    }
    return 0;
}

static char *append_int(char *p, int v) {
    char b[12]; int n=0; uint32_t uv;
    if(v<0){ *p++='-'; uv=(uint32_t)(-v); } else uv=(uint32_t)v;
    if(uv==0){ *p++='0'; return p; }
    while(uv){ b[n++]='0'+(uv%10); uv/=10; }
    while(n) *p++=b[--n];
    return p;
}

static void write_line(const char *line,size_t len) { (void)line; (void)len;
}

typedef struct {Detour d; int prot,active; size_t length;} Observer;
static Observer setdisp_o;
static Observer signedin_o;
static unsigned signedin_logged;
typedef int (*SignedInFn)(void*);
typedef void (*SetDispFn)(void*,int);

__attribute__((noinline)) static void setdisp_entry(void *self, int new_state) {
    if(0) {
        int prev = 0;
        if(self) prev = *(int*)((char*)self + 0x68);
        char line[96], *p=line;
        const char *t="diag_setdisp=1 prev="; while(*t) *p++=*t++;
        p=append_int(p, prev);
        const char *t2=" new="; while(*t2) *p++=*t2++;
        p=append_int(p, new_state);
        *p++='\n';
        write_line(line, (size_t)(p-line));
    }
    Detour_Stub(&setdisp_o.d, SetDispFn, self, new_state);
}

static unsigned factory_calls;
static Observer factory_o;
typedef void* (*FactoryFn)(void*, void*, void*);

__attribute__((noinline)) static void* factory_entry(void *a, void *b, void *c) {
    uintptr_t ra = (uintptr_t)__builtin_return_address(0);
    if(0) {
        char line[128], *p=line;
        const char *t="diag_enter_factory=1 rdi=0x"; while(*t) *p++=*t++;
        uintptr_t v=(uintptr_t)a;
        for(int sh=60; sh>=0; sh-=4) *p++="0123456789abcdef"[(v>>sh)&15u];
        const char *t2=" rsi=0x"; while(*t2) *p++=*t2++;
        v=(uintptr_t)b;
        for(int sh=60; sh>=0; sh-=4) *p++="0123456789abcdef"[(v>>sh)&15u];
        const char *t3=" rdx=0x"; while(*t3) *p++=*t3++;
        v=(uintptr_t)c;
        for(int sh=60; sh>=0; sh-=4) *p++="0123456789abcdef"[(v>>sh)&15u];
        const char *t4=" ra=0x"; while(*t4) *p++=*t4++;
        uintptr_t rv=(uintptr_t)ra;
        for(int sh=60; sh>=0; sh-=4) *p++="0123456789abcdef"[(rv>>sh)&15u];
        *p++='\n';
        write_line(line, (size_t)(p-line));
    }
    return Detour_Stub(&factory_o.d, FactoryFn, a, b, c);
}

static int signedin_entry(void *self) {
    if (0) {
        static const char msg[] = "diag_signedin_first=1\n";
        write_line(msg, sizeof msg - 1);
    }
    Detour_Stub(&signedin_o.d, SignedInFn, self);
    return 1;
}







static unsigned setready_calls, getportal_calls, ktcheck_calls;
static Observer setready_o, getportal_o, ktcheck_o;

static void setready_entry(void *self, void *a2, void *a3) {
    if (0) {
        char line[96]; char *q = line;
        const char *t = "diag_setready=1 self=0x"; while (*t) *q++ = *t++;
        uintptr_t v = (uintptr_t)self;
        for (int sh = 60; sh >= 0; sh -= 4) *q++ = "0123456789abcdef"[(v >> sh) & 15u];
        *q++ = '\n';
        write_line(line, (size_t)(q - line));
    }
    typedef void (*SetReadyFn)(void*, void*, void*);
    Detour_Stub(&setready_o.d, SetReadyFn, self, a2, a3);
}

static void *getportal_entry(void *self, const char *name) {
    typedef void *(*GetPortalFn)(void*, const char*);
    void *res = Detour_Stub(&getportal_o.d, GetPortalFn, self, name);
    if (0) {
        char line[160]; char *q = line;
        const char *t = "diag_getportal name="; while (*t) *q++ = *t++;
        if (name) {
            for (int i = 0; i < 40 && name[i]; i++) *q++ = name[i];
        } else {
            const char *nu = "(null)"; while (*nu) *q++ = *nu++;
        }
        const char *t2 = " ret=0x"; while (*t2) *q++ = *t2++;
        uintptr_t v = (uintptr_t)res;
        for (int sh = 60; sh >= 0; sh -= 4) *q++ = "0123456789abcdef"[(v >> sh) & 15u];
        *q++ = '\n';
        write_line(line, (size_t)(q - line));
    }
    return res;
}

static uint8_t ktcheck_entry(void *self) {
    typedef uint8_t (*KtCheckFn)(void*);
    uint8_t res = Detour_Stub(&ktcheck_o.d, KtCheckFn, self);
    if (0) {
        char line[96]; char *q = line;
        const char *t = "diag_ktcheck=1 ret="; while (*t) *q++ = *t++;
        *q++ = res ? '1' : '0';
        *q++ = '\n';
        write_line(line, (size_t)(q - line));
    }
    return 1; /* force KlassicTowers ready */
}

static unsigned clearready_calls;
static Observer clearready_o;
static void clearready_entry(void *self) {
    void *ra = __builtin_return_address(0);
    if (0) {
        char line[128]; char *q = line;
        const char *t = "diag_clearready=1 ra=0x"; while (*t) *q++ = *t++;
        uintptr_t v = (uintptr_t)ra - image;
        for (int sh = 28; sh >= 0; sh -= 4) *q++ = "0123456789abcdef"[(v >> sh) & 15u];
        *q++ = '\n';
        write_line(line, (size_t)(q - line));
    }
    typedef void (*ClearReadyFn)(void*);
    Detour_Stub(&clearready_o.d, ClearReadyFn, self);
}

static unsigned restr_cb_calls;
static Observer restr_cb_o;
typedef void (*RestrCbFn)(void*, void*);
static void restr_cb_entry(void *self, void *res) {
    int err = res ? *(int*)((char*)res + 0x08) : -1;
    uint32_t f50 = res ? *(uint32_t*)((char*)res + 0x58) : 0;
    uint32_t f80 = res ? *(uint32_t*)((char*)res + 0x88) : 0;
    uint8_t  b93 = res ? *(uint8_t*)((char*)res + 0x93) : 0;
    if (0) {
        char line[128], *q = line;
        const char *t1 = "diag_restr_cb=1 err=0x"; while (*t1) *q++ = *t1++;
        uint32_t ue = (uint32_t)err;
        for (int sh = 28; sh >= 0; sh -= 4) *q++ = "0123456789abcdef"[(ue >> sh) & 15u];
        const char *t2 = " f58="; while (*t2) *q++ = *t2++;
        q = append_int(q, (int)f50);
        const char *t3 = " f88="; while (*t3) *q++ = *t3++;
        q = append_int(q, (int)f80);
        const char *t4 = " b93="; while (*t4) *q++ = *t4++;
        q = append_int(q, (int)b93);
        *q++ = '\n';
        write_line(line, (size_t)(q - line));
    }
    if (res && err < 0) {
        *(int*)((char*)res + 0x08) = 0;
        *(uint8_t*)((char*)res + 0x48) = 0;
        *(int*)((char*)res + 0x58) = 0;
        *(int*)((char*)res + 0x68) = 0;
        *(int*)((char*)res + 0x78) = 0;
        *(int*)((char*)res + 0x88) = 0;
        *(uint8_t*)((char*)res + 0x90) = 0;
        *(uint8_t*)((char*)res + 0x91) = 0;
        *(uint8_t*)((char*)res + 0x92) = 0;
        *(uint8_t*)((char*)res + 0x93) = 0;
        *(uint8_t*)((char*)res + 0x94) = 0;
        *(uint8_t*)((char*)res + 0x95) = 0;
    }
    Detour_Stub(&restr_cb_o.d, RestrCbFn, self, res);
}

static unsigned ui_pending_logged;
static Observer ui_pending_o;
static void ui_pending_entry(void *self) {
    *(volatile uint64_t *)((uintptr_t)self + 0x14d8) = 0;
    if (0) {
        static const char msg[] = "diag_ui_pending_hit=1 set=0\n";
        write_line(msg, sizeof msg - 1);
    }
}

static unsigned blockreason_logged;
static Observer blockreason_o;
static int blockreason_entry(void *self) {
    (void)self;
    if (0) {
        static const char msg[] = "diag_blockreason_hit=1 ret=7\n";
        write_line(msg, sizeof msg - 1);
    }
    return 7;
}

static unsigned restr_active_logged, restr_pending_logged, restr_age_logged;
static Observer restr_active_o, restr_pending_o, restr_age_o;
typedef uint8_t (*RestrFn)(void*);

static uint8_t restr_active_entry(void *self) {
    (void)self;
    if (0) {
        static const char msg[] = "diag_restr_active_hit=1\n";
        write_line(msg, sizeof msg - 1);
    }
    return 0;
}

static uint8_t restr_pending_entry(void *self) {
    (void)self;
    void *ra = __builtin_return_address(0);
    if (0) {
        char line[96]; char *q = line;
        const char *t = "diag_restr_pending_ra=0x"; while (*t) *q++ = *t++;
        uintptr_t v = (uintptr_t)ra - image;
        for (int sh = 28; sh >= 0; sh -= 4) *q++ = "0123456789abcdef"[(v >> sh) & 15u];
        *q++ = '\n';
        write_line(line, (size_t)(q - line));
    }
    return 0;
}

static uint8_t restr_age_entry(void *self) {
    if (0) {
        char line[96]; char *q = line;
        const char *t = "diag_restr_age_hit=1 self=0x"; while (*t) *q++ = *t++;
        uintptr_t v = (uintptr_t)self;
        for (int sh = 60; sh >= 0; sh -= 4) *q++ = "0123456789abcdef"[(v >> sh) & 15u];
        *q++ = '\n';
        write_line(line, (size_t)(q - line));
    }
    return 0;
}

static unsigned udv9_calls;
static Observer udv9_o;
typedef int (*UserDataV9Fn)(void*);

__attribute__((noinline)) static int udv9_entry(void *self) {
    int first = 0;
    if (first) {
        static const char msg[] = "diag_enter_userdata_v9=1\n";
        write_line(msg, sizeof msg - 1);
    }
    int r = Detour_Stub(&udv9_o.d, UserDataV9Fn, self);
    if (first) {
        char line[48], *p = line;
        const char *t = "diag_exit_userdata_v9="; while (*t) *p++ = *t++;
        p = append_int(p, r);
        *p++ = '\n';
        write_line(line, (size_t)(p - line));
    }
    return r;
}

static unsigned waiteth_calls;
static Observer waiteth_o;
typedef void (*VoidSelfFn)(void*);

__attribute__((noinline)) static void waiteth_entry(void *self) {
    if (0) {
        static const char msg[] = "diag_enter_waiteth=1\n";
        write_line(msg, sizeof msg - 1);
    }
    Detour_Stub(&waiteth_o.d, VoidSelfFn, self);
}

static unsigned envdisc_calls;
static Observer envdisc_o;

__attribute__((noinline)) static void envdisc_entry(void *self) {
    if (0) {
        static const char msg[] = "diag_enter_envdisc=1\n";
        write_line(msg, sizeof msg - 1);
    }
    Detour_Stub(&envdisc_o.d, VoidSelfFn, self);
}

static Observer poll_o;
#include "diagnostics/dual29.h"
extern int foreground44(int *);
static unsigned signin_sent;
static int owner29;
typedef void (*PollFn)(void*);
typedef void (*StatusCbFn)(int, int, void*);

__attribute__((noinline)) static void poll_entry(void *mgr) {
    Detour_Stub(&poll_o.d, PollFn, mgr);
    if (!mgr) { mk_user(0,0); return; }
    int ucnt = *(int*)((char*)mgr + 0x10);
    void *arr = *(void**)((char*)mgr + 0x08);
    if (ucnt <= 0 || !arr) { mk_user(0,0); return; }
    if(ucnt>4) { mk_user(0,0); return; }
    struct pad29 pads[4]={0};
    for(int i=0;i<ucnt;i++) {
        void *usr=((void**)arr)[2*i+1];
        if(!usr) continue;
    int st = *(int*)((char*)usr + 0x3c);
    int uid = *(int*)((char*)usr + 0x90);
        if(uid>0) pads[i]=(struct pad29){uid,st};
    }
    int foreground=0;
    if(!owner29 && ucnt>1 && foreground44(&foreground)!=0) foreground=0;
    int selected=primary29(&owner29,pads,ucnt,foreground);
    mk_count29(ucnt);
    if(selected<0) { mk_user(0,0); return; }
    int uid=pads[selected].uid,st=pads[selected].state;
    mk_user(st,(unsigned)uid);
    if (st == 2 && reserve(&signin_sent, 1)) {
        ((StatusCbFn)(image + 0x2bbf700))(uid, 2, mgr);
        static const char msg[] = "diag_sent_signin_cb=1\n";
        write_line(msg, sizeof msg - 1);
    }
}

static unsigned envcb_calls;
static Observer envcb_o;
typedef void (*EnvCbFn)(void*, void*);

__attribute__((noinline)) static void envcb_entry(void *self, void *res) {
    int err = res ? *(int*)((char*)res + 0x08) : -1;
    int env = res ? *(int*)((char*)res + 0x48) : -1;
    void *uh = res ? *(void**)((char*)res + 0x18) : NULL;
    void *cli = self ? *(void**)((char*)self + 0x08) : NULL;
    if (0) {
        char line[128], *q = line;
        const char *t1 = "diag_envcb=1 err=0x"; while (*t1) *q++ = *t1++;
        uint32_t ue = (uint32_t)err;
        for (int sh = 28; sh >= 0; sh -= 4) *q++ = "0123456789abcdef"[(ue >> sh) & 15u];
        const char *t2 = " env="; while (*t2) *q++ = *t2++;
        q = append_int(q, env);
        const char *t3 = " uh=0x"; while (*t3) *q++ = *t3++;
        uintptr_t v = (uintptr_t)uh;
        for (int sh = 60; sh >= 0; sh -= 4) *q++ = "0123456789abcdef"[(v >> sh) & 15u];
        *q++ = '\n';
        write_line(line, (size_t)(q - line));
    }
    if (res && err < 0) {
        if (!uh && cli) {
            uh = *(void**)((char*)cli + 0x50);
            if (uh) {
                __atomic_fetch_add((int*)((char*)uh + 8), 1, __ATOMIC_RELAXED);
                *(void**)((char*)res + 0x18) = uh;
            }
        }
        if (uh) {
            *(int*)((char*)res + 0x08) = 0;
            *(int*)((char*)res + 0x48) = 0;
            if (envcb_calls <= 2) {
                static const char msg[] = "diag_envcb_fixed=1\n";
                write_line(msg, sizeof msg - 1);
            }
        }
    }
    Detour_Stub(&envcb_o.d, EnvCbFn, self, res);
}

static unsigned endpoints_calls;
static Observer endpoints_o;
typedef uintptr_t (*EndpointsFn)(void*, void*, int);

__attribute__((noinline)) static uintptr_t endpoints_entry(void *a, void *b, int env) {
    if (image) {
        char *cmd = (char*)(image + 0x5228490);
        size_t len = 0;
        while (len < 0x700 && cmd[len]) len++;
        static const char kv[] = " NRS_HYDRA_URL=http://127.0.0.1:8081 ";
        int has = 0;
        for (size_t i = 0; i + 14 <= len; i++) {
            if (memcmp(cmd + i, "NRS_HYDRA_URL=", 14) == 0) { has = 1; break; }
        }
        int injected = 0;
        if (!has && len + sizeof kv < 0x780) {
            memcpy(cmd + len, kv, sizeof kv);
            injected = 1;
        }
        if (0) {
            char line[96], *q = line;
            const char *t = "diag_enter_endpoints=1 env="; while (*t) *q++ = *t++;
            q = append_int(q, env);
            const char *t2 = " cmdlen="; while (*t2) *q++ = *t2++;
            q = append_int(q, (int)len);
            const char *t3 = " inj="; while (*t3) *q++ = *t3++;
            q = append_int(q, injected);
            *q++ = '\n';
            write_line(line, (size_t)(q - line));
        }
    }
    return Detour_Stub(&endpoints_o.d, EndpointsFn, a, b, env);
}

static unsigned envcfg_calls;
static Observer envcfg_o;

__attribute__((noinline)) static void envcfg_entry(void *self) {
    if (0) {
        static const char msg[] = "diag_enter_envcfg=1\n";
        write_line(msg, sizeof msg - 1);
    }
    Detour_Stub(&envcfg_o.d, VoidSelfFn, self);
}

static unsigned startup_calls;
static Observer startup_o;
typedef void (*TwoPtrFn)(void*, void*);

__attribute__((noinline)) static void startup_entry(void *client, void *ev) {
    if (0) {
        static const char msg[] = "diag_enter_startup_hydra=1\n";
        write_line(msg, sizeof msg - 1);
    }
    Detour_Stub(&startup_o.d, TwoPtrFn, client, ev);
}

static unsigned np_gate_calls;
static Observer np_gate_o;
typedef void (*NpGateFn)(void*, void*, void*, void*);

__attribute__((noinline)) static void np_gate_entry(void *out, void *cmd, void *uh, void *arg4) {
    Detour_Stub(&np_gate_o.d, NpGateFn, out, cmd, uh, arg4);
    if (!out) return;
    int err = *(int*)((char*)out + 0x08);
    int env = *(int*)((char*)out + 0x48);
    int toklen = *(int*)((char*)out + 0x58);
    if (0) {
        char line[128], *q = line;
        const char *t1 = "diag_npgate=1 err=0x"; while (*t1) *q++ = *t1++;
        uint32_t ue = (uint32_t)err;
        for (int sh = 28; sh >= 0; sh -= 4) *q++ = "0123456789abcdef"[(ue >> sh) & 15u];
        const char *t2 = " env=0x"; while (*t2) *q++ = *t2++;
        uint32_t uenv = (uint32_t)env;
        for (int sh = 28; sh >= 0; sh -= 4) *q++ = "0123456789abcdef"[(uenv >> sh) & 15u];
        const char *t3 = " toklen="; while (*t3) *q++ = *t3++;
        q = append_int(q, toklen);
        *q++ = '\n';
        write_line(line, (size_t)(q - line));
    }
    if (err < 0) {
        *(int*)((char*)out + 0x08) = 0;
        *(int*)((char*)out + 0x48) = 0x100;
        *(int*)((char*)out + 0x58) = 0;
    }
}

static unsigned authcb_calls;
static Observer authcb_o;

__attribute__((noinline)) static void authcb_entry(void *self, void *res) {
    int err = res ? *(int*)((char*)res + 0x08) : -1;
    void *cred = res ? *(void**)((char*)res + 0x48) : NULL;
    if (0) {
        char line[128], *q = line;
        const char *t1 = "diag_authcb=1 err=0x"; while (*t1) *q++ = *t1++;
        uint32_t ue = (uint32_t)err;
        for (int sh = 28; sh >= 0; sh -= 4) *q++ = "0123456789abcdef"[(ue >> sh) & 15u];
        const char *t2 = " cred=0x"; while (*t2) *q++ = *t2++;
        uintptr_t v = (uintptr_t)cred;
        for (int sh = 60; sh >= 0; sh -= 4) *q++ = "0123456789abcdef"[(v >> sh) & 15u];
        *q++ = '\n';
        write_line(line, (size_t)(q - line));
    }
    Detour_Stub(&authcb_o.d, EnvCbFn, self, res);
}


static char *append_hex64(char *p, uintptr_t v) {
    *p++ = '0'; *p++ = 'x';
    for (int sh = 60; sh >= 0; sh -= 4) *p++ = "0123456789abcdef"[(v >> sh) & 15u];
    return p;
}

static char *append_str(char *p, const char *s) {
    while (*s) *p++ = *s++;
    return p;
}

static unsigned resp_calls;
static Observer resp_o;

__attribute__((noinline)) static void resp_entry(void *cli, void *resp) {
    void *rt = cli ? *(void**)((char*)cli + 0x478) : NULL;
    void *cfg = cli ? *(void**)((char*)cli + 0x550) : NULL;
    void *acct = cli ? *(void**)((char*)cli + 0x520) : NULL;
    int st = cli ? *(int*)((char*)cli + 0x370) : -1;
    Detour_Stub(&resp_o.d, TwoPtrFn, cli, resp);
    void *rt2 = cli ? *(void**)((char*)cli + 0x478) : NULL;
    void *cfg2 = cli ? *(void**)((char*)cli + 0x550) : NULL;
    void *acct2 = cli ? *(void**)((char*)cli + 0x520) : NULL;
    int st2 = cli ? *(int*)((char*)cli + 0x370) : -1;
    if (0) {
        char line[192], *q = line;
        q = append_str(q, "diag_resp=1 st="); q = append_int(q, st);
        q = append_str(q, "->"); q = append_int(q, st2);
        q = append_str(q, " rt="); q = append_hex64(q, (uintptr_t)(rt2 ? rt2 : rt));
        q = append_str(q, " cfg="); q = append_hex64(q, (uintptr_t)(cfg2 ? cfg2 : cfg));
        q = append_str(q, " acct="); q = append_hex64(q, (uintptr_t)(acct2 ? acct2 : acct));
        *q++ = '\n';
        write_line(line, (size_t)(q - line));
    }
}

static unsigned rt_conn_calls;
static Observer rt_conn_o;

__attribute__((noinline)) static void rt_conn_entry(void *rt) {
    void *cli = rt ? *(void**)((char*)rt + 0x98) : NULL;
    void *cfg = cli ? *(void**)((char*)cli + 0x550) : NULL;
    void *acct = cli ? *(void**)((char*)cli + 0x520) : NULL;
    void *rt_srv = cfg ? *(void**)((char*)cfg + 0x10) : NULL;
    int en = rt_srv ? (int)(*(unsigned char*)((char*)rt_srv + 0x10)) : -1;
    int ncl = rt_srv ? (int)((*(uintptr_t*)((char*)rt_srv + 0x28) - *(uintptr_t*)((char*)rt_srv + 0x20)) >> 3) : -1;
    if (0) {
        char line[192], *q = line;
        q = append_str(q, "diag_rt_conn=1 cli="); q = append_hex64(q, (uintptr_t)cli);
        q = append_str(q, " cfg="); q = append_hex64(q, (uintptr_t)cfg);
        q = append_str(q, " acct="); q = append_hex64(q, (uintptr_t)acct);
        q = append_str(q, " en="); q = append_int(q, en);
        q = append_str(q, " ncl="); q = append_int(q, ncl);
        *q++ = '\n';
        write_line(line, (size_t)(q - line));
    }
    Detour_Stub(&rt_conn_o.d, VoidSelfFn, rt);
}

static unsigned rt_start_calls;
static Observer rt_start_o;

__attribute__((noinline)) static void rt_start_entry(void *rt, void *cl) {
    int nnode = cl ? (int)((*(uintptr_t*)((char*)cl + 0x40) - *(uintptr_t*)((char*)cl + 0x38)) >> 3) : -1;
    if (0) {
        char line[128], *q = line;
        q = append_str(q, "diag_rt_start=1 cl="); q = append_hex64(q, (uintptr_t)cl);
        q = append_str(q, " nnode="); q = append_int(q, nnode);
        *q++ = '\n';
        write_line(line, (size_t)(q - line));
    }
    Detour_Stub(&rt_start_o.d, TwoPtrFn, rt, cl);
}

static unsigned rt_mgr_calls;
static Observer rt_mgr_o;
typedef void (*RtMgrFn)(void*, void*, int);

__attribute__((noinline)) static void rt_mgr_entry(void *mgr, void *node, int delay) {
    if (0) {
        char line[128], *q = line;
        q = append_str(q, "diag_rt_mgr=1 node="); q = append_hex64(q, (uintptr_t)node);
        q = append_str(q, " delay="); q = append_int(q, delay);
        *q++ = '\n';
        write_line(line, (size_t)(q - line));
    }
    Detour_Stub(&rt_mgr_o.d, RtMgrFn, mgr, node, delay);
}

static unsigned lws_tick_calls;
static Observer lws_tick_o;

__attribute__((noinline)) static void lws_tick_entry(void *self) {
    Detour_Stub(&lws_tick_o.d, VoidSelfFn, self);
}

static unsigned lws_ctx_calls;
static Observer lws_ctx_o;
typedef void* (*PtrOneFn)(void*);

__attribute__((noinline)) static void* lws_ctx_entry(void *info) {
    void *res = Detour_Stub(&lws_ctx_o.d, PtrOneFn, info);
    if (0) {
        char line[96], *q = line;
        q = append_str(q, "diag_lws_ctx=1 res="); q = append_hex64(q, (uintptr_t)res);
        *q++ = '\n';
        write_line(line, (size_t)(q - line));
    }
    return res;
}

static unsigned lws_work_calls;
static Observer lws_work_o;

__attribute__((noinline)) static void lws_work_entry(void *w) {
    if (0) {
        void *ctx = w ? *(void**)((char*)w + 0x30) : NULL;
        const char *addr = w ? *(const char**)((char*)w + 0x38) : NULL;
        int port = w ? *(int*)((char*)w + 0x40) : -1;
        int ssl = w ? *(int*)((char*)w + 0x44) : -1;
        char line[192], *q = line;
        q = append_str(q, "diag_lws_work=1 ctx="); q = append_hex64(q, (uintptr_t)ctx);
        q = append_str(q, " port="); q = append_int(q, port);
        q = append_str(q, " ssl="); q = append_int(q, ssl);
        q = append_str(q, " addr=");
        if (addr) {
            for (int i = 0; i < 31 && addr[i]; i++) *q++ = addr[i];
        } else {
            q = append_str(q, "NULL");
        }
        *q++ = '\n';
        write_line(line, (size_t)(q - line));
    }
    Detour_Stub(&lws_work_o.d, VoidSelfFn, w);
}

static void install_one(Observer *o,uintptr_t offset,const unsigned char *sig,size_t n,void *fn){
    void *lo=0,*hi=0;
    uintptr_t a=image+offset;
    if(!image || sceKernelQueryMemoryProtection((void*)a,&lo,&hi,&o->prot) ||
       (o->prot&5)!=5 || (uintptr_t)lo>a || (uintptr_t)hi<a+n ||
       memcmp((void*)a,sig,n)) return;
    Detour_Construct(&o->d,DetourMode_x64);
    if(Detour_GetInstructionSize(&o->d,a,14)!=n || sceKernelMprotect((void*)a,n,7)) return;
    o->length=n;
    o->active=Detour_DetourFunction64(&o->d,a,fn)!=0;
    sceKernelMprotect((void*)a,n,o->prot);
}

static void remove_one(Observer *o){
    if(!o->active) return;
    Detour_RestoreFunction(&o->d);
    sceKernelMprotect(o->d.FunctionPtr,o->length,o->prot);
    o->active=0;
}


struct fb_sigaction {
    void (*sa_handler)(int, void *, void *);
    int sa_flags;
    uint32_t sa_mask[4];
};

static long fb_syscall3(long num, long a1, long a2, long a3) {
    long ret;
    unsigned char err = 0;
    __asm__ volatile(
        "syscall\n\t"
        "setc %1"
        : "=a"(ret), "=q"(err)
        : "0"(num), "D"(a1), "S"(a2), "d"(a3)
        : "rcx", "r11", "memory"
    );
    return err ? -ret : ret;
}

static void crash_handler(int sig, void *si, void *uc) {
    char line[128];
    char *q = line;
    const char *t = "diag_CRASH sig="; while (*t) *q++ = *t++;
    q = append_int(q, sig);
    const char *t2 = " si_addr=0x"; while (*t2) *q++ = *t2++;
    uintptr_t addr = si ? *(uintptr_t*)((char*)si + 0x18) : 0;
    for (int sh = 60; sh >= 0; sh -= 4) *q++ = "0123456789abcdef"[(addr >> sh) & 15u];
    *q++ = '\n';
    write_line(line, (size_t)(q - line));

    if (uc && image) {
        uintptr_t *u = (uintptr_t *)uc;
        for (int i = 0; i < 48; i++) {
            uintptr_t v = u[i];
            if (v >= image && v < image + 0x4a00000) {
                q = line;
                const char *u1 = "diag_CRASH_UC idx="; while (*u1) *q++ = *u1++;
                q = append_int(q, i);
                const char *u2 = " rva=0x"; while (*u2) *q++ = *u2++;
                uintptr_t rva = v - image;
                for (int sh = 28; sh >= 0; sh -= 4) *q++ = "0123456789abcdef"[(rva >> sh) & 15u];
                *q++ = '\n';
                write_line(line, (size_t)(q - line));
            }
        }
    }
    uintptr_t sp_anchor = 0;
    uintptr_t *sp = &sp_anchor;
    if (image) {
        int found = 0;
        for (int i = 0; i < 256 && found < 20; i++) {
            uintptr_t v = sp[i];
            if (v >= image && v < image + 0x4a00000) {
                q = line;
                const char *s1 = "diag_CRASH_STK off="; while (*s1) *q++ = *s1++;
                q = append_int(q, i);
                const char *s2 = " rva=0x"; while (*s2) *q++ = *s2++;
                uintptr_t rva = v - image;
                for (int sh = 28; sh >= 0; sh -= 4) *q++ = "0123456789abcdef"[(rva >> sh) & 15u];
                *q++ = '\n';
                write_line(line, (size_t)(q - line));
                found++;
            }
        }
    }
    struct fb_sigaction dfl = {0};
    fb_syscall3(416, sig, (long)&dfl, 0);
}

static void install_crash_trap(int fd) {
    struct fb_sigaction sa = {0};
    sa.sa_handler = crash_handler;
    sa.sa_flags = 0x40; /* FreeBSD SA_SIGINFO */
    int r11 = (int)fb_syscall3(416, 11, (long)&sa, 0);
    int r10 = (int)fb_syscall3(416, 10, (long)&sa, 0);
    int r6  = (int)fb_syscall3(416, 6,  (long)&sa, 0);
    int r4  = (int)fb_syscall3(416, 4,  (long)&sa, 0);
    char b[64]; char *q = b;
    const char *t = "diag_trap_sa="; while (*t) *q++ = *t++;
    q = append_int(q, r11); *q++ = ',';
    q = append_int(q, r10); *q++ = ',';
    q = append_int(q, r6);  *q++ = ',';
    q = append_int(q, r4);  *q++ = '\n';
    boot_write(fd, b, (size_t)(q - b));
}


static Observer store_item_o;
typedef void* (*StoreItemFn)(void*, void*);

#include "r2_store.h"
#if R2_ENTER_RVA && R2_DOWNLOAD_RVA
#include "r2_refresh.h"
static Observer shop_enter_o;
typedef void (*ShopEnterFn)(void *, unsigned, void *);
static void shop_enter(void *driver, unsigned tab, void *context) {
    int *state = (int *)(image + R2_DOWNLOAD_RVA);
    void *lo=0, *hi=0;
    int prot=0;
    if (driver && !tab && !sceKernelQueryMemoryProtection(state,&lo,&hi,&prot)
        && (prot&3)==3 && (uintptr_t)lo <= (uintptr_t)state
        && (uintptr_t)hi >= (uintptr_t)(state+1)) {
        r2_refresh(tab,state);
    }
    Detour_Stub(&shop_enter_o.d,ShopEnterFn,driver,tab,context);
}
#endif
__attribute__((noinline)) static void* store_item_entry(void *out, void *slot) {
    struct restore35 restore=describe35(slot);
    void *result=Detour_Stub(&store_item_o.d, StoreItemFn, out, slot);
    finish35(slot,restore);
    return result;
}

static void install_diag(int fd) {
    static OrbisKernelModule ids[256];
    OrbisKernelModuleInfo info={0}; info.size=sizeof info;
    size_t count=0;
    if(!sceKernelGetModuleList(ids,256,&count)&&count&&!sceKernelGetModuleInfo(ids[0],&info))
        image=(uintptr_t)info.segmentInfo[0].address;

    static const unsigned char setdisp_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x54,0x53,
        0x48,0x83,0xec,0x20
    };
    install_one(&setdisp_o, 0x2867540, setdisp_sig, sizeof setdisp_sig, setdisp_entry);
    boot_write(fd, setdisp_o.active?"diag_hook_setdisp=1\n":"diag_hook_setdisp=0\n",
               sizeof("diag_hook_setdisp=1\n")-1);
    static const unsigned char signedin_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,
        0x41,0x55,0x41,0x54,0x53,0x48,0x83,0xec,0x28
    };
    install_one(&signedin_o, 0x2125750, signedin_sig, sizeof signedin_sig, signedin_entry);
    boot_write(fd, signedin_o.active?"diag_hook_signedin=1\n":"diag_hook_signedin=0\n",
               sizeof("diag_hook_signedin=1\n")-1);







    static const unsigned char setready_sig[] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x81, 0xec, 0xe8, 0x01, 0x00, 0x00
    };
    install_one(&setready_o, 0x2885a30, setready_sig, sizeof setready_sig, setready_entry);
    boot_write(fd, setready_o.active?"diag_hook_setready=1\n":"diag_hook_setready=0\n",
               sizeof("diag_hook_setready=1\n")-1);

    static const unsigned char getportal_sig[] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x41, 0x54, 0x53, 0x48, 0x89, 0xf3
    };
    install_one(&getportal_o, 0x2056240, getportal_sig, sizeof getportal_sig, getportal_entry);
    boot_write(fd, getportal_o.active?"diag_hook_getportal=1\n":"diag_hook_getportal=0\n",
               sizeof("diag_hook_getportal=1\n")-1);

    static const unsigned char ktcheck_sig[] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x20
    };
    install_one(&ktcheck_o, 0x1ede900, ktcheck_sig, sizeof ktcheck_sig, ktcheck_entry);
    boot_write(fd, ktcheck_o.active?"diag_hook_ktcheck=1\n":"diag_hook_ktcheck=0\n",
               sizeof("diag_hook_ktcheck=1\n")-1);

    static const unsigned char clearready_sig[] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x41, 0x55, 0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x78
    };
    install_one(&clearready_o, 0x288dc00, clearready_sig, sizeof clearready_sig, clearready_entry);
    boot_write(fd, clearready_o.active?"diag_hook_clearready=1\n":"diag_hook_clearready=0\n",
               sizeof("diag_hook_clearready=1\n")-1);

    static const unsigned char restr_cb_sig[] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x56, 0x53,
        0x83, 0x7e, 0x08, 0x00, 0x4c, 0x8b, 0x77, 0x08
    };
    install_one(&restr_cb_o, 0x2afb590, restr_cb_sig, sizeof restr_cb_sig, restr_cb_entry);
    boot_write(fd, restr_cb_o.active?"diag_hook_restr_cb=1\n":"diag_hook_restr_cb=0\n",
               sizeof("diag_hook_restr_cb=1\n")-1);

    static const unsigned char ui_pending_sig[] = {
        0x55, 0x48, 0x89, 0xe5, 0x53, 0x50, 0x48, 0x8b,
        0x47, 0x70, 0x48, 0x89, 0xfb, 0x48, 0x8b, 0x38
    };
    /* disabled: ui_pending_o */
    boot_write(fd, ui_pending_o.active?"diag_hook_ui_pending=1\n":"diag_hook_ui_pending=0\n",
               sizeof("diag_hook_ui_pending=1\n")-1);

    static const unsigned char blockreason_sig[] = {
        0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56,
        0x41, 0x54, 0x53, 0x48, 0x83, 0xec, 0x20
    };
    install_one(&blockreason_o, 0x1a61640, blockreason_sig, sizeof blockreason_sig, blockreason_entry);
    boot_write(fd, blockreason_o.active?"diag_hook_blockreason=1\n":"diag_hook_blockreason=0\n",
               sizeof("diag_hook_blockreason=1\n")-1);

    static const unsigned char restr_active_sig[]={ 0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x48, 0x83, 0xec, 0x38, 0x4c, 0x8b, 0x35, 0x4c, 0xfe, 0xb7, 0x02 };
    static const unsigned char restr_pending_sig[]={ 0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x48, 0x83, 0xec, 0x38, 0x4c, 0x8b, 0x35, 0x3c, 0xfd, 0xb7, 0x02 };
    static const unsigned char restr_age_sig[]={ 0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56, 0x53, 0x48, 0x83, 0xec, 0x38, 0x4c, 0x8b, 0x35, 0x2c, 0xfc, 0xb7, 0x02 };
    /* disabled for isolation: restr_active_o */
    boot_write(fd, restr_active_o.active?"diag_hook_restr_active=1\n":"diag_hook_restr_active=0\n",
               sizeof("diag_hook_restr_active=1\n")-1);
    /* disabled: restr_pending_o */
    boot_write(fd, restr_pending_o.active?"diag_hook_restr_pending=1\n":"diag_hook_restr_pending=0\n",
               sizeof("diag_hook_restr_pending=1\n")-1);
    /* disabled: restr_age_o */
    boot_write(fd, restr_age_o.active?"diag_hook_restr_age=1\n":"diag_hook_restr_age=0\n",
               sizeof("diag_hook_restr_age=1\n")-1);

    static const unsigned char factory_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x56,0x53,0x48,0x89,0xfb,0xbf,0x38,0x00,0x00,0x00
    };
    install_one(&factory_o, 0x28b3590, factory_sig, sizeof factory_sig, factory_entry);
    boot_write(fd, factory_o.active?"diag_hook_factory=1\n":"diag_hook_factory=0\n",
               sizeof("diag_hook_factory=1\n")-1);

    static const unsigned char udv9_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x83,0xec,0x78
    };
    install_one(&udv9_o, 0x2899f90, udv9_sig, sizeof udv9_sig, udv9_entry);
    boot_write(fd, udv9_o.active?"diag_hook_udv9=1\n":"diag_hook_udv9=0\n",
               sizeof("diag_hook_udv9=1\n")-1);

    static const unsigned char waiteth_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x50
    };
    install_one(&waiteth_o, 0x2867bd0, waiteth_sig, sizeof waiteth_sig, waiteth_entry);
    boot_write(fd, waiteth_o.active?"diag_hook_waiteth=1\n":"diag_hook_waiteth=0\n",
               sizeof("diag_hook_waiteth=1\n")-1);

    static const unsigned char envdisc_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x83,0xec,0x58
    };
    install_one(&envdisc_o, 0x286bdd0, envdisc_sig, sizeof envdisc_sig, envdisc_entry);
    boot_write(fd, envdisc_o.active?"diag_hook_envdisc=1\n":"diag_hook_envdisc=0\n",
               sizeof("diag_hook_envdisc=1\n")-1);

    static const unsigned char poll_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x83,0xec,0x78
    };
    install_one(&poll_o, 0x2ba50d0, poll_sig, sizeof poll_sig, poll_entry);
    boot_write(fd, poll_o.active?"diag_hook_poll=1\n":"diag_hook_poll=0\n",
               sizeof("diag_hook_poll=1\n")-1);

    static const unsigned char envcb_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x83,0xec,0x78
    };
    install_one(&envcb_o, 0x286c010, envcb_sig, sizeof envcb_sig, envcb_entry);
    boot_write(fd, envcb_o.active?"diag_hook_envcb=1\n":"diag_hook_envcb=0\n",
               sizeof("diag_hook_envcb=1\n")-1);

    static const unsigned char endpoints_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x81,0xec,0xa8,0x10,0x00,0x00
    };
    install_one(&endpoints_o, 0x2858580, endpoints_sig, sizeof endpoints_sig, endpoints_entry);
    boot_write(fd, endpoints_o.active?"diag_hook_endpoints=1\n":"diag_hook_endpoints=0\n",
               sizeof("diag_hook_endpoints=1\n")-1);

    static const unsigned char envcfg_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x83,0xec,0x58
    };
    install_one(&envcfg_o, 0x28689e0, envcfg_sig, sizeof envcfg_sig, envcfg_entry);
    boot_write(fd, envcfg_o.active?"diag_hook_envcfg=1\n":"diag_hook_envcfg=0\n",
               sizeof("diag_hook_envcfg=1\n")-1);

    static const unsigned char startup_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x81,0xec,0x18,0x03,0x00,0x00
    };
    install_one(&startup_o, 0x2871480, startup_sig, sizeof startup_sig, startup_entry);
    boot_write(fd, startup_o.active?"diag_hook_startup=1\n":"diag_hook_startup=0\n",
               sizeof("diag_hook_startup=1\n")-1);

    static const unsigned char np_gate_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x81,0xec,0xd8,0x00,0x00,0x00
    };
    install_one(&np_gate_o, 0x2b06fe0, np_gate_sig, sizeof np_gate_sig, np_gate_entry);
    boot_write(fd, np_gate_o.active?"diag_hook_npgate=1\n":"diag_hook_npgate=0\n",
               sizeof("diag_hook_npgate=1\n")-1);

    static const unsigned char authcb_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x83,0xec,0x78
    };
    install_one(&authcb_o, 0x286fe60, authcb_sig, sizeof authcb_sig, authcb_entry);
    boot_write(fd, authcb_o.active?"diag_hook_authcb=1\n":"diag_hook_authcb=0\n",
               sizeof("diag_hook_authcb=1\n")-1);


    static const unsigned char resp_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x83,0xec,0x68
    };
    install_one(&resp_o, 0x1329f00, resp_sig, sizeof resp_sig, resp_entry);
    boot_write(fd, resp_o.active?"diag_hook_resp=1\n":"diag_hook_resp=0\n",
               sizeof("diag_hook_resp=1\n")-1);

    static const unsigned char rt_conn_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x54,0x53,0x48,0x83,0xec,0x50
    };
    install_one(&rt_conn_o, 0x1381f20, rt_conn_sig, sizeof rt_conn_sig, rt_conn_entry);
    boot_write(fd, rt_conn_o.active?"diag_hook_rt_conn=1\n":"diag_hook_rt_conn=0\n",
               sizeof("diag_hook_rt_conn=1\n")-1);

    static const unsigned char rt_start_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x83,0xec,0x38
    };
    install_one(&rt_start_o, 0x1382430, rt_start_sig, sizeof rt_start_sig, rt_start_entry);
    boot_write(fd, rt_start_o.active?"diag_hook_rt_start=1\n":"diag_hook_rt_start=0\n",
               sizeof("diag_hook_rt_start=1\n")-1);

    static const unsigned char rt_mgr_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x56,0x53,0x48,0x85,0xf6,0xc6,0x87,0x82,0x00,0x00,0x00,0x01
    };
    install_one(&rt_mgr_o, 0x1392790, rt_mgr_sig, sizeof rt_mgr_sig, rt_mgr_entry);
    boot_write(fd, rt_mgr_o.active?"diag_hook_rt_mgr=1\n":"diag_hook_rt_mgr=0\n",
               sizeof("diag_hook_rt_mgr=1\n")-1);

    static const unsigned char lws_tick_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x54,0x53,0x48,0x83,0xec,0x30
    };
    install_one(&lws_tick_o, 0x13a32d0, lws_tick_sig, sizeof lws_tick_sig, lws_tick_entry);
    boot_write(fd, lws_tick_o.active?"diag_hook_lws_tick=1\n":"diag_hook_lws_tick=0\n",
               sizeof("diag_hook_lws_tick=1\n")-1);

    static const unsigned char lws_ctx_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x50
    };
    install_one(&lws_ctx_o, 0x142f830, lws_ctx_sig, sizeof lws_ctx_sig, lws_ctx_entry);
    boot_write(fd, lws_ctx_o.active?"diag_hook_lws_ctx=1\n":"diag_hook_lws_ctx=0\n",
               sizeof("diag_hook_lws_ctx=1\n")-1);

    static const unsigned char lws_work_sig[]={
        0x55,0x48,0x89,0xe5,0x41,0x56,0x53,0x48,0x83,0xe4,0xe0,0x48,0x81,0xec,0xc0,0x00,0x00,0x00
    };
    install_one(&lws_work_o, 0x1427be0, lws_work_sig, sizeof lws_work_sig, lws_work_entry);
    boot_write(fd, lws_work_o.active?"diag_hook_lws_work=1\n":"diag_hook_lws_work=0\n",
               sizeof("diag_hook_lws_work=1\n")-1);

    static const unsigned char store_item_sig[] = {
        0x55,0x48,0x89,0xe5,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x53,0x48,0x83,0xec,0x28
    };
    install_one(&store_item_o, 0x1bc1530, store_item_sig, sizeof store_item_sig, store_item_entry);
    boot_write(fd, store_item_o.active ? "diag_hook_store_item=1\n" : "diag_hook_store_item=0\n",
               sizeof("diag_hook_store_item=1\n") - 1);
#if R2_ENTER_RVA && R2_DOWNLOAD_RVA
    if (store_item_o.active && !memcmp((void *)(image + R2_ENTER_RVA),
        "\x55\x48\x89\xe5\x41\x57\x41\x56\x41\x55\x41\x54\x53\x48\x83\xec\x28\x48\x8b\x05\x08\xae\x82\x02\x49\x89\xd5\x49\x89\xff\x83\xfe\x01",33))
        install_one(&shop_enter_o, R2_ENTER_RVA, store_item_sig, sizeof store_item_sig, shop_enter);
#endif

}

static void log_bindings_status(int fd) {
    loadout_status_t s = loadout_validate_bindings();
    static char line[192];
    char *dst = line;
#define TEXT(str) do { memcpy(dst, str, sizeof(str)-1); dst += sizeof(str)-1; } while (0)
    TEXT("bindings_status offsets_set="); *dst++ = '0' + s.offsets_set;
    TEXT("/3 fields_set="); *dst++ = '0' + s.fields_set;
    TEXT("/8 align_ok="); *dst++ = '0' + s.align_ok;
    TEXT(" ctx_size=0x");
    for (int shift = 60; shift >= 0; shift -= 4) {
        if (shift && !(s.ctx_size >> shift)) continue;
        *dst++ = "0123456789abcdef"[(s.ctx_size >> shift) & 15u];
    }
    TEXT(" ability_count_set="); *dst++ = '0' + s.ability_count_set;
    TEXT(" bounds_ok="); *dst++ = '0' + s.bounds_ok;
    TEXT(" max_abilities=8\n");
#undef TEXT
    boot_write(fd, line, (size_t)(dst - line));
}

static void log_anchors(int fd) {
    static const char anchors[] =
        "anchor ref_file_off=0x32a89fb vaddr=0x32a49fb\n"
        "anchor ref_file_off=0x32a8aa7 vaddr=0x32a4aa7\n"
        "anchor ref_file_off=0x32a8b5a vaddr=0x32a4b5a\n"
        "anchor ref_file_off=0x32b94d9 vaddr=0x32b54d9\n"
        "anchor ref_file_off=0x32c3efd vaddr=0x32bfefd\n";
    boot_write(fd, anchors, sizeof anchors - 1);
}

#if MK11_ENABLE_SELFTEST_V2
static int trace_fd = -1;
void selftest_trace(const char *message) {
    if (trace_fd < 0 || !message) return;
    size_t n = 0; while (message[n]) ++n;
    boot_write(trace_fd, message, n);
}
static const char *selftest_v2(void) {
    if (loadout_bindings_ready()) return "selftest_v2=blocked_bindings\n";
    int rc = sceKernelMkdir(STATE_DIR "/selftest", 0777);
    if (rc) {
#ifdef __FreeBSD__
        if ((uint32_t)rc == 0x80020011u) return "selftest_v2=skipped_existing\n";
#else
        if (errno == EEXIST) return "selftest_v2=skipped_existing\n";
#endif
        return "selftest_v2=mkdir_error\n";
    }
    selftest_trace("v2:directory_ready\n");
    static loadout_preset_t p = {.fighter_id=9999, .variation_slot=0, .skin_id=1,
        .abilities={11,22,33,44}, .ability_count=4, .name="MKLD v2 test"};
    static loadout_preset_t loaded;
    p.skin_id = 1;
    selftest_trace("v2:mkld_first_save\n");
    if (loadout_store_save(&p) != STORAGE_OK) return "selftest_v2=mkld_save\n";
    if (loadout_store_load(9999,0,&loaded) != STORAGE_OK ||
        memcmp(&p,&loaded,sizeof p)) return "selftest_v2=mkld_read\n";
    p.skin_id = 2;
    if (loadout_store_save(&p) != STORAGE_OK) return "selftest_v2=mkld_replace\n";
    if (loadout_store_load(9999,0,&loaded) != STORAGE_OK ||
        memcmp(&p,&loaded,sizeof p)) return "selftest_v2=mkld_verify\n";
    selftest_trace("v2:mk11_begin\n");
    static OfflineState expected, actual;
    memset(&expected,0,sizeof expected);
    const KryptReward chest = {100,7,2}, object = {5,2,1};
    if (krypt_open(&expected.krypt,KRYPT_CHEST,31,chest) != KRYPT_OK)
        return "selftest_v2=chest\n";
    if (storage_save(&expected) != STORAGE_OK) return "selftest_v2=mk11_save\n";
    if (storage_load(&actual) != STORAGE_OK ||
        memcmp(&expected,&actual,sizeof actual)) return "selftest_v2=mk11_read\n";
    if (krypt_open(&expected.krypt,KRYPT_OBJECT,32,object) != KRYPT_OK ||
        expected.krypt.coins != 105 || expected.krypt.souls != 9 ||
        expected.krypt.hearts != 3) return "selftest_v2=object_reward\n";
    if (storage_save(&expected) != STORAGE_OK) return "selftest_v2=mk11_replace\n";
    if (storage_load(&actual) != STORAGE_OK ||
        memcmp(&expected,&actual,sizeof actual)) return "selftest_v2=mk11_verify\n";
    if (krypt_open(&actual.krypt,KRYPT_CHEST,31,chest) != KRYPT_ALREADY_OPEN ||
        memcmp(&expected,&actual,sizeof actual)) return "selftest_v2=chest_repeat\n";
    if (krypt_open(&actual.krypt,KRYPT_OBJECT,32,object) != KRYPT_ALREADY_OPEN ||
        memcmp(&expected,&actual,sizeof actual)) return "selftest_v2=object_repeat\n";
    return "selftest_v2=ok\n";
}
#endif

#if defined(__x86_64__)
__attribute__((force_align_arg_pointer))
#endif
int module_start(size_t args, const void *argp) {
    (void)args; (void)argp;
    sceKernelMkdir(STATE_DIR, 0777);
#if MK11_ENABLE_OFFSETS_INI
    (void)loadout_load_offsets();
#endif
    if (native_start()) return 0;
    install_diag(-1);
    return 0;
}

int module_stop(size_t args, const void *argp) {
    if (native_stop()) return -1;
    (void)args; (void)argp;
    remove_one(&setdisp_o);
    remove_one(&factory_o);
    remove_one(&signedin_o);
    remove_one(&setready_o);
    remove_one(&getportal_o);
    remove_one(&ktcheck_o);
    remove_one(&clearready_o);
    remove_one(&restr_cb_o);
    remove_one(&ui_pending_o);
    remove_one(&blockreason_o);
    remove_one(&restr_active_o);
    remove_one(&restr_pending_o);
    remove_one(&restr_age_o);

    remove_one(&udv9_o);
    remove_one(&waiteth_o);
    remove_one(&envdisc_o);
    remove_one(&poll_o);
    remove_one(&envcb_o);
    remove_one(&endpoints_o);
    remove_one(&envcfg_o);
    remove_one(&startup_o);
    remove_one(&np_gate_o);
    remove_one(&authcb_o);
    remove_one(&resp_o);
    remove_one(&rt_conn_o);
    remove_one(&rt_start_o);
    remove_one(&rt_mgr_o);
    remove_one(&lws_tick_o);
    remove_one(&lws_ctx_o);
    remove_one(&lws_work_o);
#if R2_ENTER_RVA && R2_DOWNLOAD_RVA
    remove_one(&shop_enter_o);
#endif
    remove_one(&store_item_o);
    load_status = STORAGE_ERROR;
    return 0;
}
