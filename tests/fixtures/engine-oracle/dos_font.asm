bits 16
org 100h
push cs
pop ds
mov dx,name
mov cx,0
mov ah,3ch
int 21h
jc failed
mov [handle],ax
mov bh,3
call half
mov bh,4
call half
mov bx,[handle]
mov ah,3eh
int 21h
mov ax,4c00h
int 21h
half:
mov ax,1130h
int 10h
push ds
push es
pop ds
mov dx,bp
mov cx,1024
mov bx,[cs:handle]
mov ah,40h
int 21h
pop ds
ret
failed:
mov ax,4c01h
int 21h
handle dw 0
name db 'FONT8.BIN',0
