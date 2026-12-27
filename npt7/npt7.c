// SPDX-License-Identifier: MIT
// npt7.dll lets Neptune's Direct3D driver (npt7umd.dll) run on plain Windows 7, over this branch's kernel driver. Windows loads it as the
// display driver.
// 1. WaitOnAddress and its wake calls, which Windows 7 lacks.
// 2. The D3DKMT calls Neptune looks up by name: its private structures are translated to this kernel driver's, and its Windows 8 "signal
//    an event when done" becomes waiting for the device to go idle.
#include <windows.h>
#include <string.h>
typedef LONG NT;
typedef unsigned U;
typedef unsigned long long Q;
#ifdef _WIN64
#define LAYOUT64(c, m)                                                                                                                     \
    _Static_assert(c, m) // the known 64-bit offsets; the 32-bit build gets the same structures from the same declarations
#else
#define LAYOUT64(c, m) _Static_assert(1, m)
#endif
#pragma pack(push, 1)
typedef struct {
    USHORT type, len;
    union {
        UCHAR b[256];
        U u[64];
    } d;
} ESC; // both sides: 4 bytes, then the request
typedef struct {
    U h, id, blob, created, valid, info[12], mem;
    Q blob_id, size, va, cookie;
} NRES; // UTM VIOGPU_RES_INFO_REQ
typedef struct {
    U h;
    Q off, size, va;
    U info;
} VMAP; // Venera VIOGPU_RES_MAP_BLOB_REQ
typedef struct {
    U opt[10];
    Q size, blob_id;
    U mem, flags, stride, scan;
} VALLOC; // Venera VIOGPU_CREATE_ALLOCATION_EXCHANGE
#pragma pack(pop)
typedef struct {
    Q iam;
    U flags;
    Q caps;
    LUID luid;
    Q hostmem;
} INFO;
typedef struct {
    U hAdapter, hDevice;
    int Type;
    U Flags;
    void *p;
    U n, hContext;
} KESC;
typedef struct {
    U hAdapter;
    int Type;
    void *p;
    U n;
} KQAI;
typedef struct {
    U hDevice, node, aff, flags;
    void *p;
    U n;
    int hint;
    U hContext;
    UCHAR *cmd;
    U cmdsize;
} KCTX;
typedef struct {
    U hDevice, hRes, hShare;
    void *rt;
    U rtn;
    void *p;
    U n, num;
    void *info;
    U flags;
    void *hrt;
} KALLOC;
typedef struct {
    U h;
    void *sys;
    void *p;
    U n, vidpn, flags;
} KAI;
typedef struct {
    U ctx, off, len, allocs, patches;
    UCHAR *cmd;
} KREN;
typedef struct {
    U ctx, n, h[32], flags, bn, b[64];
    union {
        HANDLE ev;
        Q r[8];
    } u;
} KSIG;
typedef struct {
    U dev;
    int type;
    U flags;
    union {
        HANDLE ev;
        Q r[8];
    } u;
    U share, pad, h, pad2;
} KSYN;
LAYOUT64(sizeof(NRES) == 4 * 18 + 32 && __builtin_offsetof(KCTX, hint) == 28 && __builtin_offsetof(KCTX, cmd) == 40 &&
             __builtin_offsetof(KALLOC, p) == 32 && __builtin_offsetof(KALLOC, info) == 48,
         "layout");
LAYOUT64(__builtin_offsetof(KAI, p) == 16 && __builtin_offsetof(KREN, cmd) == 24 && __builtin_offsetof(KSIG, flags) == 136 &&
             __builtin_offsetof(KSIG, u) == 400 && __builtin_offsetof(KSYN, u) == 16 && __builtin_offsetof(KSYN, h) == 88 &&
             sizeof(KSYN) == 96,
         "layout");
static HMODULE gdi;
static SRWLOCK lk = SRWLOCK_INIT;
#define F(name)                                                                                                                            \
    ({                                                                                                                                     \
        static NT(WINAPI * f)(void *);                                                                                                     \
        if (!f)                                                                                                                            \
            f = (void *)GetProcAddress(gdi, "D3DKMT" #name);                                                                               \
        f;                                                                                                                                 \
    })
#define PASS(name)                                                                                                                         \
    NT WINAPI D3DKMT##name(void *a) {                                                                                                      \
        NT s = F(name)(a);                                                                                                                 \
        return s;                                                                                                                          \
    }
