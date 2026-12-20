bits 16
org 14711
start:
 mov ax,cs
 add ax,0x06e6
 mov [cs:init_ptr+2],ax
 mov [cs:div_ptr+2],ax
 mov [cs:rand_ptr+2],ax
 call far [cs:init_ptr]
 mov ax,5
 push ax
 call 140
 mov cx,60
 xor bx,bx
 call far [cs:div_ptr]
 mov [0x0ffa],ax
 mov [0x0ffc],dx
 mov [cs:trace+2],ax
 mov [cs:trace+4],dx
 mov si,trace+6
 mov di,delays
 mov bp,4
batch:
 call clock
 mov [cs:si],ax
 add si,2
 mov cx,100
repeat_delay:
 push cx
 push si
 push di
 push bp
 push word [cs:di]
 call 245
 pop bp
 pop di
 pop si
 pop cx
 loop repeat_delay
 call clock
 mov [cs:si],ax
 add si,2
 add di,2
 dec bp
 jnz batch
 mov word [0x0fe2],1
 mov word [0x0fe4],0
 mov di,ranges
 mov bp,10
rng_loop:
 push si
 push di
 push bp
 push word [cs:di]
 call far [cs:rand_ptr]
 pop bp
 pop di
 pop si
 mov [cs:si],ax
 mov ax,[0x0fe2]
 mov [cs:si+2],ax
 mov ax,[0x0fe4]
 mov [cs:si+4],ax
 add si,6
 add di,2
 dec bp
 jnz rng_loop
 push ds
 push cs
 pop ds
 mov dx,filename
 xor cx,cx
 mov ah,0x3c
 int 0x21
 jc failed
 mov bx,ax
 mov dx,trace
 mov cx,82
 mov ah,0x40
 int 0x21
 mov ah,0x3e
 int 0x21
 pop ds
 mov ax,0x4c00
 int 0x21
failed:
 mov ax,0x4c01
 int 0x21
clock:
 mov ah,0x2c
 int 0x21
 mov bl,dl
 xor bh,bh
 xor ax,ax
 mov al,dh
 mov cx,100
 mul cx
 add ax,bx
 ret
init_ptr:dw 0,0
div_ptr:dw 0x0c75,0
rand_ptr:dw 0x1050,0
filename:db 'TRACE.BIN',0
delays:dw 0,1,10,20
ranges:dw 900,5,2,2,2,900,5,2,900,5
trace:dw 0xbeef,0,0
 times 76 db 0
