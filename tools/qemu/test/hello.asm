; hello.asm : le plus petit invité de QEMU pour les essais dans Korin (docs/QEMU.md, tools/qemu/pctest.py).
; Un noyau multiboot (ELF 32 bits, chargé par -kernel) : il écrit sur le port série (COM1), sur l'écran texte du
; VGA (0xB8000), compte les nombres premiers sous 20 000 (un peu de travail pour TCG), puis demande à QEMU de
; s'arrêter par isa-debug-exit (-device isa-debug-exit,iobase=0xf4,iosize=4 : code de sortie 0x21 * 2 + 1 = 67).
;   fasm tools/qemu/test/hello.asm hello.elf
;   qemu-system-x86_64 -accel tcg -m 64 -nographic -kernel hello.elf -device isa-debug-exit,iobase=0xf4,iosize=4
format ELF executable 3 at 0x100000
entry start

MB_MAGIC	= 0x1BADB002
MB_FLAGS	= 0x00000003		; modules alignés, carte de la mémoire
COM1		= 0x3F8
DEBUG_EXIT	= 0xF4

segment readable writeable executable
	align 4
mb_header:
	dd MB_MAGIC
	dd MB_FLAGS
	dd -(MB_MAGIC + MB_FLAGS)

start:
	mov	esp, stack_top
	; le port série : 115200 bauds, 8N1
	mov	dx, COM1 + 1
	xor	al, al
	out	dx, al			; pas d'interruptions
	mov	dx, COM1 + 3
	mov	al, 0x80
	out	dx, al			; DLAB
	mov	dx, COM1
	mov	al, 1
	out	dx, al			; diviseur 1
	mov	dx, COM1 + 1
	xor	al, al
	out	dx, al
	mov	dx, COM1 + 3
	mov	al, 3
	out	dx, al			; 8N1
	; l'écran texte : effacé (fond bleu)
	mov	edi, 0xB8000
	mov	ecx, 80 * 25
	mov	ax, 0x1F20
	rep	stosw
	mov	esi, msg_hello
	mov	edi, 0xB8000 + (2 * 80 + 4) * 2
	call	say
	; un peu de travail : les nombres premiers sous 20 000
	xor	ebx, ebx		; compte
	mov	ecx, 2
.next:	cmp	ecx, 20000
	jae	.done
	mov	esi, 2
.try:	mov	eax, esi
	mul	esi
	cmp	eax, ecx
	ja	.prime
	mov	eax, ecx
	xor	edx, edx
	div	esi
	test	edx, edx
	jz	.notp
	inc	esi
	jmp	.try
.prime:	inc	ebx
.notp:	inc	ecx
	jmp	.next
.done:	; ebx = 2262 : écrit en décimal dans msg_count
	mov	eax, ebx
	mov	edi, msg_num + 4
	mov	ecx, 10
.dec:	xor	edx, edx
	div	ecx
	add	dl, '0'
	mov	[edi], dl
	dec	edi
	cmp	edi, msg_num - 1
	jne	.dec
	mov	esi, msg_count
	mov	edi, 0xB8000 + (4 * 80 + 4) * 2
	call	say
	mov	esi, msg_bye
	mov	edi, 0xB8000 + (6 * 80 + 4) * 2
	call	say
	; QEMU s'arrête (isa-debug-exit) ; sans ce périphérique, on attend ici
	mov	dx, DEBUG_EXIT
	mov	eax, 0x21
	out	dx, eax
.halt:	cli
	hlt
	jmp	.halt

; esi = texte (fin 0) : sur COM1 (avec \r\n) et à l'écran en edi
say:	lodsb
	test	al, al
	jz	.nl
	call	serial
	mov	ah, 0x1F
	stosw
	jmp	say
.nl:	mov	al, 13
	call	serial
	mov	al, 10
	call	serial
	ret

serial:	push	eax
	mov	dx, COM1 + 5
.wait:	in	al, dx
	test	al, 0x20
	jz	.wait
	pop	eax
	mov	dx, COM1
	out	dx, al
	ret

msg_hello	db 'Korin : bonjour depuis l''invite multiboot de QEMU', 0
msg_count	db 'Nombres premiers sous 20000 : '
msg_num		db '00000', 0
msg_bye		db 'Fin de l''essai : isa-debug-exit', 0

	align 16
	rb 4096
stack_top:
