; floppytest.asm -- l'essai du changement de disquette de Machines virtuelles (tools/vmmanager/mkfloppies.sh) :
; un secteur de démarrage qui, chaque seconde, remet à zéro le lecteur A (int 13h, ah = 0), relit le secteur
; LBA 1 (C 0, H 0, S 2) et affiche le texte qui s'y trouve (terminé par un octet nul), avec un compteur de tours.
; Deux disquettes qui ont ce même secteur de démarrage et des textes différents : changer de disquette pendant la
; marche change le texte affiché. Assemblé par fasm (format binaire, 512 octets).
        format  binary
        use16
        org     0x7C00

start:  cli
        xor     ax, ax
        mov     ds, ax
        mov     es, ax
        mov     ss, ax
        mov     sp, 0x7C00
        sti
        mov     ax, 0x0003              ; mode texte 80 x 25, écran effacé
        int     0x10
        mov     si, titre
        mov     dh, 1
        call    ecrire
tour:   inc     word [tours]
        xor     ax, ax                  ; remise à zéro du lecteur A
        xor     dx, dx
        int     0x13
        mov     ax, 0x0201              ; lire 1 secteur
        mov     cx, 0x0002              ; cylindre 0, secteur 2 (LBA 1)
        xor     dx, dx                  ; tête 0, lecteur A
        mov     bx, tampon
        int     0x13
        jc      .err
        mov     byte [tampon + 70], 0   ; (au plus 70 caractères)
        mov     si, tampon
        jmp     .aff
.err:   mov     si, m_err
.aff:   mov     dh, 4
        call    effacer
        call    ecrire
        ; le compteur de tours, ligne 6
        mov     dh, 6
        call    effacer
        mov     si, m_tour
        call    ecrire
        mov     ax, [tours]
        call    decimal
        mov     cx, 0x000F              ; une seconde (int 15h, ah = 86h : CX:DX microsecondes)
        mov     dx, 0x4240
        mov     ah, 0x86
        int     0x15
        jmp     tour

; dh = ligne : le curseur en colonne 0
curseur:
        push    ax
        push    bx
        push    dx
        mov     ah, 0x02
        xor     bx, bx
        mov     dl, 0
        int     0x10
        pop     dx
        pop     bx
        pop     ax
        ret

; dh = ligne : effacée (80 espaces), curseur au début
effacer:
        call    curseur
        mov     cx, 80
.e:     mov     ax, 0x0E20
        xor     bx, bx
        int     0x10
        loop    .e
        jmp     curseur

; ds:si = texte (octet nul à la fin), à la position du curseur
ecrire: lodsb
        test    al, al
        jz      .f
        mov     ah, 0x0E
        xor     bx, bx
        int     0x10
        jmp     ecrire
.f:     ret

; ax = nombre : écrit en décimal
decimal:
        mov     bx, 10
        xor     cx, cx
.d:     xor     dx, dx
        div     bx
        push    dx
        inc     cx
        test    ax, ax
        jnz     .d
.p:     pop     ax
        add     al, '0'
        mov     ah, 0x0E
        push    cx
        xor     bx, bx
        int     0x10
        pop     cx
        loop    .p
        ret

titre   db      'Machines virtuelles : essai du lecteur de disquette (A:)', 0
m_err   db      'Lecture impossible (lecteur vide ?)', 0
m_tour  db      'Tour ', 0
tours   dw      0

        times   510 - ($ - $$) db 0
        dw      0xAA55
tampon:
