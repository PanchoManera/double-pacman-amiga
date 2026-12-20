/* GPL-2.0-or-later.  Entrada desde el CLI de AmigaDOS: a0 = argumentos,
 * d0 = largo (con el salto de linea final).  El juego los guarda para
 * paramstr; el lanzador de arranque (DP_BOOT_LAUNCHER) no los usa.
 *
 * Desde Workbench (pr_CLI = 0) no hay argumentos: se espera el mensaje
 * WBStartup en pr_MsgPort y se lo devuelve al salir, con Forbid para que
 * Workbench no descargue el programa antes del rts. */
.section .text.start
.globl _start
_start:
 movem.l %d2-%d7/%a2-%a6,-(%sp)
#ifndef DP_BOOT_LAUNCHER
 move.l %a0,%a2
 move.l %d0,%d2
 clr.l dp_wb_msg
 move.l 4.w,%a6
 sub.l %a1,%a1
 jsr -294(%a6)                 /* FindTask(0) */
 move.l %d0,%a4
 tst.l 172(%a4)                /* pr_CLI */
 bne.s 1f
 lea 92(%a4),%a0               /* pr_MsgPort */
 jsr -384(%a6)                 /* WaitPort */
 lea 92(%a4),%a0
 jsr -372(%a6)                 /* GetMsg */
 move.l %d0,dp_wb_msg
 sub.l %a2,%a2                 /* sin argumentos */
 moveq #0,%d2
1:
 move.l %a2,dp_arg_ptr
 move.l %d2,dp_arg_len
#endif
 jsr dp_amiga_main
#ifndef DP_BOOT_LAUNCHER
 ext.l %d0                     /* int de 16 bits (-mshort) -> codigo de retorno */
 move.l %d0,%d7
 move.l dp_wb_msg,%d1
 beq.s 2f
 move.l 4.w,%a6
 jsr -132(%a6)                 /* Forbid: el Permit lo hace la salida del proceso */
 move.l dp_wb_msg,%a1
 jsr -378(%a6)                 /* ReplyMsg */
2:
 move.l %d7,%d0
#endif
 movem.l (%sp)+,%d2-%d7/%a2-%a6
 rts

#ifndef DP_BOOT_LAUNCHER
.section .bss
.globl dp_wb_msg
.balign 4
dp_wb_msg: .space 4
#endif
