/* corner() and put_new() of draw.c in Pentium assembly, for the layouts nearly every game uses: position, 1/w and s, t, with or without colour, 1/z and a second
 * s, t. Anything else, and any number out of its usual range, is left to the C versions, which start again from the beginning: so everything
 * here must send exactly what those would. tests/test_ovl.py compares them.
 *
 * Two instructions on a line are meant to run together. The rules: shifts by a number only in the first place, nothing in the second that needs the
 * first's answer, no address from a register written in the clock before, and nothing but whole numbers while a division runs. */
#define P_ONE 1        /* GS_V_COLOR */
#define P_Z 4          /* GS_V_OOZ */
#define P_TWO 0x200    /* NEED_ST1 */
#define P_FROMW 0x800  /* NEED_FROMW, tested as 8 in the second byte where the rest is still needed */
#pragma disable_message (303)      /* the arguments are used, but only by the assembler */
static const float a_16th = STEP_16TH, a_one = STEP_ONE, a_sixteen = 16.0f;

/* eax = v, edx = nr. Registers: esi = v, edi = its memo, ebp = o. On the stack: x, y, then up to four colours. */
static int __declspec(naked) corner(const GrVertex *v, int nr) { _asm {
        push ebx
        push esi
        push edi
        push ebp
        mov  esi, eax
        mov  ecx, [eax]
        sub  esp, 28
        mov  ebp, quick
        mov  [esp+24], edx              /* in case C has to do it */
        mov  eax, ecx
        mov  ebx, [esi+4]
        shr  eax, 2
        mov  edi, memo
        test ebp, ebp
        je   in_c
        xor  eax, ebx
        mov  ebx, eax
        shr  eax, 4
        xor  eax, ebx
        shr  eax, 6
        and  eax, slots
        add  edi, eax
        mov  eax, serial
        mov  asked[edx*4], edi
        mov  ebx, [edi+28]
        xor  eax, ebx
        mov  edx, [edi]
        cmp  eax, 0FFFFh
        ja   miss
        cmp  ecx, edx
        jne  miss
        /* it may be a corner of lately: compare the rest */
        mov  ecx, [esi+4]
        mov  edx, [esi+32]
        xor  ecx, [edi+4]
        xor  edx, [edi+8]
        or   ecx, edx
        mov  ebx, [esi+36]
        jne  miss
        mov  edx, [esi+40]
        xor  ebx, [edi+12]
        xor  edx, [edi+16]
        or   ebx, edx
        jne  miss
        test ebp, P_ONE
        je   same_colour
        mov  ecx, [esi+12]
        mov  edx, [esi+16]
        xor  ecx, [edi+32]
        xor  edx, [edi+36]
        or   ecx, edx
        mov  ebx, [esi+20]
        jne  miss
        mov  edx, [esi+28]
        xor  ebx, [edi+40]
        xor  edx, [edi+44]
        or   ebx, edx
        jne  miss
    same_colour:
        test ebp, P_Z
        je   same_z_too
        mov  ecx, [esi+24]
        mov  edx, [edi+48]
        cmp  ecx, edx
        jne  miss
    same_z_too:
        test ebp, P_TWO
        je   found
        mov  ecx, [esi+48]
        mov  edx, [esi+52]
        xor  ecx, [edi+20]
        xor  edx, [edi+24]
        or   ecx, edx
        jne  miss
    found:
        mov  ecx, eax
        mov  edx, outside
        shr  ecx, 8
        and  eax, 255
        and  edx, ecx
        add  esp, 28
        mov  outside, edx
        pop  ebp
        pop  edi
        pop  esi
        pop  ebx
        ret

    miss:
        fld  dword ptr [esi]
        fadd a_16th
        fld  dword ptr [esi+4]
        fadd a_16th
        mov  eax, ebp
        xor  edx, edx
        mov  ebp, fresh
        mov  [edi+28], edx              /* m holds nothing until it is complete */
        test al, P_ONE
        je   no_colour
        /* Colours. Most are grey and solid: one number to work out instead of four. */
        mov  ebx, [esi+12]
        mov  ecx, [esi+16]
        cmp  ebx, ecx
        jne  four
        mov  ecx, [esi+20]
        mov  edx, [esi+28]
        cmp  ebx, ecx
        jne  four
        cmp  edx, 437F0000h             /* 255 */
        jne  four
        fxch st(1)
        fstp dword ptr [esp]
        fstp dword ptr [esp+4]
        fld  dword ptr [esi+12]
        fadd a_one
        mov  ecx, [edi+32]              /* m's second line, before it is written */
        mov  edx, [ebp]                 /* and o's */
        mov  [edi+32], ebx
        mov  [edi+36], ebx
        fstp dword ptr [esp+8]
        mov  [edi+40], ebx
        mov  edx, 437F0000h
        mov  ebx, [esp+8]
        mov  [edi+44], edx
        sub  ebx, 4B400000h
        mov  edx, 255
        cmp  ebx, edx
        ja   in_c
        mov  ecx, ebx
        shl  ebx, 8
        or   ecx, ebx
        shl  ebx, 8
        or   ecx, 0FF000000h
        or   ecx, ebx
        jmp  coloured
    four:
        fxch st(1)
        fstp dword ptr [esp]
        fstp dword ptr [esp+4]
        fld  dword ptr [esi+12]
        fadd a_one
        fld  dword ptr [esi+16]
        fadd a_one
        fld  dword ptr [esi+20]
        fadd a_one
        fxch st(2)
        mov  ecx, [edi+32]
        mov  edx, [ebp]
        fstp dword ptr [esp+8]
        fstp dword ptr [esp+12]
        fld  dword ptr [esi+28]
        fadd a_one
        fxch st(1)
        fstp dword ptr [esp+16]
        mov  ecx, [esi+16]
        mov  edx, [esi+20]
        mov  [edi+32], ebx
        mov  [edi+36], ecx
        fstp dword ptr [esp+20]
        mov  [edi+40], edx
        mov  ecx, [esi+28]
        mov  ebx, [esp+20]
        mov  edx, [esp+8]
        mov  [edi+44], ecx
        sub  ebx, 4B400000h
        sub  edx, 4B400000h
        mov  ecx, ebx
        shl  ebx, 8
        or   ecx, edx
        or   ebx, edx
        mov  edx, [esp+12]
        shl  ebx, 8
        sub  edx, 4B400000h
        or   ecx, edx
        or   ebx, edx
        mov  edx, [esp+16]
        shl  ebx, 8
        sub  edx, 4B400000h
        or   ecx, edx
        or   ebx, edx
        cmp  ecx, 255
        ja   in_c
        mov  ecx, ebx
        jmp  coloured
    no_colour:
        fxch st(1)
        fstp dword ptr [esp]
        fstp dword ptr [esp+4]
        xor  ecx, ecx
        mov  edx, [ebp]                 /* o's line, before it is written. m's was read with the tag */
    coloured:
        mov  eax, [esi+32]
        mov  edx, dword ptr same_w
        cmp  eax, 358637BDh             /* 1e-6, as in C */
        jle  in_c
        cmp  eax, edx
        je   flat
        fld  a_sixteen
        fdiv dword ptr [esi+32]
        /* Up to 39 clocks in which only whole numbers can go on */
        mov  dword ptr same_w, eax
        mov  [ebp+20], ecx
        jmp  whole
    flat:
        fld  same_z
        mov  [ebp+20], ecx
    whole:
        mov  [edi+8], eax
        mov  ebx, [esp]
        add  eax, 200h
        mov  ecx, [esp+4]
        shr  eax, 10
        sub  ebx, 49400000h
        mov  [ebp+8], eax
        sub  ecx, 49400000h
        mov  [ebp], ebx
        mov  [ebp+4], ecx
        lea  eax, [ebx+8000h]
        lea  edx, [ecx+8000h]
        or   eax, edx
        mov  edx, [esi]
        cmp  eax, 0FFFFh
        ja   in_c1
        mov  [edi], edx
        mov  eax, [esi+4]
        mov  edx, [esi+36]
        mov  [edi+4], eax
        mov  [edi+12], edx
        mov  eax, [esi+40]
        mov  edx, cx1
        mov  [edi+16], eax
        sub  edx, ebx
        mov  eax, cy1
        sub  eax, ecx
        or   edx, eax
        mov  eax, ebx
        sub  eax, cx0
        or   edx, eax
        mov  eax, ecx
        sub  eax, cy0
        or   edx, eax
        js   sides
        xor  eax, eax
        xor  edx, edx
    inside:
        mov  outside, eax
        mov  [edi+28], edx              /* no serial yet */
        shl  ecx, 5
        mov  eax, ebx
        shr  eax, 7
        xor  ecx, ebx
        xor  ecx, eax
        xor  ebx, ebx
        mov  eax, quick
        and  ecx, 255
        test al, P_Z
        jne  z_too
    z_done:
        mov  bl, where[ecx]
        test ah, 2                      /* P_TWO */
        jne  two
        xor  edx, edx
        fstp same_z
        mov  [ebp+24], edx
        mov  [ebp+28], edx
        fld  dword ptr [esi+36]
        fmul same_z
        fld  dword ptr [esi+40]
        fmul same_z
        fxch st(1)
        fadd a_one
        fxch st(1)
        fadd a_one
        fxch st(1)
        fstp dword ptr [esp]
        fstp dword ptr [esp+4]
    first_st:
        mov  eax, [esp]
        mov  edx, [esp+4]
        mov  esi, dword ptr far_by
        mov  edi, dword ptr far_by+4
        sub  eax, 4B400000h
        sub  edx, 4B400000h
        sub  eax, esi
        sub  edx, edi
        mov  [ebp+12], eax
        mov  [ebp+16], edx
        add  eax, 32700
        add  edx, 32700
        cmp  eax, 65400
        ja   too_far
        cmp  edx, 65400
        ja   too_far
        /* Is it one of those already sent? */
        mov  esi, nseen
        mov  ecx, oldest
        cmp  ebx, esi
        jge  new_one
        mov  edx, ebx
        sub  edx, ecx
        jl   new_one
        shl  edx, 6
        mov  ecx, seen
        add  ecx, edx
        mov  esi, [ebp]
        mov  edi, [ebp+4]
        mov  eax, [ecx+64]
        mov  edx, [ecx+68]
        cmp  eax, esi
        jne  new_one
        cmp  edx, edi
        jne  new_one
        mov  eax, [ecx+72]
        mov  edx, [ecx+76]
        xor  eax, [ebp+8]
        xor  edx, [ebp+12]
        or   eax, edx
        mov  esi, [ecx+80]
        jne  new_one
        mov  edx, [ecx+84]
        xor  esi, [ebp+16]
        xor  edx, [ebp+20]
        or   esi, edx
        mov  eax, [ecx+88]
        jne  new_one
        mov  edx, [ecx+92]
        xor  eax, [ebp+24]
        xor  edx, [ebp+28]
        or   eax, edx
        mov  edx, quick
        jne  new_one
        test dl, P_Z
        je   sent_before
        mov  eax, [ecx+96]
        mov  edx, [ebp+32]
        cmp  eax, edx
        jne  new_one
    sent_before:
        mov  eax, ebx
        add  esp, 28
        pop  ebp
        pop  edi
        pop  esi
        pop  ebx
        ret
    new_one:
        add  ebp, 64
        mov  ecx, quick
        mov  eax, -1
        mov  fresh, ebp
        and  ecx, P_FROMW
        jne  line
    lined:
        add  esp, 28
        pop  ebp
        pop  edi
        pop  esi
        pop  ebx
        ret
    too_far:
        mov  eax, -2
        add  esp, 28
        pop  ebp
        pop  edi
        pop  esi
        pop  ebx
        ret

    /* follow() of draw.c. ebp = o + 1, ebx = where to look for a corner in the same place */
    line:
        mov  ecx, nseen
        mov  edx, ebx
        cmp  ebx, ecx
        jge  not_there
        mov  ecx, oldest
        mov  eax, seen
        sub  ebx, ecx
        jl   not_there
        shl  ebx, 6
        mov  ecx, [ebp-64]
        add  ebx, eax
        mov  esi, [ebp-60]
        mov  eax, [ebx+64]
        mov  edi, [ebx+68]
        cmp  eax, ecx
        jne  not_there
        cmp  edi, esi
        jne  not_there
        mov  eax, [ebx+72]
        mov  ecx, [ebp-56]
        cmp  eax, ecx
        jne  not_there
        mov  eax, [ebx+96]
        mov  ecx, [ebp-32]
        cmp  eax, ecx
        jne  not_there
        mov  [ebp-20], edx
        mov  ecx, 2
        mov  [ebp-24], ecx
        mov  eax, -1
        jmp  lined
    not_there:
        fld  dword ptr same_w
        fmul line_b
        mov  ecx, 1
        mov  edx, dword ptr same_w
        fadd line_a
        mov  [ebp-24], ecx
        fsub dword ptr [ebp-32]
        fstp dword ptr [esp]
        mov  ecx, [esp]
        mov  eax, -1
        and  ecx, 7FFFFFFFh
        cmp  ecx, 3F000000h             /* 0.5 */
        ja   not_on_it
        mov  ecx, dword ptr line_most
        cmp  edx, ecx
        jbe  lined
    not_on_it:
        lea  eax, [ebp-64]
        call line_miss
        mov  eax, -1
        jmp  lined

    /* Outside the window: on which sides? The answer goes in eax = with the other corners', edx = for the memo. */
    sides:
        xor  edx, edx
        cmp  ebx, cx0
        jge  side1
        mov  edx, 100h
    side1:
        cmp  ebx, cx1
        jle  side2
        or   edx, 200h
    side2:
        cmp  ecx, cy0
        jge  side3
        or   edx, 400h
    side3:
        cmp  ecx, cy1
        jle  side4
        or   edx, 800h
    side4:
        mov  eax, edx
        shr  eax, 8
        and  eax, outside
        jmp  inside
    z_too:
        mov  eax, [edi+32]              /* both on second lines: read before they are written */
        mov  edx, [ebp+32]
        mov  eax, quick
        mov  edx, [esi+24]
        mov  [edi+48], edx
        mov  [ebp+32], edx
        jmp  z_done
    two:
        mov  eax, [esi+48]
        mov  edx, [esi+52]
        mov  [edi+20], eax
        mov  [edi+24], edx
        fstp same_z
        fld  dword ptr [esi+36]
        fmul same_z
        fld  dword ptr [esi+40]
        fmul same_z
        fld  dword ptr [esi+48]
        fmul same_z
        fxch st(2)
        fadd a_one
        fld  dword ptr [esi+52]
        fmul same_z
        fxch st(2)
        fadd a_one
        fxch st(3)
        fadd a_one
        fxch st(2)
        fadd a_one
        fxch st(1)
        fstp dword ptr [esp]            /* s, then t1, s1, t */
        fstp dword ptr [esp+12]
        fstp dword ptr [esp+8]
        fstp dword ptr [esp+4]
        mov  eax, [esp+8]
        mov  edx, [esp+12]
        mov  esi, dword ptr far_by+8
        mov  edi, dword ptr far_by+12
        sub  eax, 4B400000h
        sub  edx, 4B400000h
        sub  eax, esi
        sub  edx, edi
        mov  [ebp+24], eax
        mov  [ebp+28], edx
        add  eax, 32700
        add  edx, 32700
        cmp  eax, 65400
        ja   too_far
        cmp  edx, 65400
        ja   too_far
        jmp  first_st

    in_c1:                              /* a division is running, and same_w is already its number */
        fstp same_z
        jmp  in_c
    in_c:                               /* back to how it was called */
        mov  eax, esi
        mov  edx, [esp+24]
        add  esp, 28
        pop  ebp
        pop  edi
        pop  esi
        pop  ebx
        jmp  corner_c
} }

