/* libelf.h : une libelf minimale pour NVK sur Korin (src/nouveau/cubin/nv_cubin.c), lecture seule d'un ELF
 * 64 bits en memoire : elf_memory, sections, donnees, chaines. Pas d'ecriture, pas d'ELF 32 bits, pas de
 * fichiers (elf_begin). Les types ELF viennent de l'elf.h de la chaine (musl). */
#ifndef KORIN_LIBELF_H
#define KORIN_LIBELF_H
#include <stddef.h>
#include <stdint.h>
#include <elf.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef enum { ELF_K_NONE = 0, ELF_K_AR, ELF_K_COFF, ELF_K_ELF, ELF_K_NUM } Elf_Kind;
typedef enum { ELF_T_BYTE = 0 } Elf_Type;

typedef struct Elf Elf;
typedef struct Elf_Scn Elf_Scn;
typedef struct {
	void *d_buf;
	Elf_Type d_type;
	unsigned int d_version;
	size_t d_size;
	int64_t d_off;
	size_t d_align;
} Elf_Data;

unsigned int elf_version(unsigned int version);
Elf *elf_memory(char *image, size_t size);
int elf_end(Elf *elf);
Elf_Kind elf_kind(Elf *elf);
Elf64_Ehdr *elf64_getehdr(Elf *elf);
int elf_getshdrstrndx(Elf *elf, size_t *dst);
int elf_getshdrnum(Elf *elf, size_t *dst);
Elf_Scn *elf_getscn(Elf *elf, size_t index);
Elf_Scn *elf_nextscn(Elf *elf, Elf_Scn *scn);
size_t elf_ndxscn(Elf_Scn *scn);
Elf64_Shdr *elf64_getshdr(Elf_Scn *scn);
Elf_Data *elf_getdata(Elf_Scn *scn, Elf_Data *data);
char *elf_strptr(Elf *elf, size_t section, size_t offset);
int elf_errno(void);
const char *elf_errmsg(int error);

#ifdef __cplusplus
}
#endif
#endif
