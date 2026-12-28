; ISATEST.COM - bus test for the Glide ISA card. Needs a 286 or later.
; Usage: ISATEST [base]   base = 300 (default), 320, 340 or 240, in hex
; Build: nasm -f bin -o ISATEST.COM isatest.asm
        cpu 286
        org 100h
CHUNK   equ 4096                ; bytes per block written
UNITS   equ CHUNK/16
BUFU    equ 16384               ; card buffer in 16-byte units
%macro  say 1
        mov dx, %1
        mov ah, 9
        int 21h
%endmacro
start:  cld
        say m_title
; ---- base address from the command line
        mov si, 81h
        xor bx, bx
.sp:    lodsb
        cmp al, ' '
        je .sp
.dig:   cmp al, '0'
        jb .got
        cmp al, '9'
        ja .got
        and ax, 0Fh
        shl bx, 4
        or bx, ax
        lodsb
        jmp .dig
.got:   test bx, bx
        jz .chk
        mov [base], bx
.chk:   mov ax, [base]
        call hex16
        say m_crlf
; ---- 1: ID
        say m_id
        mov dx, 10h
        call inreg
        cmp ax, 4733h
        je .idok
        push ax
        say m_bad
        pop ax
        call hex16
        say m_noid
        jmp quit1
.idok:  say m_ok
        mov dx, 12h
        call inreg
        push ax
        say m_ver
        pop ax
        call hex16
        say m_crlf
; ---- 2: scratch register, walking bits both ways
        say m_scr
        mov cx, 16
        mov bx, 1
.scr:   mov ax, bx
        call scratch
        jne .scrbad
        mov ax, bx
        not ax
        call scratch
        jne .scrbad
        shl bx, 1
        loop .scr
        say m_ok
        say m_crlf
        jmp .stream
.scrbad: push ax
        push si
        say m_bad
        say m_wrote
        pop ax
        call hex16
        say m_read
        pop ax
        call hex16
        say m_crlf
        jmp quit1
; ---- 3: stream with checksum and speed
.stream: say m_str
        mov ax, 0003h           ; reset + test mode
        call control
        jc .tmo
        mov di, buf             ; pseudo-random pattern
        mov cx, CHUNK/2
        mov ax, 0ACE1h
.fill:  mov bx, ax
        shr bx, 1
        sbb dx, dx
        and dx, 0B400h
        xor bx, dx
        mov ax, bx
        stosw
        loop .fill
        mov si, buf             ; its 32-bit sum
        mov cx, CHUNK/4
.sum:   lodsw
        add [csum], ax
        lodsw
        adc [csum+2], ax
        loop .sum
        call ticks              ; start on a tick edge
        mov bx, ax
.edge:  call ticks
        cmp ax, bx
        je .edge
        mov [t0], ax
.next:  call room               ; wait until a block fits
        jc .tmo
        mov dx, [base]
        mov si, buf
        mov cx, CHUNK/2
        rep outsw
        add word [sent], UNITS
        inc word [chunks]
        mov ax, [csum]
        add [tsum], ax
        mov ax, [csum+2]
        adc [tsum+2], ax
        call ticks
        sub ax, [t0]
        cmp ax, 36              ; about two seconds
        jb .next
        mov [took], ax
        mov bp, 36              ; wait for the card to finish
.drain: mov dx, 16h
        call inreg
        cmp ax, [sent]
        je .done
        call tmo_tick
        jnc .drain
        jmp .tmo
.done:  mov dx, 1Ch
        call inreg
        mov bx, ax
        mov dx, 1Eh
        call inreg
        cmp bx, [tsum]
        jne .sumbad
        cmp ax, [tsum+2]
        jne .sumbad
        mov dx, 14h
        call inreg
        test al, 2
        jnz .ovf
        say m_ok
        say m_sep
        mov ax, [chunks]        ; KB/s = chunks * 4 * 18.2 / ticks
        mov bx, 728
        mul bx
        push ax
        push dx
        mov ax, [took]
        mov bx, 10
        mul bx
        mov bx, ax
        pop dx
        pop ax
        div bx
        call dec16
        say m_kbs
        call leave_card
        say m_pass
        mov ax, 4C00h
        int 21h
.sumbad: push ax
        push bx
        say m_bad
        say m_card
        pop bx
        pop ax
        call hex16
        mov ax, bx
        call hex16
        say m_pc
        mov ax, [tsum+2]
        call hex16
        mov ax, [tsum]
        call hex16
        say m_crlf
        jmp quit1c
.ovf:   say m_bad
        say m_over
        jmp quit1c
.tmo:   say m_bad
        say m_time
quit1c: call leave_card
quit1:  say m_fail
        mov ax, 4C01h
        int 21h

leave_card: mov ax, 1           ; reset, test mode off
        jmp control
; read register DX -> AX
inreg:  add dx, [base]
        in ax, dx
        ret
; write AX to the control register with a fresh token, wait for its echo. CF = timed out
control: inc byte [token]
        mov ah, [token]
        mov dx, [base]
        add dx, 10h
        out dx, ax
        mov bp, 18
.w:     mov dx, 14h
        call inreg
        cmp ah, [token]
        je .ok
        call tmo_tick
        jnc .w
        ret
.ok:    clc
        ret
; write AX to scratch, read back after a few bus cycles. ZF = same. SI = written
scratch: mov si, ax
        mov dx, [base]
        add dx, 1Ah
        out dx, ax
        push cx
        mov cx, 32
.d:     in ax, dx
        loop .d
        pop cx
        in ax, dx
        cmp ax, si
        ret
; wait for room for one block. CF = timed out
room:   mov bp, 18
.r:     mov dx, 16h
        call inreg
        mov cx, [sent]
        sub cx, ax              ; units still in the card
        cmp cx, BUFU-UNITS
        jbe .y
        call tmo_tick
        jnc .r
        ret
.y:     clc
        ret
; count BP ticks down. CF = none left
tmo_tick: call ticks
        cmp ax, [last]
        je .n
        mov [last], ax
        dec bp
        jnz .n
        stc
        ret
.n:     clc
        ret
ticks:  push es
        mov ax, 40h
        mov es, ax
        mov ax, [es:6Ch]
        pop es
        ret
hex16:  mov cx, 4
.h:     rol ax, 4
        push ax
        and al, 0Fh
        add al, '0'
        cmp al, '9'
        jbe .p
        add al, 7
.p:     mov dl, al
        mov ah, 2
        int 21h
        pop ax
        loop .h
        ret
dec16:  mov bx, 10
        xor cx, cx
.a:     xor dx, dx
        div bx
        push dx
        inc cx
        test ax, ax
        jnz .a
.b:     pop dx
        add dl, '0'
        mov ah, 2
        int 21h
        loop .b
        ret
base    dw 300h
token   db 0
last    dw 0
t0      dw 0
took    dw 0
chunks  dw 0
sent    dw 0
csum    dd 0
tsum    dd 0
m_title db 'Glide ISA card test, base $'
m_crlf  db 13,10,'$'
m_id    db 'Card ID      $'
m_ver   db ', firmware $'
m_scr   db 'Data lines   $'
m_str   db 'Stream       $'
m_ok    db 'ok$'
m_bad   db 'FAILED $'
m_noid  db ' read, 4733 expected. Check seating, jumper and firmware.',13,10,'$'
m_wrote db 'wrote $'
m_read  db ' read $'
m_card  db 'card sum $'
m_pc    db ' PC sum $'
m_over  db 'buffer overflow',13,10,'$'
m_time  db 'timed out',13,10,'$'
m_sep   db ', $'
m_kbs   db ' KB/s',13,10,'$'
m_pass  db 'All tests passed.',13,10,'$'
m_fail  db 'Test stopped.',13,10,'$'
        align 2
buf:
