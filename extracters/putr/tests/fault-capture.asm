; Test-only DOS INT 21h fault injector around the unchanged PUTR.COM.
; MODE: 1 short read, 2 short write, 3 read error, 4 write error, 5 commit error.
; NTH selects the matching call on DISK.DSK. FIRED.BIN records actual injection.
bits 16
org 100h
%ifndef MODE
%define MODE 1
%endif
%ifndef NTH
%define NTH 1
%endif
start:
 mov sp,stack_top
 mov bx,(stack_top-$$+100h+15)/16
 mov ah,4Ah
 int 21h
 jc failed
 mov dx,output_name
 xor cx,cx
 mov ah,3Ch
 int 21h
 jc failed
 mov bx,ax
 mov cx,1
 mov ah,46h
 int 21h
 mov cx,2
 mov ah,46h
 int 21h
 mov ah,3Eh
 int 21h
 mov ax,3521h
 int 21h
 mov [old21],bx
 mov [old21+2],es
 push cs
 pop es
 mov dx,handler
 mov ax,2521h
 int 21h
 mov ax,cs
 mov [parameters+4],ax
 mov [parameters+8],ax
 mov [parameters+12],ax
 mov dx,program_name
 mov bx,parameters
 mov ax,4B00h
 int 21h
 push cs
 pop ds
 push cs
 pop es
 ; Restore vector before writing evidence; no resident code remains.
 push ds
 lds dx,[old21]
 mov ax,2521h
 int 21h
 pop ds
 mov dx,fired_name
 xor cx,cx
 mov ah,3Ch
 int 21h
 jc failed
 mov bx,ax
 mov dx,fired
 mov cx,1
 mov ah,40h
 int 21h
 mov ah,3Eh
 int 21h
 mov ax,4C00h
 int 21h
failed:
 mov ax,4CFFh
 int 21h
handler:
 cmp ah,3Dh
 je opened
 cmp bx,[cs:target]
 jne chain
 cmp ah,3Eh
 jne io
 mov word [cs:target],-1
 jmp chain
io:
%if MODE = 1 || MODE = 3
 cmp ah,3Fh
%elif MODE = 2 || MODE = 4
 cmp ah,40h
%else
 cmp ah,68h
%endif
 jne chain
 cmp byte [cs:fired],0
 jne chain
 dec word [cs:remaining]
 jnz chain
 mov byte [cs:fired],1
 push bp
 mov bp,sp
%if MODE = 1 || MODE = 2
 ; Return a short successful transfer, without changing the disk.
 mov ax,cx
 test ax,ax
 jz .short
 dec ax
.short:
 and word [ss:bp+6],0FFFEh
%else
 mov ax,5
 or word [ss:bp+6],1
%endif
 pop bp
 iret
opened:
 push bp
 mov bp,sp
 push ax
 push cx
 push si
 push di
 mov byte [cs:track],0
 mov si,dx
.end:
 cmp byte [ds:si],0
 je .name
 inc si
 jmp .end
.name:
 sub si,dx
 cmp si,8
 jb .checked
 add si,dx
 sub si,8
 mov di,disk_name
 mov cx,8
.compare:
 mov al,[ds:si]
 and al,0DFh
 cmp al,[cs:di]
 jne .checked
 inc si
 inc di
 loop .compare
 mov byte [cs:track],1
.checked:
 pop di
 pop si
 pop cx
 pop ax
 pushf
 call far [cs:old21]
 pushf
 pop word [cs:result_flags]
 test word [cs:result_flags],1
 jnz .return
 cmp byte [cs:track],0
 je .return
 mov [cs:target],ax
.return:
 push ax
 mov ax,[cs:result_flags]
 mov [ss:bp+6],ax
 pop ax
 pop bp
 iret
chain:
 jmp far [cs:old21]
old21 dd 0
result_flags dw 0
target dw -1
remaining dw NTH
track db 0
fired db 0
disk_name db 'DISK',0Eh,'DSK' ; uppercased '.' = 0Eh after AND 0DFh
program_name db 'PUTR.COM',0
output_name db 'PUTR.OUT',0
fired_name db 'FIRED.BIN',0
command_tail db 0,13
parameters dw 0,command_tail,0,5Ch,0,6Ch,0
times 1024 db 0
stack_top:
