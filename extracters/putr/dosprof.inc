; Named DOS/XXDP profiles and bounded media validation (DOS 8.3 include name).
; Included in PUTR's code segment. Decimal constants carry an explicit d.
; Workspace: 64 KiB ownership, 32 KiB indexes + 32 KiB block buffer,
; 128 KiB allocation path. Reserved lazily from the existing large I/O buffer.
; Profile selection is interpretation, not native provenance.

pxsave macro
 push ax
 push bx
 push cx
 push dx
 push si
 push di
 push es
endm
pxrest macro
 pop es
 pop di
 pop si
 pop dx
 pop cx
 pop bx
 pop ax
endm

pxbad: cram '?Invalid DOS/XXDP metadata or allocation',error
pxeof: cram '?Ambiguous EOF or empty-CLOSE anomaly; use COPY/B/RAW',error
pxconf: cram '?Profile conflicts with filesystem, medium or geometry',error
pxunsafe: cram '?Unsafe DOS/XXDP volume; mutation refused',error
pxrawerr: cram '?RAW requires binary DOS/XXDP export to a host file',error
pxcontigerr: cram '?Contiguous output unsupported for this profile or empty file',error

pxnames dw offset pxlegacy,offset px004,offset px009,offset px010,offset pxrk,offset pxrl
pxlegacy db 'legacy',0
px004 db 'dos-v004a',0
px009 db 'dos-v09-19',0
px010 db 'dos-v10-01a',0
pxrk db 'xxdp-rk05-1976',0
pxrl db 'xxdp-rl02-xm25',0

pxprofile:
 cmp ds:pxallow,1
 jne pxconf
 cmp ds:tprofile,0
 jne pxconf
 test cx,cx
 jz pxconf
 lodsb
 dec cx
 cmp al,':'
 jne pxconf
 call getw
 jc pxconf
 push si
 push cx
 mov ds:pxword,bx
 mov ds:pxwordlen,dx
 mov bx,2
pxprof1:
 mov si,ds:pxnames[bx]
 mov di,ds:pxword
 mov cx,ds:pxwordlen
pxprof2:
 lodsb
 test al,al
 jz pxprof4
 jcxz pxprof3
 mov ah,ds:[di]
 inc di
 dec cx
 or ah,20h
 cmp al,ah
 je pxprof2
pxprof3:
 add bx,2
 cmp bx,10d
 jbe pxprof1
 jmp pxconf
pxprof4:
 test cx,cx
 jnz pxprof3
 shr bx,1
 mov ds:tprofile,bx
 pop cx
 pop si
 ret

pxrawswitch:
 mov ds:pxraw,1
 ret
pxrawcheck:
 cmp ds:pxraw,0
 je pxrawok
 cmp ds:binflg,bin
 jne pxrawerr
 cmp ds:devflg,0
 jne pxrawerr
 mov bp,ds:indev
 cmp ss:dirget[bp],offset dbdg
 jne pxrawerr
 mov bp,ds:outdev
 cmp ss:dirinp[bp],offset dosdi
 jne pxrawerr
pxrawok:
 ret

pxmountcheck:
 mov ax,ds:tprofile
 mov ss:pxprof[bp],ax
 test ax,ax
 jz pxmountok
 cmp ss:hwtype[bp],hwfile
 jne pxconf
 cmp ss:ilimg[bp],0
 jne pxconf
 cmp ds:tpart,0
 jne pxconf
 cmp ax,5
 je pxmountrl
 cmp ss:fsys[bp],dosbat
 jne pxconf
 cmp ss:med[bp],rk05
 jne pxconf
 mov ax,4800d
 jmp short pxmountsize
pxmountrl:
 cmp ss:fsys[bp],xxdp
 jne pxconf
 cmp ss:med[bp],rl02
 jne pxconf
 mov ax,20480d
pxmountsize:
 cmp ss:totblk[bp],ax
 jne pxconf
 mov ss:pxphys[bp],ax
 mov ax,ss:totblk+2[bp]
 or ax,ss:totblk+4[bp]
 or ax,ss:totblk+6[bp]
 jnz pxconf
 ; Check actual image length, not only the selected medium's nominal size.
 mov bx,ss:handle[bp]
 xor cx,cx
 xor dx,dx
 mov ax,4202h
 int 21h
 jc pxconf
 mov bx,ax
 mov cx,dx
 mov ax,ss:pxphys[bp]
 mov dx,512d
 mul dx
 cmp ax,bx
 jne pxconf
 cmp dx,cx
 jne pxconf
pxmountok:
 ret

pxshow:
 cmp ss:dirget[bp],offset dbdg
 jne pxshowret
 call flush
 cram 'Profile: '
 mov bx,ss:pxprof[bp]
 shl bx,1
 mov si,ds:pxnames[bx]
pxshow1:
 lodsb
 test al,al
 jz pxshow2
 stosb
 jmp short pxshow1
pxshow2:
 cram ' (interpretation); physical '
 mov ax,ss:pxphys[bp]
 call pnum
 cram ', supported '
 mov ax,ss:numclu[bp]
 call pnum
pxshowret:
 ret

pxworkspace:
 cmp ds:pxmem,0
 jne pxworkret
 cmp ds:bigsiz+2,4
 jb pxnomem
 ja pxwork1
 cmp ds:bigsiz,8000h
 jb pxnomem
pxwork1:
 mov ax,ds:bigbuf
 mov ds:pxmem,ax
 add ax,1000h
 mov ds:pxmaps,ax
 add ax,800h
 mov ds:pxbuf,ax
 add ax,800h
 mov ds:pxpaths,ax
 add ax,2000h
 mov ds:bigbuf,ax
 sub ds:bigsiz+2,4
pxworkret:
 ret
pxnomem: cram '?DOS validation needs 288 KiB of available workspace',error

