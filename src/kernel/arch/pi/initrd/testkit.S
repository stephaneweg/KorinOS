/* testkit.so : petit kit d'essai pour LIB_OPEN (mtest, btest), le testkit.so.asm du PC pour AArch64.
 * ELF lié à 0, code sans adresse absolue. Table d'exportation : « AKIT », nombre de fonctions (la
 * version), puis les décalages (32 bits) des fonctions depuis la table. */
	.text
	.global table
table:	.word 0x54494B41, 2
	.word add2 - table
	.word bump - table

/* add2(a, b) -> a + b */
add2:	add x0, x0, x1
	ret

/* bump() -> compteur + 1 (variable du kit : une copie par process) */
bump:	adrp x1, counter
	add x1, x1, :lo12:counter
	ldr x0, [x1]
	add x0, x0, 1
	str x0, [x1]
	ret

	.data
counter: .quad 100
