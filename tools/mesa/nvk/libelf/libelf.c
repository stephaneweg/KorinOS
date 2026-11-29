/* libelf.c : la libelf minimale de NVK sur Korin (voir libelf.h). Les en-tetes de sections sont copies (alignes),
 * les donnees des sections pointent dans l'image, comme elf_memory de elfutils : l'image doit vivre jusqu'a
 * elf_end. Toute borne fausse (section hors de l'image, index hors table) rend NULL et une erreur. */
#include "libelf.h"
#include <stdlib.h>
#include <string.h>

struct Elf_Scn {
	Elf *elf;
	size_t index;
	Elf64_Shdr shdr;
	Elf_Data data;
	int data_ok;
};

struct Elf {
	char *image;
	size_t size;
	Elf_Kind kind;
	Elf64_Ehdr ehdr;
	size_t nscn, shstrndx;
	Elf_Scn *scn;
};

static __thread int err;
enum { E_OK, E_VERSION, E_NOMEM, E_FORMAT, E_RANGE, E_ARG, E_COUNT };
static const char *const msgs[E_COUNT] = {
	"pas d'erreur", "version ELF inconnue", "plus de memoire", "ELF invalide ou non 64 bits",
	"donnees hors de l'image", "argument invalide",
};

static void *fail(int e) { err = e; return NULL; }

unsigned int elf_version(unsigned int version)
{
	if (version == EV_NONE)
		return EV_CURRENT;
	if (version != EV_CURRENT) {
		err = E_VERSION;
		return EV_NONE;
	}
	return EV_CURRENT;
}

static int in_image(const Elf *e, uint64_t off, uint64_t len)
{
	return off <= e->size && len <= e->size - off;
}

Elf *elf_memory(char *image, size_t size)
{
	if (!image)
		return fail(E_ARG);
	Elf *e = calloc(1, sizeof *e);
	if (!e)
		return fail(E_NOMEM);
	e->image = image;
	e->size = size;
	e->kind = ELF_K_NONE;
	if (size < sizeof(Elf64_Ehdr) || memcmp(image, ELFMAG, SELFMAG) != 0 || image[EI_CLASS] != ELFCLASS64)
		return e;		/* elf_kind dira ELF_K_NONE */
	memcpy(&e->ehdr, image, sizeof e->ehdr);
	uint64_t n = e->ehdr.e_shnum, strndx = e->ehdr.e_shstrndx;
	if (e->ehdr.e_shoff && e->ehdr.e_shentsize != sizeof(Elf64_Shdr))
		return e;
	if (e->ehdr.e_shoff && in_image(e, e->ehdr.e_shoff, sizeof(Elf64_Shdr))) {
		Elf64_Shdr s0;
		memcpy(&s0, image + e->ehdr.e_shoff, sizeof s0);
		if (n == 0)
			n = s0.sh_size;		/* plus de 0xff00 sections : le compte est dans la section 0 */
		if (strndx == SHN_XINDEX)
			strndx = s0.sh_link;
	}
	if (n && (!e->ehdr.e_shoff || n > SIZE_MAX / sizeof(Elf64_Shdr) ||
		  !in_image(e, e->ehdr.e_shoff, n * sizeof(Elf64_Shdr))))
		return e;
	e->scn = calloc(n ? n : 1, sizeof *e->scn);
	if (!e->scn) {
		free(e);
		return fail(E_NOMEM);
	}
	for (size_t i = 0; i < n; i++) {
		e->scn[i].elf = e;
		e->scn[i].index = i;
		memcpy(&e->scn[i].shdr, image + e->ehdr.e_shoff + i * sizeof(Elf64_Shdr), sizeof(Elf64_Shdr));
	}
	e->nscn = n;
	e->shstrndx = strndx;
	e->kind = ELF_K_ELF;
	return e;
}

int elf_end(Elf *e)
{
	if (e) {
		free(e->scn);
		free(e);
	}
	return 0;
}

Elf_Kind elf_kind(Elf *e) { return e ? e->kind : ELF_K_NONE; }

Elf64_Ehdr *elf64_getehdr(Elf *e)
{
	if (!e || e->kind != ELF_K_ELF)
		return fail(E_FORMAT);
	return &e->ehdr;
}

int elf_getshdrstrndx(Elf *e, size_t *dst)
{
	if (!e || e->kind != ELF_K_ELF || !dst) {
		err = E_ARG;
		return -1;
	}
	*dst = e->shstrndx;
	return 0;
}

int elf_getshdrnum(Elf *e, size_t *dst)
{
	if (!e || e->kind != ELF_K_ELF || !dst) {
		err = E_ARG;
		return -1;
	}
	*dst = e->nscn;
	return 0;
}

Elf_Scn *elf_getscn(Elf *e, size_t index)
{
	if (!e || e->kind != ELF_K_ELF || index >= e->nscn)
		return fail(E_RANGE);
	return &e->scn[index];
}

Elf_Scn *elf_nextscn(Elf *e, Elf_Scn *scn)
{
	if (!e || e->kind != ELF_K_ELF)
		return fail(E_ARG);
	size_t next = scn ? scn->index + 1 : 1;	/* comme elfutils : la section 0 est sautee */
	return next < e->nscn ? &e->scn[next] : NULL;
}

size_t elf_ndxscn(Elf_Scn *scn) { return scn ? scn->index : SHN_UNDEF; }

Elf64_Shdr *elf64_getshdr(Elf_Scn *scn)
{
	if (!scn)
		return fail(E_ARG);
	return &scn->shdr;
}

Elf_Data *elf_getdata(Elf_Scn *scn, Elf_Data *data)
{
	if (!scn)
		return fail(E_ARG);
	if (data)
		return NULL;		/* une seule zone de donnees par section */
	if (!scn->data_ok) {
		Elf *e = scn->elf;
		const Elf64_Shdr *s = &scn->shdr;
		scn->data.d_type = ELF_T_BYTE;
		scn->data.d_version = EV_CURRENT;
		scn->data.d_align = s->sh_addralign;
		scn->data.d_off = 0;
		if (s->sh_type == SHT_NOBITS || s->sh_size == 0) {
			scn->data.d_buf = NULL;
			scn->data.d_size = s->sh_type == SHT_NOBITS ? s->sh_size : 0;
		} else {
			if (!in_image(e, s->sh_offset, s->sh_size))
				return fail(E_RANGE);
			scn->data.d_buf = e->image + s->sh_offset;
			scn->data.d_size = s->sh_size;
		}
		scn->data_ok = 1;
	}
	return &scn->data;
}

char *elf_strptr(Elf *e, size_t section, size_t offset)
{
	Elf_Scn *scn = elf_getscn(e, section);
	if (!scn)
		return NULL;
	const Elf64_Shdr *s = &scn->shdr;
	if (s->sh_type != SHT_STRTAB || offset >= s->sh_size || !in_image(e, s->sh_offset, s->sh_size))
		return fail(E_RANGE);
	char *p = e->image + s->sh_offset + offset;
	if (!memchr(p, 0, s->sh_size - offset))
		return fail(E_RANGE);	/* chaine sans fin dans la section */
	return p;
}

int elf_errno(void)
{
	int e = err;
	err = E_OK;
	return e;
}

const char *elf_errmsg(int error)
{
	if (error == -1)
		error = err;
	return error >= 0 && error < E_COUNT ? msgs[error] : "erreur inconnue";
}
