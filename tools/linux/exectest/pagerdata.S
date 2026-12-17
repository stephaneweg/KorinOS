/* pagerdata.S -- les 8 Mo de pagertest.c (motif i * 7 + (i >> 12) + 1), dans une section à part, alignée sur
   la page : l'éditeur de liens en fait un segment en lecture seule de plus de 1 Mo, que le pager prend. Le
   fichier pagerdata.bin est fait par pi.sh. */
	.section .rodata.pager, "a"
	.balign 4096
	.globl pager_ro
pager_ro:
	.incbin "pagerdata.bin"
	.section .note.GNU-stack, "", %progbits