/* eax = join. Registers: esi = the new corner, with the last one 64 bytes before it, edi = where the bytes go, bl and bh = the two control bytes. */
static void __declspec(naked) put_new(u32 join) { _asm {
        mov  ecx, quick
        mov  edx, top
        test ecx, ecx
        je   in_c
        push ebx
        push esi
        push edi
        push ebp
        mov  ebx, eax
        lea  esi, [edx+64]
        shl  ebx, 6
        mov  edi, packed_at
        mov  eax, [edx+64]
        mov  ecx, [edx+68]
        mov  ebp, eax
        mov  top, esi
        shl  ecx, 5
        mov  edx, nseen
        shr  ebp, 7
        xor  ecx, eax
        xor  ecx, ebp
        mov  ebp, [edi+32]              /* brings in the next line before it is written */
        and  ecx, 255
        mov  ebp, [esi-64]
        inc  edi
        mov  where[ecx], dl
        inc  edx
        mov  ecx, [esi+4]
        mov  nseen, edx
        mov  edx, [esi-60]
        sub  eax, ebp
        sub  ecx, edx
        mov  ebp, quick
        test ebp, 205h                  /* P_ONE, P_Z, P_TWO: a second control byte */
        je   xy
        inc  edi
    xy:
        lea  ebp, [eax+128]
        lea  edx, [ecx+128]
        or   ebp, edx
        cmp  ebp, 256
        jae  xy3
        mov  [edi], al
        or   ebx, 10h
        mov  [edi+1], cl
        add  edi, 2
    xy_done:
        mov  edx, quick
        mov  eax, [esi+20]
        test dl, P_ONE
        jne  colour
    c_done:
        mov  eax, [esi+8]
        mov  ecx, [esi-56]
        sub  eax, ecx
        je   w_done
        mov  ecx, eax
        add  ecx, 128
        cmp  ecx, 256
        jae  w2
        mov  [edi], al
        inc  edi
        or   ebx, 4
    w_done:
        test dl, P_Z
        jne  z
    z_done:
        mov  eax, [esi+12]
        mov  ecx, [esi+16]
        mov  edx, [esi-52]
        mov  ebp, [esi-48]
        sub  eax, edx
        sub  ecx, ebp
        lea  ebp, [eax+128]
        lea  edx, [ecx+128]
        or   ebp, edx
        cmp  ebp, 256
        jae  st3
        mov  [edi], al
        or   ebx, 1h
        mov  [edi+1], cl
        add  edi, 2
    st_done:
        mov  edx, quick
        mov  eax, packed_at
        test dh, 2                      /* P_TWO */
        jne  su
    su_done:
        test edx, 205h
        mov  packed_at, edi
        mov  [eax], bl
        je   one
        mov  [eax+1], bh
    one:
        pop  ebp
        pop  edi
        pop  esi
        pop  ebx
        ret

    colour:
        mov  ecx, [esi-44]
        mov  ebp, eax
        xor  ecx, eax
        je   c_done
        mov  [edi], eax
        cmp  ecx, 0FFFFFFh
        ja   c4
        shr  ebp, 8
        xor  ebp, eax
        and  ebp, 0FFFFh
        jne  c3
        inc  edi
        or   ebx, 100h
        jmp  c_done
    c3:
        add  edi, 3
        or   ebx, 200h
        jmp  c_done
    c4:
        test dh, 8                      /* P_FROMW */
        jne  c4_line
    c4_all:
        add  edi, 4
        or   ebx, 300h
        jmp  c_done
    c4_line:                            /* if 1/z is not sent, a grey and an alpha are two bytes */
        mov  ecx, [esi+40]
        shr  ebp, 8
        dec  ecx
        jne  c4_all
        xor  ebp, eax
        mov  ecx, eax
        and  ebp, 0FFFFh
        jne  c4_all
        shr  ecx, 24
        and  eax, 255
        shl  ecx, 8
        or   ebx, 0B00h
        or   eax, ecx
        mov  [edi], eax
        add  edi, 2
        jmp  c_done
    w2:
        lea  ebp, [eax+8000h]
        cmp  ebp, 10000h
        jae  w3
        mov  [edi], eax
        add  edi, 2
        or   ebx, 8
        jmp  w_done
    w3:
        mov  eax, [esi+8]
        or   ebx, 12
        mov  [edi], eax
        add  edi, 3
        jmp  w_done
    z_line:
        mov  ecx, [esi+40]
        mov  eax, [esi+32]
        cmp  ecx, 1
        je   z_done
        ja   same_place
        mov  ecx, [esi-32]
        cmp  eax, ecx
        je   z_same
        mov  [edi], eax
        or   ebx, 0C00h
        add  edi, 4
        jmp  z_done
    z_same:
        or   ebx, 400h
        jmp  z_done
    same_place:                         /* C has that: back to how it was called */
        mov  ecx, nseen
        lea  edx, [esi-64]
        dec  ecx
        mov  top, edx
        mov  nseen, ecx
        mov  eax, ebx
        shr  eax, 6
        pop  ebp
        pop  edi
        and  eax, 3
        pop  esi
        pop  ebx
        jmp  put_from_w
    z:
        test dh, 8                      /* P_FROMW */
        jne  z_line
        mov  eax, [esi+32]
        mov  ecx, [esi-32]
        sub  eax, ecx
        je   z_done
        lea  ecx, [eax+800000h]
        lea  ebp, [eax+8000h]
        cmp  ecx, 1000000h
        jae  z4
        mov  [edi], eax
        cmp  ebp, 10000h
        jae  z3
        add  edi, 2
        or   ebx, 400h
        jmp  z_done
    z3:
        add  edi, 3
        or   ebx, 800h
        jmp  z_done
    z4:
        mov  eax, [esi+32]
        or   ebx, 0C00h
        mov  [edi], eax
        add  edi, 4
        jmp  z_done
    xy3:
        lea  ebp, [eax+2048]
        lea  edx, [ecx+2048]
        or   ebp, edx
        and  eax, 4095
        cmp  ebp, 4096
        jae  xy4
        shl  ecx, 12
        or   ebx, 20h
        or   eax, ecx
        mov  [edi], eax
        add  edi, 3
        jmp  xy_done
    xy4:
        mov  ecx, [esi+4]
        mov  eax, [esi+0]
        shl  ecx, 16
        and  eax, 0FFFFh
        or   eax, ecx
        or   ebx, 30h
        mov  [edi], eax
        add  edi, 4
        jmp  xy_done
    st3:
        lea  ebp, [eax+2048]
        lea  edx, [ecx+2048]
        or   ebp, edx
        and  eax, 4095
        cmp  ebp, 4096
        jae  st4
        shl  ecx, 12
        or   ebx, 2h
        or   eax, ecx
        mov  [edi], eax
        add  edi, 3
        jmp  st_done
    st4:                                /* a corner of the texture needs no bytes: 0 or 255 * 16, but only with a second control byte that has room */
        mov  edx, quick
        mov  ecx, [esi+16]
        mov  eax, [esi+12]
        mov  ebp, ecx
        test dh, 0Ah                    /* P_TWO, P_FROMW */
        jne  st4_all
        or   ebp, eax
        test dl, P_ONE + P_Z
        je   st4_all
        test ebp, 0FFFFF00Fh
        jne  st4_all
        lea  ebp, [eax+16]
        lea  edx, [ecx+16]
        or   ebp, edx
        test ebp, 0FE0h
        jne  st4_all
        shr  eax, 4
        or   ebx, 2000h
        shr  ecx, 3
        and  eax, 1
        and  ecx, 2
        or   ebx, eax
        or   ebx, ecx
        jmp  st_done
    st4_all:
        shl  ecx, 16
        and  eax, 0FFFFh
        or   eax, ecx
        or   ebx, 3h
        mov  [edi], eax
        add  edi, 4
        jmp  st_done
    su:
        mov  eax, [esi+24]
        mov  ecx, [esi+28]
        mov  edx, [esi-40]
        mov  ebp, [esi-36]
        sub  eax, edx
        sub  ecx, ebp
        lea  ebp, [eax+128]
        lea  edx, [ecx+128]
        or   ebp, edx
        cmp  ebp, 256
        jae  su3
        mov  [edi], al
        or   ebx, 1000h
        mov  [edi+1], cl
        add  edi, 2
    su_end:
        mov  edx, quick
        mov  eax, packed_at
        jmp  su_done
    su3:
        lea  ebp, [eax+2048]
        lea  edx, [ecx+2048]
        or   ebp, edx
        and  eax, 4095
        cmp  ebp, 4096
        jae  su4
        shl  ecx, 12
        or   ebx, 2000h
        or   eax, ecx
        mov  [edi], eax
        add  edi, 3
        jmp  su_end
    su4:
        mov  ecx, [esi+28]
        mov  eax, [esi+24]
        shl  ecx, 16
        and  eax, 0FFFFh
        or   eax, ecx
        or   ebx, 3000h
        mov  [edi], eax
        add  edi, 4
        jmp  su_end
    in_c:
        jmp  put_new_c
} }
#pragma enable_message (303)
