/* GPL-2.0-or-later.  Prueba sin ventana del arranque desde Workbench.
 *
 *   wbrun DIR NOMBRE
 *
 * Hace lo mismo que Workbench al abrir un icono de herramienta: LoadSeg,
 * CreateProc y un mensaje WBStartup (un argumento: el lock de DIR y NOMBRE)
 * al pr_MsgPort del proceso nuevo.  Espera la respuesta, descarga el
 * programa e informa la memoria libre antes y despues (CHIP y total).
 * Se compila con platform/start.S en modo DP_BOOT_LAUNCHER (sin argumentos
 * en dp_arg_*), asi que DIR y NOMBRE van fijos: DH1: y DoublePacman. */
typedef unsigned long u32;

u32 amicall(void *base, long off, u32 d0, u32 d1, u32 d2, u32 d3, u32 d4,
            void *a0, void *a1);
__asm__(
    ".globl amicall\n"
    "amicall:\n"
    " movem.l %d2-%d4/%a2/%a6,-(%sp)\n"
    " move.l 24(%sp),%a6\n"
    " move.l 28(%sp),%a2\n"
    " add.l %a6,%a2\n"
    " move.l 32(%sp),%d0\n"
    " move.l 36(%sp),%d1\n"
    " move.l 40(%sp),%d2\n"
    " move.l 44(%sp),%d3\n"
    " move.l 48(%sp),%d4\n"
    " move.l 52(%sp),%a0\n"
    " move.l 56(%sp),%a1\n"
    " jsr (%a2)\n"
    " movem.l (%sp)+,%d2-%d4/%a2/%a6\n"
    " rts\n");

static void *execbase(void) {
    void *r;
    __asm__ volatile("move.l 4.w,%0" : "=a"(r));
    return r;
}
#define EXEC execbase()
static void *dos;
static u32 out;

static void put(const char *s) {
    u32 n = 0;
    while (s[n])
        n++;
    amicall(dos, -48, 0, out, (u32)s, n, 0, 0, 0);          /* Write */
}

static void hex(u32 v) {
    static const char hx[] = "0123456789ABCDEF";
    char b[10];
    int k;
    for (k = 0; k < 8; k++)
        b[k] = hx[(v >> (28 - 4 * k)) & 15];
    b[8] = ' ';
    b[9] = 0;
    put(b);
}

static void mem(const char *tag) {
    put(tag);
    put(" chip ");
    hex(amicall(EXEC, -216, 0, 2, 0, 0, 0, 0, 0));          /* AvailMem(CHIP) */
    put("total ");
    hex(amicall(EXEC, -216, 0, 0, 0, 0, 0, 0, 0));          /* AvailMem(ANY) */
    put("\n");
}

static struct {                       /* struct MsgPort (34 bytes) */
    void *succ, *pred;
    unsigned char type, pri;
    char *name;
    unsigned char flags, sigbit;
    void *sigtask;
    void *head, *tail, *tailpred;
    unsigned char ltype, lpad;
} __attribute__((packed, aligned(4))) port;

static struct {                       /* struct WBStartup (40 bytes) */
    void *succ, *pred;
    unsigned char type, pri;
    char *name;
    void *replyport;
    unsigned short length;
    void *process;
    u32 segment, numargs;
    void *toolwindow;
    void *arglist;
} __attribute__((packed, aligned(4))) msg;

static struct { u32 lock; const char *name; } __attribute__((aligned(4))) arg;

int dp_amiga_main(void) {
    static const char dir[] = "DH1:", prog[] = "DH1:DoublePacman", name[] = "DoublePacman";
    u32 seg, lock, proc, sig;
    dos = (void *)amicall(EXEC, -552, 0, 0, 0, 0, 0, 0, (void *)"dos.library");
    if (!dos)
        return 20;
    out = amicall(dos, -60, 0, 0, 0, 0, 0, 0, 0);            /* Output */
    mem("antes");
    seg = amicall(dos, -150, 0, (u32)prog, 0, 0, 0, 0, 0);   /* LoadSeg */
    if (!seg) {
        put("WBRUN LoadSeg fallo\n");
        return 20;
    }
    mem("cargado");
    lock = amicall(dos, -84, 0, (u32)dir, (u32)-2, 0, 0, 0, 0);   /* Lock */
    sig = amicall(EXEC, -330, (u32)-1, 0, 0, 0, 0, 0, 0);    /* AllocSignal */
    port.type = 4;                                           /* NT_MSGPORT */
    port.sigbit = (unsigned char)sig;
    port.sigtask = (void *)amicall(EXEC, -294, 0, 0, 0, 0, 0, 0, 0);   /* FindTask */
    port.head = &port.tail;
    port.tailpred = &port.head;
    proc = amicall(dos, -138, 0, (u32)name, 0, seg, 8192, 0, 0);  /* CreateProc */
    if (!proc) {
        put("WBRUN CreateProc fallo\n");
        return 20;
    }
    arg.lock = lock;
    arg.name = name;
    msg.type = 5;                                            /* NT_MESSAGE */
    msg.replyport = &port;
    msg.length = sizeof msg;
    msg.process = (void *)proc;
    msg.segment = seg;
    msg.numargs = 1;
    msg.arglist = &arg;
    amicall(EXEC, -366, 0, 0, 0, 0, 0, (void *)proc, &msg);  /* PutMsg */
    amicall(EXEC, -384, 0, 0, 0, 0, 0, &port, 0);            /* WaitPort */
    if (amicall(EXEC, -372, 0, 0, 0, 0, 0, &port, 0) != (u32)&msg)   /* GetMsg */
        put("WBRUN respuesta inesperada\n");
    else
        put("WBRUN respuesta WBStartup OK\n");
    amicall(dos, -156, 0, seg, 0, 0, 0, 0, 0);               /* UnLoadSeg */
    amicall(dos, -90, 0, lock, 0, 0, 0, 0, 0);               /* UnLock */
    amicall(EXEC, -336, sig, 0, 0, 0, 0, 0, 0);              /* FreeSignal */
    amicall(dos, -198, 0, 100, 0, 0, 0, 0, 0);               /* Delay: que el proceso termine */
    mem("despues");
    put("WBRUN FIN\n");
    return 0;
}