; AX=cluster. Read exactly one cluster into PXBUF:0; ES points there.
pxread:
 cmp ax,ss:numclu[bp]
 jae pxbad
 mov es,ds:pxbuf
 xor di,di
 mov cx,1
 call dbrclu
 jc pxbad
 cmp cx,ss:pcs[bp]
 jne pxbad
 ret

; Mark metadata once. AX=block, other registers preserved except flags.
pxmeta:
 push bx
 push es
 test ax,ax
 jz pxbad
 cmp ax,ss:numclu[bp]
 jae pxbad
 mov es,ds:pxmem
 mov bx,ax
 cmp byte ptr es:[bx],0
 jne pxbad
 mov byte ptr es:[bx],1
 pop es
 pop bx
 ret

; AX=block, ZF=0 if allocated; preserves AX,BX,CX,ES, clobbers DX.
pxused:
 push bx
 push cx
 push es
 mov bx,ax
 mov cx,ax
 and cx,7
 shr bx,1
 shr bx,1
 shr bx,1
 mov dl,1
 shl dl,cl
 mov es,ds:pxmaps
 test es:[bx],dl
 pop es
 pop cx
 pop bx
 ret

; DI=path index, returns ES:BX slot (128 KiB, no 16-bit wrap).
pxpath:
 mov dx,ds:pxpaths
 mov bx,di
 shl bx,1
 jnc pxpath1
 add dx,1000h
pxpath1:
 mov es,dx
 ret

; Add AX=first UFD, DX=UIC. Index memory is bounded independently of media.
pxaddufd:
 push es
 push bx
 push cx
 push di
 mov es,ds:pxmaps
 mov cx,ds:pxnufd
 mov di,16642d
pxuiccheck:
 jcxz pxuicunique
 cmp es:[di],dx
 je pxbad
 add di,4
 loop pxuiccheck
pxuicunique:
 mov bx,ds:pxnufd
 cmp bx,4000d
 jae pxbad
 shl bx,1
 shl bx,1
 mov es,ds:pxmaps
 mov es:[bx+16640d],ax
 mov es:[bx+16642d],dx
 inc ds:pxnufd
 pop di
 pop cx
 pop bx
 pop es
 ret

pxensure:
 cmp ds:pxcache,bp
 je pxensureret
 call pxvalidate
pxensureret:
 ret

pxvalidate:
 pxsave
 call pxworkspace
 mov ds:pxcache,0
 mov ss:pxunsafevol[bp],0
 mov ax,ss:pxphys[bp]
 test ax,ax
 jnz pxval0
 mov ax,ss:numclu[bp]
 cmp ss:pcs[bp],512d
 jne pxvalphysical
 mov ax,ss:totblk[bp]
pxvalphysical:
 mov ss:pxphys[bp],ax
pxval0:
 mov ss:numclu[bp],ax
 cmp ax,2
 jb pxbad
 mov es,ds:pxmem
 xor di,di
 xor ax,ax
 mov cx,8000h
 rep stosw
 mov byte ptr es:[0],1
 mov es,ds:pxmaps
 xor di,di
 mov cx,16384d
 rep stosw
 mov ds:pxnufd,ax
 mov ds:pxnmap,ax
 mov ds:pxpre,ax
 mov ds:pxexpectmaps,ax
 mov ds:pxexpectufd,ax
 mov ax,1
 cmp ss:med[bp],tu56
 jne pxval1
 mov ax,64d
pxval1:
 call pxmeta
 call pxread
 mov ax,es:[0]
 cmp ss:fsys[bp],xxdp
 je pxcombined
 cmp ss:pxprof[bp],5
 je pxconf
 mov dx,es:[4]
 mov ss:bitmap[bp],dx
 mov ds:pxfirstmap,dx
 mov ds:pxwalk,ax
pxmfdloop:
 mov ax,ds:pxwalk
 test ax,ax
 jz pxmapsbegin
 call pxmeta
 call pxread
 mov ax,es:[0]
 mov ds:pxwalk,ax
 mov ds:pxoffset,2
 ; Read again per entry: nested UFD reads must not invalidate this buffer.
 mov ax,ss:pxphys[bp]
pxmfdentry:
 mov bx,ds:pxoffset
 mov ax,bx
 add ax,8d
 jc pxbad
 cmp ax,ss:pcs[bp]
 ja pxmfdloop
 mov ds:pxoffset,ax
 mov dx,es:[bx]
 test dx,dx
 jz pxmfdentry
 cmp word ptr es:[bx+4],9d
 jne pxbad
 mov ax,es:[bx+2]
 call pxaddufd
 jmp short pxmfdentry
pxcombined:
 test ax,ax
 jnz pxbad
 mov ax,ss:pxprof[bp]
 test ax,ax
 jz pxcomb1
 cmp ax,5
 jne pxconf
pxcomb1:
 mov ax,es:[14d]
 cmp ax,2
 jb pxbad
 cmp ax,ss:pxphys[bp]
 ja pxbad
 mov ss:numclu[bp],ax
 cmp ss:pxprof[bp],5
 jne pxcomb2
 cmp ax,20460d
 jne pxconf
 cmp ss:pxphys[bp],20480d
 jne pxconf
pxcomb2:
 mov ax,es:[16d]
 cmp ax,2
 jb pxbad
 cmp ax,ss:numclu[bp]
 ja pxbad
 mov ds:pxpre,ax
 mov ax,es:[8d]
 mov ds:pxexpectmaps,ax
 mov ax,es:[4]
 mov ds:pxexpectufd,ax
 test ax,ax
 jz pxbad
 mov ax,es:[6]
 mov ss:bitmap[bp],ax
 mov ds:pxfirstmap,ax
 mov ax,es:[2]
 mov dx,101h
 call pxaddufd
pxmapsbegin:
 mov ax,ds:pxfirstmap
 mov ds:pxmapped,0