PASS(CloseAdapter)
PASS(CreateDevice) PASS(DestroyDevice) PASS(DestroyContext) PASS(DestroyAllocation) PASS(Lock) PASS(Unlock) PASS(OpenAdapterFromHdc)
    PASS(DestroySynchronizationObject)

        NT WINAPI D3DKMTQueryAdapterInfo(KQAI *a) {
    if (a->Type != 0) {
        NT s = F(QueryAdapterInfo)(a);
        return s;
    }
    INFO i;
    memset(&i, 0, sizeof i);
    KQAI q = *a;
    q.p = &i;
    q.n = sizeof i;
    NT s = F(QueryAdapterInfo)(&q);
    if (s >= 0) {
        INFO *o = a->p;
        o->iam = i.iam;
        o->flags = (i.flags & 1) | ((i.flags >> 2 & i.flags >> 3 & 1) << 1);
        o->caps = i.caps;
        if (a->n >= 32)
            o->luid = i.luid;
    }
    return s;
}

static NT esc(const KESC *a, ESC *e, U len) {
    KESC k = *a;
    e->len = len;
    k.p = e;
    k.n = sizeof *e;
    return F(Escape)(&k);
}
NT WINAPI D3DKMTEscape(KESC *a) {
    ESC *n = a->p, v;
    NT s;
    memset(&v, 0, sizeof v);
    v.type = n->type;
    switch (n->type) {
    case 2:
        memcpy(v.d.b, n->d.b, 20);
        s = esc(a, &v, 20);
        return s;
    case 0x200:
        v.d.u[0] = n->d.u[0];
        s = esc(a, &v, 4);
        return s;
    case 0x100: {
        NRES *r = (NRES *)n->d.b;
        v.d.u[0] = r->h;
        s = esc(a, &v, 8);
        if (s < 0) {
            return s;
        }
        r->id = v.d.u[1];
        r->blob = r->created = 1;
        r->va = 0;
        memset(&v, 0, sizeof v);
        v.type = 0x102;
        VMAP *m = (VMAP *)v.d.b;
        m->h = r->h;
        s = esc(a, &v, sizeof *m);
        if (s >= 0)
            r->va = m->va;
        return s == (NT)0xC00000BB ? 0 : s;
    }
    case 0x103:
        v.d.u[0] = n->d.u[0];
        s = esc(a, &v, 4);
        return s;
    }
    return 0xC00000BB;
}

#define NC 64
static struct {
    U ctx, dev, sync;
    HANDLE ev;
    UCHAR *cmd;
} C[NC];
static int slot(U ctx) {
    int i;
    for (i = 0; i < NC; i++)
        if (C[i].ctx == ctx)
            return i;
    return -1;
}
NT WINAPI D3DKMTCreateContext(KCTX *a) {
    a->hint = 0;
    NT s = F(CreateContext)(a);
    if (s < 0)
        return s;
    AcquireSRWLockExclusive(&lk);
    int i = slot(0);
    if (i >= 0) {
        C[i].dev = a->hDevice;
        C[i].cmd = a->cmd;
        C[i].sync = 0;
        C[i].ctx = a->hContext;
    }
    ReleaseSRWLockExclusive(&lk);
    return s;
}
NT WINAPI D3DKMTCreateAllocation(KALLOC *a) {
    KAI *i = a->info;
    U *n = i->p;
    VALLOC v;
    memset(&v, 0, sizeof v);
    if (n[0] != 1) {
        return 0xC00000BB;
    }
    U size_at = i->n - 16;
    v.mem = n[1];
    v.flags = n[2];
    memcpy(&v.blob_id, n + 3, 8);
    memcpy(&v.size, (UCHAR *)n + size_at, 8); // private data ends with Size, LookupCookie
    void *p = i->p;
    U pn = i->n;
    i->p = &v;
    i->n = sizeof v;
    NT s = F(CreateAllocation)(a);
    i->p = p;
    i->n = pn;
    return s;
}
NT WINAPI D3DKMTRender(KREN *a) { // the caller holds its own lock here
    int c = slot(a->ctx);
    if (c < 0)
        return 0xC000000D;
    UCHAR *p = C[c].cmd + a->off;
    U *h = (U *)p;
    U type = h[0];
    if (type == 1) {
        U n = h[1], k;
        for (k = 0; k < n; k++)
            p[8 + k] = p[16 + k];
        a->len -= 8;
    } else {
        h[0] = h[1] = 0;
        a->len = 8;
    } // map and unmap were done by the escapes
    a->allocs = a->patches = 0;
    NT s = F(Render)(a);
    if (a->cmd)
        C[c].cmd = a->cmd;
    return s;
}
NT WINAPI D3DKMTSignalSynchronizationObject2(KSIG *a) { // Neptune: signal this event once everything queued on the context is done
    int c = slot(a->ctx);
    if (c < 0 || !(a->flags & 2))
        return F(SignalSynchronizationObject2)(a);
    U d = C[c].dev;
    NT s = F(WaitForIdle)(&d);
    if (s >= 0)
        SetEvent(a->u.ev);
    return s;
}

static struct {
    SRWLOCK l;
    CONDITION_VARIABLE c;
} W[128];
static int at(volatile void *p) {
    Q x = (Q)p;
    return (x >> 3 ^ x >> 11) & 127;
}
static int same(volatile void *p, void *o, SIZE_T n) {
    return n == 1   ? *(volatile UCHAR *)p == *(UCHAR *)o
           : n == 2 ? *(volatile USHORT *)p == *(USHORT *)o
           : n == 4 ? *(volatile U *)p == *(U *)o
                    : *(volatile Q *)p == *(Q *)o;
}
BOOL WINAPI WaitOnAddress(volatile void *p, void *o, SIZE_T n, DWORD ms) {
    int i = at(p);
    BOOL ok = 1;
    AcquireSRWLockExclusive(&W[i].l);
    if (same(p, o, n))
        ok = SleepConditionVariableSRW(&W[i].c, &W[i].l, ms, 0);
    ReleaseSRWLockExclusive(&W[i].l);
    return ok;
}
void WINAPI WakeByAddressAll(void *p) {
    int i = at(p);
    AcquireSRWLockExclusive(&W[i].l);
    ReleaseSRWLockExclusive(&W[i].l);
    WakeAllConditionVariable(&W[i].c);
}
void WINAPI WakeByAddressSingle(void *p) {
    WakeByAddressAll(p);
} // addresses share a slot, so wake all; callers re-check
// 3. The driver entry Windows calls. Neptune copies the callback table at today's size; Windows 7's ends after 22 entries,
// so hand it a copy whose later entries are empty instead of whatever follows in memory.
// 4. Presenting: Neptune's back buffers become plain textures; a present reads the picture back and copies it into a guest-memory
// surface of the kernel driver, which Windows then clips and copies to the window. Slow, correct.
// 5. The Direct3D 10.1 table: the first 103 entries of the 11.0 one, with the calls whose arguments differ adapted.
typedef void *P;
typedef struct {
    P hRT;
    U iface, ver;
    P *kt;
    P *funcs;
    P hDev;
    P *dxgicb;
    P *dxgi;
    P core;
    P um;
    U flags;
} MKDEV;
typedef struct {
    U *mip;
    P init;
    U dim, usage, bind, map, misc, fmt, samples, quality, mips, arr;
    struct {
        U Flags;
        U src;
        U mode[8];
        U drv;
    } *prim;
    U stride, pad;
} CRES;
LAYOUT64(__builtin_offsetof(MKDEV, funcs) == 24 && __builtin_offsetof(MKDEV, dxgi) == 48 && __builtin_offsetof(MKDEV, flags) == 72,
         "layout");
LAYOUT64(__builtin_offsetof(CRES, bind) == 24 && __builtin_offsetof(CRES, fmt) == 36 && __builtin_offsetof(CRES, mips) == 48 &&
             __builtin_offsetof(CRES, prim) == 56 && __builtin_offsetof(CRES, stride) == 64,
         "layout");
typedef struct {
    P priv;
    U n;
    P hRes;
    U km, num;
    struct AI {
        U h;
        P sys;
        P p;
        U n, vidpn, flags;
    } *info;
} ALLOC;
typedef struct {
    U h, pd, np;
    P pages;
    P data;
    U flags;
    Q gpu;
} LOCKCB;
typedef struct {
    U n;
    const U *h;
} UNLOCKCB;
typedef struct {
    P hRes;
    U n;
    const U *h;
} DEALLOC;
typedef struct {
    U node, aff, flags;
    P p;
    U n;
    P ctx;
    P rest[24];
} CTXCB;
typedef struct {
    U src, dst;
    P dx;
    P ctx;
    U nb;
    P b[64];
    Q pad[8];
} PRESCB;
typedef struct {
    P hDev, hSrc;
    U sub;
    P hDst;
    U dsub;
    P dx;
    U flags, interval;
} PRES;
LAYOUT64(__builtin_offsetof(struct AI, p) == 16 && sizeof(struct AI) == 40 && __builtin_offsetof(ALLOC, num) == 28 &&
             __builtin_offsetof(ALLOC, info) == 32 && __builtin_offsetof(LOCKCB, data) == 24 && __builtin_offsetof(CTXCB, ctx) == 32 &&
             __builtin_offsetof(PRESCB, ctx) == 16 && __builtin_offsetof(PRESCB, b) == 32 && __builtin_offsetof(PRES, dx) == 40,
         "layout");
typedef struct {
    P res;
    U w, h, fmt, km, prim, src, shared;
    P stage, spare, rt, map;
    volatile U *mem;
    Q id;
    U seen;
} BUF;
typedef struct {
    P dev, hRT, ctx, cb;
    P f[160], kt[22];
    P *dxcb;
    BUF b[128];
    U n, stale, frames, pend;
} DEV;
static DEV *D[16];
typedef SIZE_T(WINAPI *CALC)(P, const CRES *);
typedef void(WINAPI *MKRES)(P, const CRES *, P, P);
typedef void(WINAPI *RMRES)(P, P);
static DEV *dv(P h) {
    int i;
    for (i = 0; i < 16; i++)
        if (D[i] && D[i]->dev == h)
            return D[i];
    return 0;
}
static BUF *bf(DEV *d, P r) {
    int i;
    for (i = 0; i < 128; i++)
        if (d->b[i].res == r)
            return d->b + i;
    return 0;
}
static void drop(DEV *d, BUF *b) {
    if (b->mem)
        UnmapViewOfFile((P)b->mem);
    if (b->map)
        CloseHandle(b->map);
    if (b->spare) {
        ((RMRES)d->f[60])(d->dev, b->spare);
        HeapFree(GetProcessHeap(), 0, b->spare);
    }
    if (b->stage) {
        ((RMRES)d->f[60])(d->dev, b->stage);
        HeapFree(GetProcessHeap(), 0, b->stage);
    }
    if (b->km) {
        DEALLOC x = {b->rt, b->rt ? 0 : 1, b->rt ? 0 : &b->km};
        ((NT(WINAPI *)(P, P))d->kt[1])(d->hRT, &x);
    }
    memset(b, 0, sizeof *b);
}
// Windows lets only the owner lock a shared surface, so a program hands its picture to the compositor through a named memory
// section; its number travels in the surface's private data, which whoever opens the surface receives. First page: a frame count.
// a browser's graphics process runs with almost no rights and still has to open the window's memory, so the memory admits any program of
// this session
static P open_to_all(void) {
    static SECURITY_ATTRIBUTES a;
    if (!a.lpSecurityDescriptor) {
        BOOL(WINAPI * f)(const char *, DWORD, P, P) =
            (P)GetProcAddress(LoadLibraryA("advapi32.dll"), "ConvertStringSecurityDescriptorToSecurityDescriptorA");
        a.nLength = sizeof a;
        if (!f || !f("D:(A;;GA;;;WD)(A;;GA;;;RC)S:(ML;;NW;;;LW)", 1, &a.lpSecurityDescriptor, 0)) {
            return 0;
        }
    }
    return &a;
}
static void hx(char *b, Q v) {
    int i;
    for (i = 15; i >= 0; i--, v >>= 4)
        b[i] = "0123456789abcdef"[v & 15];
    b[16] = 0;
}
static void section(BUF *b, int make) {
    char n[40] = "Local\\npt7-";
    Q z = (Q)b->w * b->h * 4 + 4096;
    hx(n + 11, b->id);
    b->map = make ? CreateFileMappingA(INVALID_HANDLE_VALUE, open_to_all(), PAGE_READWRITE, z >> 32, (U)z, n)
                  : OpenFileMappingA(FILE_MAP_WRITE | FILE_MAP_READ, 0, n);
    if (b->map)
        b->mem = MapViewOfFile(b->map, FILE_MAP_WRITE | FILE_MAP_READ, 0, 0, 0);
}
// the kernel surface that stands for a back buffer: guest memory, 32-bit BGRX (format 2), or for a window under the compositor with its
// alpha (format 1)
static NT surf(DEV *d, BUF *b) {
    if (b->km)
        return 0;
    VALLOC v;
    memset(&v, 0, sizeof v);
    U o[10] = {2, b->shared && b->fmt == 87 ? 1 : 2, 0, b->w, b->h, 1, 1, 0, 0, 0};
    memcpy(v.opt, o, 40);
    v.stride = b->w * 4;
    v.size = (Q)b->w * b->h * 4;
    if (b->shared) {
        static U serial;
        b->id = (Q)GetCurrentProcessId() << 32 | ++serial;
        v.blob_id = b->id;
        section(b, 1);
    }
    struct AI i;
    memset(&i, 0, sizeof i);
    i.p = &v;
    i.n = sizeof v;
    i.flags = b->prim;
    i.vidpn = b->src;
    ALLOC c;
    memset(&c, 0, sizeof c);
    c.hRes = b->rt;
    c.num = 1;
    c.info = &i;
    NT s = ((NT(WINAPI *)(P, P))d->kt[0])(d->hRT, &c);
    if (s >= 0)
        b->km = i.h;
    return s;
}
// what other processes put into the shared surfaces since the last frame, uploaded before the compositor first draws from them
static void fresh(DEV *d) {
    int i;
    for (i = 0; i < 128; i++) {
        BUF *b = d->b + i;
        if (!b->shared || !b->km)
            continue;
        if (b->mem && *b->mem) {
            if (b->seen == *b->mem)
                continue;
            b->seen = *b->mem;
            ((void(WINAPI *)(P, P, U, P, P, U, U))d->f[39])(d->dev, b->res, 0, 0, (P)(b->mem + 1024), b->w * 4, 0);
            continue;
        }
        LOCKCB l;
        memset(&l, 0, sizeof l);
        l.h = b->km;
        l.flags = 1 | 16;
        NT s = ((NT(WINAPI *)(P, P))d->kt[7])(d->hRT, &l);
        if (s < 0)
            continue;
        ((void(WINAPI *)(P, P, U, P, P, U, U))d->f[39])(d->dev, b->res, 0, 0, l.data, b->w * 4, 0);
        UNLOCKCB u = {1, &b->km};
        ((NT(WINAPI *)(P, P))d->kt[8])(d->hRT, &u);
    }
}
static void WINAPI psres(P h, U o, U n, P v) {
    DEV *d = dv(h);
    if (d->stale) {
        d->stale = 0;
        fresh(d);
    }
    ((void(WINAPI *)(P, U, U, P))d->f[2])(h, o, n, v);
}
static void WINAPI cres(P h, const CRES *a, P r, P rt) {
    DEV *d = dv(h);
    CRES c;
    memset(&c, 0, sizeof c);
    memcpy(&c, a, 64);
    if (d->n >= 0xb0000)
        c.stride = a->stride;
    BUF *b = bf(d, r);
    if (b)
        memset(b, 0, sizeof *b);
    if (a->bind & 0x80 || a->prim) {
        c.bind &= ~0x80;
        c.prim = 0;
        b = bf(d, 0);
        if (b) {
            b->res = r;
            b->w = a->mip[0];
            b->h = a->mip[1];
            b->fmt = a->fmt;
            if (a->prim) {
                b->prim = 1;
                b->src = a->prim->src;
                b->rt = rt;
            }
        }
    } else if (a->misc & 2 && a->dim == 3) {
        c.misc &= ~2;
        b = bf(d, 0);
        if (b) {
            b->res = r;
            b->w = a->mip[0];
            b->h = a->mip[1];
            b->fmt = a->fmt;
            b->shared = 1;
            b->rt = rt;
            surf(d, b);
        }
    }
    ((MKRES)d->f[58])(h, &c, r, rt);
}
static void WINAPI dres(P h, P r) {
    DEV *d = dv(h);
    BUF *b = bf(d, r);
    if (b)
        drop(d, b);
    ((RMRES)d->f[60])(h, r);
}
// another process's surface: a plain texture here, filled from the guest memory both share
typedef struct {
    U h;
    P priv;
    U n;
} OPENAI;
typedef struct {
    U n;
    OPENAI *a;
    U km;
    P priv;
    U pn;
} ORES;
static void WINAPI ores(P h, ORES *a, P r, P rt) {
    DEV *d = dv(h);
    VALLOC v;
    memset(&v, 0, sizeof v);
    if (a->n && a->a->n >= sizeof v)
        memcpy(&v, a->a->priv, sizeof v);
    U m[6] = {v.opt[3], v.opt[4], 1, v.opt[3], v.opt[4], 1};
    CRES c;
    memset(&c, 0, sizeof c);
    c.mip = m;
    c.dim = 3;
    c.usage = 0;
    c.bind = 0x28;
    c.fmt = v.opt[1] == 1 ? 87 : v.opt[1] == 67 || v.opt[1] == 134 ? 28 : 88;
    c.samples = c.mips = c.arr = 1;
    if (!m[0] || v.mem) {
        return;
    }
    BUF *b = bf(d, r);
    if (b)
        memset(b, 0, sizeof *b);
    b = bf(d, 0);
    if (b) {
        b->res = r;
        b->w = m[0];
        b->h = m[1];
        b->fmt = c.fmt;
        b->shared = 1;
        b->rt = rt;
        b->km = a->a->h;
        b->id = v.blob_id;
        section(b, 0);
    }
    ((MKRES)d->f[58])(h, &c, r, rt);
}
static void WINAPI ddev(P h) {
    DEV *d = dv(h);
    int i;
    for (i = 0; i < 128; i++)
        if (d->b[i].res)
            drop(d, d->b + i);
    if (d->ctx)
        ((NT(WINAPI *)(P, P *))d->kt[15])(d->hRT, &d->ctx);
    for (i = 0; i < 16; i++)
        if (D[i] == d)
            D[i] = 0;
    ((void(WINAPI *)(P))d->f[99])(h);
    HeapFree(GetProcessHeap(), 0, d);
}
static int rgba(U f) {
    return f >= 27 && f <= 32;
}
// a picture's pixels, copied from the graphics card; the caller unmaps b->stage
static int back(DEV *d, BUF *b, P out) {
    struct {
        UCHAR *p;
        U row, depth;
    } m = {0, 0, 0};
    if (!b->stage) {
        U m[6] = {b->w, b->h, 1, b->w, b->h, 1};
        CRES c;
        memset(&c, 0, sizeof c);
        c.mip = m;
        c.dim = 3;
        c.usage = 3;
        c.map = 2;
        c.fmt = b->fmt;
        c.samples = c.mips = c.arr = 1;
        SIZE_T n = ((CALC)d->f[56])(d->dev, &c);
        b->stage = HeapAlloc(GetProcessHeap(), 8, n);
        ((MKRES)d->f[58])(d->dev, &c, b->stage, 0);
    }
    ((void(WINAPI *)(P, P, P))d->f[50])(d->dev, b->stage, b->res);
    ((void(WINAPI *)(P, P, U, U, U, P))d->f[24])(d->dev, b->stage, 0, 1, 0, &m);
    memcpy(out, &m, sizeof m);
    return m.p != 0;
}
static NT ctx(DEV *d) {
    if (d->ctx)
        return 0;
    CTXCB c;
    memset(&c, 0, sizeof c);
    c.aff = 1;
    NT s = ((NT(WINAPI *)(P, P))d->kt[14])(d->hRT, &c);
    if (s >= 0) {
        d->ctx = c.ctx;
        d->cb = c.rest[0];
    }
    return s;
}
// an empty piece of work, sent through the runtime: Windows ties its "window has a new frame" message to the work that follows the blit
typedef struct {
    U len, off, na, np;
    P cb;
    U ncb;
    P al;
    U nal;
    P pl;
    U npl, flags;
    P ctx;
    U nb;
    P b[64];
    Q pad[8];
} RENDERCB;
LAYOUT64(__builtin_offsetof(RENDERCB, cb) == 16 && __builtin_offsetof(RENDERCB, al) == 32 && __builtin_offsetof(RENDERCB, pl) == 48 &&
             __builtin_offsetof(RENDERCB, flags) == 60 && __builtin_offsetof(RENDERCB, ctx) == 64,
         "layout");
static NT kick(DEV *d) {
    NT s = ctx(d);
    if (s < 0 || !d->cb)
        return s;
    ((U *)d->cb)[0] = 0;
    ((U *)d->cb)[1] = 0;
    RENDERCB r;
    memset(&r, 0, sizeof r);
    r.len = 8;
    r.ctx = d->ctx;
    s = ((NT(WINAPI *)(P, P))d->kt[6])(d->hRT, &r);
    if (s >= 0 && r.cb)
        d->cb = r.cb;
    return s;
}
static NT WINAPI present(PRES *a) {
    DEV *d = dv(a->hDev);
    BUF *b = d ? bf(d, a->hSrc) : 0;
    NT s;
    U x, y;
    if (!b) {
        return 0x80004005;
    }

    if ((s = ctx(d)) < 0)
        return s;
    if ((s = surf(d, b)) < 0)
        return s;
    struct {
        UCHAR *p;
        U row, depth;
    } m;
    if (!back(d, b, &m))
        return 0x80004005;
    LOCKCB l;
    memset(&l, 0, sizeof l);
    l.h = b->km;
    l.flags = 2 | 16;
    s = ((NT(WINAPI *)(P, P))d->kt[7])(d->hRT, &l);
    if (s >= 0) {
        int swap = rgba(b->fmt);
        for (y = 0; y < b->h; y++) {
            U *q = (U *)(m.p + (Q)y * m.row), *o = (U *)l.data + (Q)y * b->w;
            if (!swap)
                memcpy(o, q, b->w * 4);
            else
                for (x = 0; x < b->w; x++) {
                    U v = q[x];
                    o[x] = (v & 0xff00ff00) | (v >> 16 & 255) | (v & 255) << 16;
                }
        }
        UNLOCKCB u = {1, &b->km};
        ((NT(WINAPI *)(P, P))d->kt[8])(d->hRT, &u);
    }
    ((void(WINAPI *)(P, P, U))d->f[25])(d->dev, b->stage, 0);
    if (s < 0)
        return s;
    d->stale = 1;
    PRESCB p;
    memset(&p, 0, sizeof p);
    p.src = b->km;
    if (a->hDst) {
        BUF *t = bf(d, a->hDst);
        if (!t || surf(d, t) < 0) {
            return 0x80004005;
        }
        p.dst = t->km;
    }
    p.dx = a->dx;
    p.ctx = d->ctx;
    s = ((NT(WINAPI *)(P, P))d->dxcb[0])(d->hRT, &p);
    return s;
}
typedef struct {
    P hDev, dst;
    U dsub, l, t, r, b;
    P src;
    U ssub, flags, rot;
} BLT;
LAYOUT64(__builtin_offsetof(BLT, src) == 40, "layout");
static NT WINAPI xblt(BLT *a) {
    DEV *d = dv(a->hDev);
    BUF *s = d ? bf(d, a->src) : 0, *t = d ? bf(d, a->dst) : 0;
    U x, y;
    if (!s || !t)
        return 0x80004005;
    U w = a->r - a->l, h = a->b - a->t;
    if (w > s->w || h > s->h) {
        if (w > s->w)
            w = s->w;
        if (h > s->h)
            h = s->h;
    }
    U solid = t->fmt == 88 ? 0xff000000 : 0;
    struct {
        UCHAR *p;
        U row, depth;
    } m;
    if (!back(d, s, &m))
        return 0x80004005;
    int swap = rgba(s->fmt) != rgba(t->fmt); // 88: B8G8R8X8, no alpha of its own
    if (t->shared && t->mem) {
        if (a->l + w > t->w)
            w = t->w - a->l;
        for (y = 0; y < h && a->t + y < t->h; y++) {
            U *q = (U *)(m.p + (Q)y * m.row), *z = (U *)t->mem + 1024 + (Q)(a->t + y) * t->w + a->l;
            if (!swap && !solid)
                memcpy(z, q, w * 4);
            else
                for (x = 0; x < w; x++) {
                    U v = q[x];
                    z[x] = (swap ? (v & 0xff00ff00) | (v >> 16 & 255) | (v & 255) << 16 : v) | solid;
                }
        }
        InterlockedIncrement((volatile LONG *)t->mem);
    }

    ((void(WINAPI *)(P, P, U))d->f[25])(d->dev, s->stage, 0);
    if (a->flags & 8)
        d->pend = 1;
    return 0;
}
static void WINAPI flush(P h) {
    DEV *d = dv(h);
    if (d->pend) {
        d->pend = 0;
        kick(d);
    }
    ((void(WINAPI *)(P))d->f[48])(h);
}
static NT WINAPI xmode(PRES *a) {
    DEV *d = dv(a->hDev);
    BUF *b = d ? bf(d, a->hSrc) : 0;
    NT s;
    if (!b)
        return 0x80004005;
    if ((s = surf(d, b)) < 0)
        return s;
    U m[2] = {b->km, 0};
    s = ((NT(WINAPI *)(P, P))d->kt[4])(d->hRT, m);
    return s;
}
// the buffers trade places: 0 gets what 1 had, and so on; done by copying, so every view stays valid
static NT WINAPI xrot(struct {
    P hDev;
    P *r;
    U n;
} * a) {
    DEV *d = dv(a->hDev);
    BUF *b = d && a->n ? bf(d, a->r[0]) : 0;
    U i;
    void(WINAPI * cp)(P, P, P) = (void *)d->f[50];
    if (!b)
        return 0x80004005;
    if (a->n < 2)
        return 0;
    if (!b->spare) {
        U m[6] = {b->w, b->h, 1, b->w, b->h, 1};
        CRES c;
        memset(&c, 0, sizeof c);
        c.mip = m;
        c.dim = 3;
        c.bind = 0x20;
        c.fmt = b->fmt;
        c.samples = c.mips = c.arr = 1;
        b->spare = HeapAlloc(GetProcessHeap(), 8, ((CALC)d->f[56])(d->dev, &c));
        ((MKRES)d->f[58])(d->dev, &c, b->spare, 0);
    }
    cp(d->dev, b->spare, a->r[0]);
    for (i = 0; i + 1 < a->n; i++)
        cp(d->dev, a->r[i], a->r[i + 1]);
    cp(d->dev, a->r[a->n - 1], b->spare);
    return 0;
}
// Direct3D 10.1 calls whose arguments differ from 11.0's
static void WINAPI rt10(P h, P v, U n, U clear, P z) {
    ((void(WINAPI *)(P, P, U, U, P, P, P, U, U, U, U))dv(h)->f[30])(h, v, n, clear, z, 0, 0, 0, 0, 0, 0);
}
static void WINAPI dsv10(P h, const U *a, P v, P rt) {
    U b[16];
    memset(b, 0, sizeof b);
    memcpy(b, a, 16);
    memcpy(b + 5, a + 4, 12);
    ((void(WINAPI *)(P, P, P, P))dv(h)->f[68])(h, b, v, rt);
}
typedef struct {
    U a2c, en[8], src, dst, op, srca, dsta, opa;
    UCHAR mask[8];
} BL10;
typedef struct {
    U a2c, ind;
    struct {
        U en, src, dst, op, srca, dsta, opa, mask;
    } t[8];
} BL11; // Direct3D 10.0's blend description and 10.1's
static void blend(const BL10 *a, BL11 *b) {
    int i;
    memset(b, 0, sizeof *b);
    b->a2c = a->a2c;
    b->ind = 1;
    for (i = 0; i < 8; i++) {
        b->t[i].en = a->en[i];
        b->t[i].src = a->src;
        b->t[i].dst = a->dst;
        b->t[i].op = a->op;
        b->t[i].srca = a->srca;
        b->t[i].dsta = a->dsta;
        b->t[i].opa = a->opa;
        b->t[i].mask = a->mask[i];
    }
}
static SIZE_T WINAPI cbl10(P h, P a) {
    BL11 b;
    blend(a, &b);
    return ((SIZE_T(WINAPI *)(P, P))dv(h)->f[73])(h, &b);
}
static void WINAPI bl10(P h, P a, P o, P rt) {
    BL11 b;
    blend(a, &b);
    ((void(WINAPI *)(P, P, P, P))dv(h)->f[74])(h, &b, o, rt);
}
static SIZE_T WINAPI cso10(P h, P a, P s) {
    return ((SIZE_T(WINAPI *)(P, P, P))dv(h)->f[82])(h, *(P *)a, s);
}
static void WINAPI so10(P h, P a, P o, P rt, P s) {
    ((void(WINAPI *)(P, P, P, P, P))dv(h)->f[84])(h, *(P *)a, o, rt, s);
}
static NT(WINAPI *mkdev)(P, MKDEV *);
static NT(WINAPI *vers)(P, U *, Q *);
static NT WINAPI create(P ad, MKDEV *a) {
    P t[128];
    MKDEV n = *a;
    int ten = a->iface < 0xb0000, i, cnt = ten ? a->iface == 0xa0001 || a->iface == 0xa0006 ? 101 : 103 : 150;
    DEV *d = HeapAlloc(GetProcessHeap(), 8, sizeof *d);
    memset(t, 0, sizeof t);
    memcpy(t, a->kt, 22 * sizeof(P));
    memcpy(d->kt, a->kt, 22 * sizeof(P));
    n.kt = t;
    n.funcs = d->f;
    if (ten) {
        n.iface = 0xb000a;
        n.ver = 0x20009;
        n.flags = (a->flags & 1) | 2 << 1;
    }
    NT s = mkdev(ad, &n);
    if (s < 0) {
        HeapFree(GetProcessHeap(), 0, d);
        return s;
    }
    d->dev = a->hDev;
    d->hRT = a->hRT;
    d->dxcb = a->dxgicb;
    d->n = a->iface;
    for (i = 0; i < 16 && D[i]; i++)
        ;
    if (i < 16)
        D[i] = d;
    else {
        return 0x80004005;
    }
    memcpy(a->funcs, d->f, cnt * sizeof(P));
    a->funcs[58] = cres;
    a->funcs[59] = ores;
    a->funcs[60] = dres;
    a->funcs[99] = ddev;
    a->funcs[2] = psres;
    a->funcs[48] = flush;
    if (ten) {
        a->funcs[30] = rt10;
        a->funcs[68] = dsv10;
        a->funcs[86] = cso10;
        a->funcs[87] = so10;
        if (cnt == 101) {
            a->funcs[73] = cbl10;
            a->funcs[74] = bl10;
        }
    }
    a->dxgi[0] = present;
    a->dxgi[2] = xmode;
    a->dxgi[5] = xrot;
    a->dxgi[6] = xblt;
    return s;
}
static NT WINAPI versions(P ad, U *n, Q *o) {
    U k = 4, i;
    static const Q v[] = {0xa000700000000ull, 0xa000600000000ull, 0xa000200010000ull,
                          0xa000100040000ull}; // the first two: with BGRA support, which the compositor asks for
    U cap = *n, m = o ? cap : 0;
    NT s = vers(ad, &m, o);
    if (s < 0)
        return s;
    if (!o) {
        *n = m + k;
        return 0;
    }
    for (i = 0; i < k && m < cap; i++)
        o[m++] = v[i];
    *n = m;
    return 0;
}
typedef struct {
    void *hRT, *hAd;
    U iface, ver;
    void *cb;
    void **funcs;
} OPENAD;
NT WINAPI OpenAdapter10_2(OPENAD *a) {
    NT(WINAPI * f)(OPENAD *) = (void *)GetProcAddress(LoadLibraryA("npt7umd.dll"), "OpenAdapter10_2");
    if (!f) {
        return 0x80004005;
    }
    NT s = f(a);
    if (s >= 0) {
        mkdev = a->funcs[1];
        vers = a->funcs[3];
        a->funcs[1] = create;
        a->funcs[3] = versions;
    }
    return s;
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD r, void *x) {
    if (r == 1) {
        gdi = LoadLibraryA("gdi32.dll");
        return gdi != 0;
    }
    return 1;
}