pxmaploop:
 test ax,ax
 jz pxmapend
 cmp ds:pxnmap,128d
 jae pxbad
 call pxmeta
 push ax
 call pxread
 pop ax
 mov bx,ds:pxnmap
 shl bx,1
 push es
 mov es,ds:pxmaps
 mov es:[bx+16384d],ax
 pop es
 inc ds:pxnmap
 mov ax,es:[2]
 cmp ax,ds:pxnmap
 jne pxbad
 mov ax,es:[6]
 cmp ax,ds:pxfirstmap
 jne pxbad
 mov cx,es:[4]
 test cx,cx
 jz pxbad
 mov ax,ss:pcs[bp]
 sub ax,8d
 shr ax,1
 cmp cx,ax
 ja pxbad
 cmp ss:pxprof[bp],0
 je pxmapcopy
 cmp cx,60d
 jne pxbad
pxmapcopy:
 mov ax,es:[0]
 mov ds:pxwalk,ax
 mov di,ds:pxmapped
 mov ax,cx
 shl ax,1
 add ax,di
 jc pxbad
 cmp ax,8192d
 ja pxbad
 mov ds:pxmapped,ax
 push ds
 push es
 pop ds
 mov es,ss:pxmaps
 mov si,8d
 rep movsw
 pop ds
 mov ax,ds:pxwalk
 jmp pxmaploop
pxmapend:
 cmp ds:pxnmap,0
 je pxbad
 mov ax,ds:pxexpectmaps
 test ax,ax
 jz pxmapcover
 cmp ax,ds:pxnmap
 jne pxbad
pxmapcover:
 mov ax,ss:numclu[bp]
 dec ax
 mov cl,3
 shr ax,cl
 cmp ax,ds:pxmapped
 jae pxbad
 mov ds:pxufdi,0
 mov ds:pxufdblocks,0
pxufdnext:
 mov bx,ds:pxufdi
 cmp bx,ds:pxnufd
 jae pxufddone
 inc ds:pxufdi
 shl bx,1
 shl bx,1
 mov es,ds:pxmaps
 mov ax,es:[bx+16640d]
pxufdloop:
 test ax,ax
 jz pxufdnext
 call pxmeta
 inc ds:pxufdblocks
 call pxread
 mov ax,es:[0]
 jmp short pxufdloop
pxufddone:
 mov ax,ds:pxexpectufd
 test ax,ax
 jz pxreserve
 cmp ax,ds:pxufdblocks
 jne pxbad
pxreserve:
 mov es,ds:pxmem
 xor di,di
 mov cx,ds:pxpre
 mov al,1
 rep stosb
 cmp ss:pxprof[bp],4
 jne pxreserved
 mov di,4784d
 mov cx,16d
 rep stosb
pxreserved:
 xor ax,ax
pxreservedloop:
 mov bx,ax
 cmp byte ptr es:[bx],1
 jne pxreservednext
 call pxused
 jz pxbad
pxreservednext:
 inc ax
 cmp ax,ss:numclu[bp]
 jb pxreservedloop
 ; Second pass: all metadata is known before any file ownership is accepted.
 mov ds:pxufdi,0
pxfilesnext:
 mov bx,ds:pxufdi
 cmp bx,ds:pxnufd
 jae pxvalidated
 inc ds:pxufdi
 shl bx,1
 shl bx,1
 mov es,ds:pxmaps
 mov ax,es:[bx+16640d]
 mov ds:pxufdblock,ax
 ; A bounded 5120-slot name table occupies unused space after the 512-byte
 ; read buffer. Larger legacy clusters remain read-only for mutation.
 cmp ss:pcs[bp],512d
 jne pxfilesblock
 mov es,ds:pxbuf
 mov di,1024d
 xor ax,ax
 mov cx,15360d
 rep stosw
pxfilesblock:
 mov ax,ds:pxufdblock
 test ax,ax
 jz pxfilesnext
 call pxread
 mov ax,es:[0]
 mov ds:pxufdnextblock,ax
 mov ds:pxoffset,2
pxfilesentry:
 mov ax,ds:pxufdblock
 call pxread
 mov si,ds:pxoffset
 mov ax,si
 add ax,18d
 jc pxbad
 cmp ax,ss:pcs[bp]
 ja pxfilesendblock
 mov ds:pxoffset,ax
 mov ax,es:[si]
 or ax,es:[si+2]
 or ax,es:[si+4]
 jz pxfilesentry
 call pxnamecheck
 call pxloadentry
 call pxcheckentry
 jc pxfileinvalid
 ; PXPATHS contains only a complete, acyclic, allocated file.
 xor di,di
pxownership:
 cmp di,ds:pxentry+12d
 jae pxfilesentry
 call pxpath
 mov ax,es:[bx]
 mov bx,ax
 mov es,ds:pxmem
 cmp byte ptr es:[bx],0
 jne pxshared
 mov byte ptr es:[bx],2
 jmp short pxownnext
pxshared:
 mov byte ptr es:[bx],3
 mov ss:pxunsafevol[bp],1
pxownnext:
 inc di
 jmp short pxownership
pxfileinvalid:
 mov ss:pxunsafevol[bp],1
 jmp pxfilesentry
pxfilesendblock:
 mov ax,ds:pxufdnextblock
 mov ds:pxufdblock,ax
 jmp pxfilesblock
pxvalidated:
 mov ds:pxcache,bp
 pxrest
 ret

pxnamecheck:
 cmp ss:pcs[bp],512d
 jne pxnameret
 pxsave
 mov ax,es:[si]
 xor ax,es:[si+2]
 xor ax,es:[si+4]
 xor dx,dx
 mov bx,5120d
 div bx
 mov ax,dx
 mov bx,6
 mul bx
 mov di,ax
 add di,1024d
 mov cx,5120d
pxnameprobe:
 mov ax,es:[di]
 or ax,es:[di+2]
 or ax,es:[di+4]
 jz pxnameinsert
 mov ax,es:[si]
 cmp ax,es:[di]
 jne pxnamenext
 mov ax,es:[si+2]
 cmp ax,es:[di+2]
 jne pxnamenext
 mov ax,es:[si+4]
 cmp ax,es:[di+4]
 je pxbad
pxnamenext:
 add di,6
 cmp di,31744d
 jb pxnamecontinue
 mov di,1024d
pxnamecontinue:
 loop pxnameprobe
 cram '?DOS directory exceeds 5120-name validation capacity',error
pxnameinsert:
 mov ax,es:[si]
 mov es:[di],ax
 mov ax,es:[si+2]
 mov es:[di+2],ax
 mov ax,es:[si+4]
 mov es:[di+4],ax
 pxrest
pxnameret:
 ret

; Copy ES:SI's nine words to stable storage; ES restored.
pxloadentry:
 push ds
 push es
 pop ds
 push ss
 pop es
 mov di,offset pxentry
 mov cx,9d
 rep movsw
 pop ds
 ret

; Validate PXENTRY independently of EOF; CF=1 for an invalid file.
; Path is bounded by physical geometry and a 65536-bit visited map.
pxcheckentry:
 mov ds:pxlastindex,-1
 mov ax,ds:pxentry+12d
 cmp ax,ss:numclu[bp]
 ja pxfilebad
 test ax,ax
 jnz pxcheckbegin
 mov ax,ds:pxentry+10d
 or ax,ds:pxentry+14d
 jnz pxfilebad
 clc
 ret
pxcheckbegin:
 mov es,ds:pxmaps
 mov di,8192d
 xor ax,ax
 mov cx,4096d
 rep stosw
 mov ax,ds:pxentry+10d
 mov ds:pxcurrent,ax
 mov ds:pxindex,0
pxcheckloop:
 mov ax,ds:pxcurrent
 test ax,ax
 jz pxfilebad
 cmp ax,ss:numclu[bp]
 jae pxfilebad
 call pxused
 jz pxfilebad
 mov bx,ax
 mov es,ds:pxmem
 cmp byte ptr es:[bx],1
 je pxfilebad
 mov bx,ax
 mov cx,ax
 and cx,7
 shr bx,1
 shr bx,1
 shr bx,1
 mov dl,1
 shl dl,cl
 mov es,ds:pxmaps
 test es:[bx+8192d],dl
 jnz pxfilebad
 or es:[bx+8192d],dl
 mov di,ds:pxindex
 cmp ax,ds:pxentry+14d
 jne pxchecksave
 mov ds:pxlastindex,di
pxchecksave:
 call pxpath
 mov es:[bx],ax
 test ds:pxentry+6,8000h
 jnz pxcheckcontig
 call pxread
 mov ax,es:[0]
 jmp short pxchecknext
pxcheckcontig:
 inc ax
 jz pxfilebad
pxchecknext:
 mov ds:pxcurrent,ax
 inc ds:pxindex
 mov ax,ds:pxindex
 cmp ax,ds:pxentry+12d
 jb pxcheckloop
 test ds:pxentry+6,8000h
 jnz pxfilegood
 cmp ds:pxcurrent,0
 jne pxfilebad
pxfilegood:
 clc
 ret
pxfilebad:
 stc
 ret

; Return PXBYTES as the selected stream size. PXENTRY and PXLASTINDEX validated.
pxendpoint:
 mov bx,ss:pcs[bp]
 test ds:pxentry+6,8000h
 jnz pxendpoint1
 sub bx,2
pxendpoint1:
 mov ax,ds:pxentry+12d
 mul bx
 mov ds:pxbytes,ax
 mov ds:pxbytes+2,dx
 cmp ds:pxraw,0
 jne pxendpointok
 cmp ss:pxprof[bp],4
 jae pxendpointunlocked
 test ds:pxentry+16d,8000h
 jnz pxeof
pxendpointunlocked:
 cmp ss:pxprof[bp],0
 je pxendpointfull
 cmp ss:pxprof[bp],1
 je pxendpointfull
 cmp ss:pxprof[bp],4
 jae pxendpointfull
 cmp ds:pxentry+12d,0
 jne pxendpointlater
 cmp ds:pxentry+8d,0
 jne pxeof
 jmp short pxendpointok
pxendpointlater:
 mov cx,ds:pxentry+8d
 cmp cx,ss:pcs[bp]
 ja pxeof
 test ds:pxentry+6,8000h
 jz pxendpointlinked
 test cx,cx
 jnz pxendpointlast
 cmp ds:pxentry+14d,0
 jne pxendpointzero
 xor ax,ax
 xor dx,dx
 jmp short pxendpointstore
pxendpointzero:
 mov cx,ss:pcs[bp]
 jmp short pxendpointlast
pxendpointlinked:
 cmp cx,2
 jb pxeof
 sub cx,2
pxendpointlast:
 mov ax,ds:pxlastindex
 cmp ax,-1
 je pxeof
 mul bx
 add ax,cx
 adc dx,0
pxendpointstore:
 mov ds:pxbytes,ax
 mov ds:pxbytes+2,dx
 jmp short pxendpointok
pxendpointfull:
 mov ax,ds:pxentry+12d
 test ax,ax
 jz pxendpointok
 dec ax
 cmp ax,ds:pxlastindex
 jne pxeof
pxendpointok:
 ret

; Stable source entry captured by DBDG. Called before creating COPY output.
pxsource:
 mov ds:pxcopy,0
 mov bp,ds:indev
 cmp ss:dirget[bp],offset dbdg
 jne pxsourceret
 call pxprepare
pxsourceret:
 ret
pxprepare:
 pxsave
 call pxensure
 push ds
 pop es
 mov si,offset pxinput
 mov di,offset pxentry
 mov cx,9d
 rep movsw
 call pxcheckentry
 jc pxbad
 xor di,di
pxcrosscheck:
 cmp di,ds:pxentry+12d
 jae pxsourceend
 call pxpath
 mov bx,es:[bx]
 mov es,ds:pxmem
 cmp byte ptr es:[bx],3
 je pxbad
 inc di
 jmp short pxcrosscheck
pxsourceend:
 call pxendpoint
 mov ds:pxcopy,0
 mov ax,ds:pxlastindex
 mov ds:pxinputlast,ax
 cmp ds:pxraw,0
 jne pxsourcesize
 cmp ds:binflg,bin
 jne pxsourcesize
 cmp ds:contig,0
 jne pxsourcesize
 mov bx,ds:outdev
 test bx,bx
 jz pxsourcesize
 cmp word ptr ss:dirget[bx],offset dbdg
 jne pxsourcesize
 mov ax,ss:pxprof[bp]
 test ax,ax
 jz pxsourcesize
 cmp ax,ss:pxprof[bx]
 jne pxsourcesize
 mov ds:pxcopy,1
 mov bx,ss:pcs[bp]
 test ds:pxentry+6,8000h
 jnz pxsourcefull
 sub bx,2
pxsourcefull:
 mov ax,ds:pxentry+12d
 mul bx
 mov ds:pxbytes,ax
 mov ds:pxbytes+2,dx
pxsourcesize:
 mov ax,ds:pxbytes
 mov dx,ds:pxbytes+2
 mov ds:fbcnt,ax
 mov ds:fbcnt+2,dx
 mov ds:pxleft,ax
 mov ds:pxleft+2,dx
 mov ds:pxprepared,1
 pxrest
 ret

pxcapture:
 ; DS:SI points at entry, preserve caller's registers and flags.
 pushf
 pxsave
 mov di,offset pxinput
 mov cx,9d
 rep movsw
 mov ds:pxprepared,0
 pxrest
 popf
 ret

pxopen:
 cmp ds:pxprepared,0
 jne pxopen1
 call pxprepare
pxopen1:
 mov ax,ds:pxinput+10d
 mov ds:iblk,ax
 mov ax,ds:pxinput+12d
 mov ds:isize,ax
 clc
 ret

pxreadfile:
 mov ax,ds:pxleft
 or ax,ds:pxleft+2
 jz pxreadeof
 cmp cx,ss:pcs[bp]
 jb pxreadeob
 cmp ds:isize,0
 je pxbad
 push es
 push di
 mov ax,ds:iblk
 call pxread
 dec ds:isize
 mov si,0
 mov cx,ss:pcs[bp]
 test ds:pxinput+6,8000h
 jnz pxreadcontig
 mov ax,es:[0]
 mov ds:iblk,ax
 add si,2
 sub cx,2
 jmp short pxreadcount
pxreadcontig:
 inc ds:iblk
pxreadcount:
 cmp ds:pxleft+2,0
 jne pxreadcopy
 cmp cx,ds:pxleft
 jbe pxreadcopy
 mov cx,ds:pxleft
pxreadcopy:
 sub ds:pxleft,cx
 sbb ds:pxleft+2,0
 mov bx,cx
 push ds
 push es
 pop ds
 pop dx
 pop di
 pop es
 push di
 rep movsb
 mov ds,dx
 pop si
 mov cx,bx
 cmp ds:binflg,bin
 jne pxreadtext
 clc
 ret
pxreadtext:
 callr strip
pxreadeof:
 xor ax,ax
 stc
 ret
pxreadeob:
 or ax,1
 stc
 ret

; All predictable rejections precede writes. Only the in-memory bitmap is
; changed during allocation preflight. Existing replacement data remains live
; until the complete new file has been written and its entry prepared.
pxmutate:
 cmp ss:pcs[bp],512d
 jne pxconf
 call pxensure
 cmp ss:pxunsafevol[bp],0
 jne pxunsafe
 ret

; Set/clear the in-memory allocation bit, AX=block, DL=0/1.
pxbit:
 push ax
 push bx
 push cx
 push dx
 push es
 mov dh,dl
 mov bx,ax
 mov cx,ax
 and cx,7
 shr bx,1
 shr bx,1
 shr bx,1
 mov al,1
 shl al,cl
 mov es,ds:pxmaps
 test dh,dh
 jz pxbitclear
 or es:[bx],al
 jmp short pxbitdone
pxbitclear:
 not al
 and es:[bx],al
pxbitdone:
 pop es
 pop dx
 pop cx
 pop bx
 pop ax
 ret

pxcreate:
 call pxmutate
 mov ds:pxshrank,0
 mov ds:pxouttype,0
 cmp ds:contig,0
 je pxcreatecopy
 mov ds:pxouttype,8000h
pxcreatecopy:
 cmp ds:pxcopy,0
 je pxcreatelayout
 mov ax,ds:pxinput+6
 and ax,8000h
 mov ds:pxouttype,ax
pxcreatelayout:
 mov ds:pxpayload,510d
 cmp ds:pxouttype,0
 je pxcreatesize
 cmp ss:pxprof[bp],5
 je pxcontigerr
 mov ds:pxpayload,512d
 cmp ss:pxprof[bp],4
 jne pxcreatesize
 mov ax,ds:fbcnt
 or ax,ds:fbcnt+2
 jz pxcontigerr
pxcreatesize:
 mov ax,ds:fbcnt
 mov dx,ds:fbcnt+2
 call pxblockcount
 cmp ds:pxcopy,0
 je pxcreaten
 mov ax,ds:pxinput+12d
pxcreaten:
 mov ds:pxoutcount,ax
 mov ds:pxoutindex,0
 mov ds:pxwritten,0
 mov ds:pxwritten+2,0
 mov ds:pxnewdir,0
 mov ds:pxoldpresent,0
 mov ds:pxslotblock,0
 ; Locate a free slot, recording its real predecessor if growth is required.
 push ds
 pop es
 call dbslot
 jc pxcreateslotgrow
 mov ax,ds:dbblk[si]
 mov ds:pxslotblock,ax
 mov ds:pxslotword,bx
 jmp short pxcreateold
pxcreateslotgrow:
 mov dx,ds:dbblk[si]
 mov ds:pxparent,dx
 test ax,ax
 jnz pxcreateparent
 add bx,2
 mov ds:pxparentword,bx
 jmp short pxcreateold
pxcreateparent:
 mov ds:pxparentword,0
pxcreateold:
 call dbfd
 mov ds:pxwalk,ax
pxoldblock:
 mov ax,ds:pxwalk
 test ax,ax
 jz pxoldend
 xor cl,cl
 call dbdir
 mov ax,ds:dbdat[si]
 mov ds:pxwalk,ax
 mov bx,2
pxoldentry:
 mov ax,bx
 add ax,18d
 cmp ax,ss:pcs[bp]
 ja pxoldblock
 mov ax,ds:dbdat[bx+si]
 cmp ax,ds:rtfile
 jne pxoldnext
 mov ax,ds:dbdat+2[bx+si]
 cmp ax,ds:rtfile+2
 jne pxoldnext
 mov ax,ds:dbdat+4[bx+si]
 cmp ax,ds:rtfile+4
 jne pxoldnext
 cmp ds:pxoldpresent,0
 jne pxbad
 mov ds:pxoldpresent,1
 mov ax,ds:dbblk[si]
 mov ds:pxslotblock,ax
 mov ds:pxslotword,bx
 push si
 lea si,ds:dbdat[bx+si]
 mov di,offset pxoldentrydata
 mov cx,9d
 rep movsw
 pop si
pxoldnext:
 add bx,18d
 jmp short pxoldentry
pxoldend:
 cmp ds:pxslotblock,0
 jne pxallocate
 cmp ss:pxprof[bp],4
 jae pxdirfull
 cmp ss:fsys[bp],xxdp
 je pxdirfull
 mov ds:pxnewdir,-1
pxallocate:
 ; Select every output cluster without touching disk/cache metadata.
 mov ds:pxscan,1
 mov ds:pxselected,0
 mov ds:pxrun,0
pxallocloop:
 mov ax,ds:pxselected
 cmp ax,ds:pxoutcount
 jae pxallocdir
 mov ax,ds:pxscan
 cmp ax,ss:numclu[bp]
 jae pxnospace
 call pxused
 jnz pxallocused
 cmp ds:pxouttype,0
 jne pxallocrun
 mov di,ds:pxselected
 call pxpath
 mov es:[bx],ax
 mov dl,1
 call pxbit
 inc ds:pxselected
 jmp short pxallocnext
pxallocrun:
 inc ds:pxrun
 mov bx,ds:pxrun
 cmp bx,ds:pxoutcount
 jb pxallocnext
 sub ax,bx
 inc ax
 mov ds:pxfirstout,ax
 xor di,di
pxalloccontig:
 call pxpath
 mov es:[bx],ax
 mov dl,1
 call pxbit
 inc ax
 inc di
 cmp di,ds:pxoutcount
 jb pxalloccontig
 mov ds:pxselected,di
 jmp short pxallocdir
pxallocused:
 mov ds:pxrun,0
pxallocnext:
 inc ds:pxscan
 jmp pxallocloop
pxallocdir:
 cmp ds:pxnewdir,0
 je pxcreated
 mov ax,1
pxdirscan:
 cmp ax,ss:numclu[bp]
 jae pxnospace
 call pxused
 jz pxdirfound
 inc ax
 jmp short pxdirscan
pxdirfound:
 mov ds:pxnewdir,ax
 mov dl,1
 call pxbit
pxcreated:
 push ds
 pop es
 ret
pxdirfull:
 mov ds:pxcache,0
 cram '?Fixed XXDP directory is full',error
pxnospace:
 mov ds:pxcache,0
 cram '?No space for complete output allocation; disk unchanged',error

; DX:AX=bytes -> AX=clusters. No division overflow or 16-bit wrap.
pxblockcount:
 cmp dx,ds:pxpayload
 jae pxnospace
 div ds:pxpayload
 cmp ds:pxouttype,0
 jne pxcountcontig
 cmp ss:pxprof[bp],0
 je pxcountceil
 inc ax
 jz pxnospace
 ret
pxcountcontig:
 test dx,dx
 jnz pxcountadd
 test ax,ax
 jz pxcountadd
 ret
pxcountceil:
 test dx,dx
 jz pxcountret
pxcountadd:
 inc ax
 jz pxnospace
pxcountret:
 ret

pxwritefile:
 mov ds:pxconsumed,0
pxwriteloop:
 cmp cx,ds:pxpayload
 jb pxwritereturn
 push cx
 mov cx,ds:pxpayload
 call pxwriteunit
 pop cx
 mov ax,ds:pxpayload
 add si,ax
 sub cx,ax
 add ds:pxconsumed,ax
 jmp short pxwriteloop
pxwritereturn:
 mov cx,ds:pxconsumed
 ret

; ES:SI source, CX<=payload. Always write a completely zero-filled block.
pxwriteunit:
 pxsave
 mov ds:pxtake,cx
 mov ds:pxsourceoff,si
 mov ax,es
 mov ds:pxsourceseg,ax
 mov di,ds:pxoutindex
 cmp di,ds:pxoutcount
 jae pxwritefail
 call pxpath
 mov ax,es:[bx]
 mov ds:pxwriteblock,ax
 xor ax,ax
 push ds
 pop es
 mov di,offset buf
 mov cx,256d
 rep stosw
 cmp ds:pxouttype,0
 jne pxwritebytes
 mov di,ds:pxoutindex
 inc di
 cmp di,ds:pxoutcount
 jae pxwritebytes
 call pxpath
 mov ax,es:[bx]
 mov word ptr ds:buf,ax
pxwritebytes:
 mov cx,ds:pxtake
 mov di,offset buf
 cmp ds:pxouttype,0
 jne pxwritecopy
 add di,2
pxwritecopy:
 push ds
 pop es
 mov si,ds:pxsourceoff
 mov ds,ds:pxsourceseg
 rep movsb
 push ss
 pop ds
 mov ax,ds:pxwriteblock
 mov cx,1
 mov si,offset buf
 call dbwclu
 jc pxwritefail
 cmp cx,512d
 jne pxwritefail
 inc ds:pxoutindex
 mov ax,ds:pxtake
 add ds:pxwritten,ax
 adc ds:pxwritten+2,0
 pxrest
 ret

pxwritetail:
 ; ASCII conversion can shorten the estimate. Free unused reservations before
 ; committing a bitmap, while preserving the explicit same-profile allocation.
 mov ax,ds:pxwritten
 mov dx,ds:pxwritten+2
 add ax,cx
 adc dx,0
 cmp ds:pxcopy,0
 jne pxwritetail1
 push cx
 call pxblockcount
 pop cx
 cmp ax,ds:pxoutcount
 ja pxwritefail
 mov ds:pxfinalcount,ax
 cmp ax,ds:pxoutcount
 je pxshrinksave
 mov ds:pxshrank,1
pxshrinksave:
 pxsave
 mov di,ax
pxshrink:
 cmp di,ds:pxoutcount
 jae pxshrinkend
 call pxpath
 mov ax,es:[bx]
 xor dl,dl
 call pxbit
 inc di
 jmp short pxshrink
pxshrinkend:
 pxrest
 mov ax,ds:pxfinalcount
 mov ds:pxoutcount,ax
pxwritetail1:
 cmp cx,ds:pxpayload
 jae pxwritefail
 mov ax,ds:pxoutindex
 cmp ax,ds:pxoutcount
 jae pxwritetailend
 call pxwriteunit
 xor cx,cx
 jmp short pxwritetail1
pxwritetailend:
 test cx,cx
 jnz pxwritefail
 cmp ds:pxshrank,0
 je pxwritetailret
 cmp ds:pxouttype,0
 jne pxwritetailret
 cmp ds:pxoutcount,0
 je pxwritetailret
 ; The previously written full final block may still point at a discarded
 ; estimate-only reservation. Close that link without changing its payload.
 pxsave
 mov di,ds:pxoutcount
 dec di
 call pxpath
 mov ax,es:[bx]
 mov ds:pxwriteblock,ax
 call pxread
 mov word ptr es:[0],0
 mov ax,ds:pxwriteblock
 mov cx,1
 xor si,si
 call dbwclu
 jc pxwritefail
 pxrest
pxwritetailret:
 ret

; Persist bitmap payloads, preserving every header and unused byte.
pxflushmaps:
 mov ds:pxmapindex,0
 mov ds:pxmapoffset,0
pxflushmaploop:
 mov bx,ds:pxmapindex
 cmp bx,ds:pxnmap
 jae pxflushmapend
 shl bx,1
 mov es,ds:pxmaps
 mov ax,es:[bx+16384d]
 mov ds:pxwriteblock,ax
 call pxread
 mov cx,es:[4]
 push cx
 mov si,ds:pxmapoffset
 mov di,8d
 push ds
 mov ds,ds:pxmaps
 rep movsw
 pop ds
 pop cx
 shl cx,1
 add ds:pxmapoffset,cx
 mov ax,ds:pxwriteblock
 mov cx,1
 xor si,si
 call dbwclu
 jc pxwritefail
 cmp cx,512d
 jne pxwritefail
 inc ds:pxmapindex
 jmp short pxflushmaploop
pxflushmapend:
 push ds
 pop es
 ret

; PXOLDENTRYDATA is a fully validated old allocation. Only in-memory bits
; are released here, after new data is complete; no filename has been removed.
pxfreeold:
 mov ax,ds:pxoldentrydata+10d
 mov ds:pxfreeblock,ax
 mov ax,ds:pxoldentrydata+12d
 mov ds:pxfreecount,ax
pxfreeoldloop:
 cmp ds:pxfreecount,0
 je pxfreeoldend
 mov ax,ds:pxfreeblock
 xor dl,dl
 call pxbit
 test ds:pxoldentrydata+6,8000h
 jnz pxfreeoldcontig
 call pxread
 mov ax,es:[0]
 jmp short pxfreeoldnext
pxfreeoldcontig:
 inc ax
pxfreeoldnext:
 mov ds:pxfreeblock,ax
 dec ds:pxfreecount
 jmp short pxfreeoldloop
pxfreeoldend:
 push ds
 pop es
 ret

pxclosefile:
 mov ax,ds:pxoutindex
 cmp ax,ds:pxoutcount
 jne pxwritefail
 cmp ds:pxoldpresent,0
 je pxcloseprepare
 call pxfreeold
pxcloseprepare:
 ; Construct all nine words before publishing any directory change.
 mov di,offset pxoutentry
 mov si,offset rtfile
 mov cx,3
 rep movsw
 xor ax,ax
 cmp ds:fdatf,al
 je pxclosedate
 call encdos
 cmp dx,32d
 jbe pxclosedate1
 add bx,366d
 sub dx,33d
 cmp dx,32d
 jbe pxclosedate1
 mov dx,32d
pxclosedate1:
 mov ax,1000d
 mul dx
 add ax,bx
pxclosedate:
 and ax,7FFFh
 or ax,ds:pxouttype
 mov ds:pxoutentry+6,ax
 mov ds:pxoutentry+8d,0
 mov ds:pxoutentry+10d,0
 mov ax,ds:pxoutcount
 mov ds:pxoutentry+12d,ax
 mov ds:pxoutentry+14d,0
 mov ds:pxoutentry+16d,233
 cmp ss:pxprof[bp],4
 jb pxclosefirst
 mov ds:pxoutentry+16d,0
pxclosefirst:
 test ax,ax
 jz pxclosecopymeta
 xor di,di
 call pxpath
 mov ax,es:[bx]
 mov ds:pxoutentry+10d,ax
 mov di,ds:pxoutcount
 dec di
 call pxpath
 mov ax,es:[bx]
 mov ds:pxoutentry+14d,ax
pxclosecopymeta:
 cmp ds:pxcopy,0
 je pxclosenewmeta
 mov ax,ds:pxinput+6
 mov ds:pxoutentry+6,ax
 mov ax,ds:pxinput+8d
 mov ds:pxoutentry+8d,ax
 mov ax,ds:pxinput+16d
 and ax,7FFFh
 mov ds:pxoutentry+16d,ax
 cmp ss:pxprof[bp],4
 jb pxclosecopylast
 mov ds:pxoutentry+16d,0
pxclosecopylast:
 mov ds:pxoutentry+14d,0
 cmp ds:pxinput+14d,0
 je pxclosepublish
 mov di,ds:pxinputlast
 call pxpath
 mov ax,es:[bx]
 mov ds:pxoutentry+14d,ax
 jmp short pxclosepublish
pxclosenewmeta:
 cmp ss:pxprof[bp],2
 jb pxclosepublish
 cmp ss:pxprof[bp],3
 ja pxclosepublish
 mov ax,ds:pxwritten
 mov dx,ds:pxwritten+2
 cmp ds:pxouttype,0
 jne pxclosecontigeof
 div ds:pxpayload
 add dx,2
 mov ds:pxoutentry+8d,dx
 jmp short pxclosepublish
pxclosecontigeof:
 mov bx,ax
 or bx,dx
 jnz pxclosecontignonempty
 mov ds:pxoutentry+14d,0
 jmp short pxclosepublish
pxclosecontignonempty:
 sub ax,1
 sbb dx,0
 div ds:pxpayload
 inc dx
 mov ds:pxoutentry+8d,dx
 mov di,ax
 call pxpath
 mov ax,es:[bx]
 mov ds:pxoutentry+14d,ax
pxclosepublish:
 call pxflushmaps
 mov ax,ds:pxnewdir
 test ax,ax
 jz pxcloseentry
 ; Prepare new UFD, then link its actual predecessor (never block zero).
 mov ds:pxslotblock,ax
 mov ds:pxslotword,2
 mov cl,1
 call dbdir
 lea di,ds:dbdat[si]
 xor ax,ax
 mov cx,256d
 rep stosw
 mov ds:dbdrt[si],1
 mov ax,ds:pxparent
 xor cl,cl
 call dbdir
 mov bx,ds:pxparentword
 mov ax,ds:pxnewdir
 mov ds:dbdat[bx+si],ax
 mov ds:dbdrt[si],1
pxcloseentry:
 mov ax,ds:pxslotblock
 xor cl,cl
 call dbdir
 mov bx,ds:pxslotword
 lea di,ds:dbdat[bx+si]
 mov ds:dbdrt[si],1
 mov si,offset pxoutentry
 mov cx,9d
 rep movsw
 call pxfinishmutation
 ret

pxdelete:
 call pxmutate
 mov ax,ss:dirwnd[bp]
 xor cl,cl
 call dbdir
 mov bx,ds:inent
 sub bx,ss:extra[bp]
 mov ax,ds:dbblk[si]
 mov ds:pxslotblock,ax
 mov ds:pxslotword,bx
 lea si,ds:dbdat[bx+si]
 mov di,offset pxoldentrydata
 mov cx,9d
 rep movsw
 call pxfreeold
 call pxflushmaps
 mov ax,ds:pxslotblock
 xor cl,cl
 call dbdir
 mov bx,ds:pxslotword
 lea di,ds:dbdat[bx+si]
 xor ax,ax
 mov cx,9d
 rep stosw
 mov ds:dbdrt[si],1
 call pxfinishmutation
 ret

pxfinishmutation:
 call dbdf
 mov ds:pxcache,0
 cmp ss:hwtype[bp],hwfile
 jne pxfinishret
 mov bx,ss:handle[bp]
 mov ax,6800h
 int 21h
 jc pxwritefail
pxfinishret:
 ret
pxwritefail:
 mov ds:pxcache,0
 mov ss:dirfin[bp],offset cret
 mov ss:create[bp],offset rodev
 mov ss:delfil[bp],offset rodev
 mov ss:wrblk[bp],offset rodev
 cram '?Write/flush failure; partial update possible; remount read-only',error

pxouttype dw 0
pxallow dw 0
pxshrank dw 0
pxpayload dw 0
pxoutcount dw 0
pxoutindex dw 0
pxwritten dw 2 dup(0)
pxconsumed dw 0
pxtake dw 0
pxsourceoff dw 0
pxsourceseg dw 0
pxwriteblock dw 0
pxslotblock dw 0
pxslotword dw 0
pxnewdir dw 0
pxparent dw 0
pxparentword dw 0
pxoldpresent dw 0
pxoldentrydata dw 9d dup(0)
pxoutentry dw 9d dup(0)
pxscan dw 0
pxselected dw 0
pxrun dw 0
pxfirstout dw 0
pxfinalcount dw 0
pxmapindex dw 0
pxmapoffset dw 0
pxfreeblock dw 0
pxfreecount dw 0

pxmem dw 0
pxmaps dw 0
pxbuf dw 0
pxpaths dw 0
pxcache dw 0
pxword dw 0
pxwordlen dw 0
pxnufd dw 0
pxufdi dw 0
pxnmap dw 0
pxfirstmap dw 0
pxmapped dw 0
pxwalk dw 0
pxoffset dw 0
pxpre dw 0
pxexpectmaps dw 0
pxexpectufd dw 0
pxufdblocks dw 0
pxufdblock dw 0
pxufdnextblock dw 0
pxcurrent dw 0
pxindex dw 0
pxlastindex dw 0
pxentry dw 9d dup(0)
pxinput dw 9d dup(0)
pxinputlast dw 0
pxbytes dw 2 dup(0)
pxleft dw 2 dup(0)
pxprepared dw 0
pxcopy dw 0
pxraw db 0
