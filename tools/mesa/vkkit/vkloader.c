/*
 * vkloader.c -- le chargeur de Vulkan de Korin PC, dans VkKit (/lib/vkkit.so ; docs/etude/VULKAN.md, etape 6) :
 * les GPU de tous les pilotes, comme le chargeur de Khronos (Vulkan-Loader) le fait sous Linux. Deux pilotes (ICD) :
 *
 *   anv  le GPU Intel, dans ce kit (ses vk_icd* renommes anv_icd* par build-vkkit-pc.sh) ;
 *   NVK  la NVIDIA, dans le kit /lib/vkkitnv.so, lie a ce process par ce chargeur a la premiere commande globale
 *        (armpi_kit_open, puis vkkitnv_init avec la table de symboles du programme et la fin de sa zone par thread :
 *        vkkit_sub_area). Le kit absent, un programme relie a une libvkkit.a d'avant, ou pas de GPU NVIDIA (service
 *        nvgpu arrete) : un GPU de moins, jamais une erreur.
 *
 * Ce kit exporte les vk_icd* du chargeur : les programmes (libvkkit.a, Godot par volk, Blender par vkkit_protos.c)
 * l'appellent comme avant, sans etre relies a nouveau.
 *
 * Le chemin d'un seul pilote : quand anv est le seul (pas de vkkitnv.so, KORIN_VK_GPU=intel, ou NVK sans GPU),
 * le chargeur s'efface : l'instance rendue est celle d'anv, et toutes les fonctions sont celles d'anv, telles
 * quelles (ce que faisait VkKit avant). Sinon, comme Vulkan-Loader :
 *
 *   * instance : une instance dans chaque pilote, avec les extensions demandees qu'il a (une extension qu'aucun n'a :
 *     VK_ERROR_EXTENSION_NOT_PRESENT) ; l'instance rendue est un objet du chargeur (struct vkl_inst) ;
 *   * GPU (VkPhysicalDevice) : des objets du chargeur (struct vkl_pdev : le pilote, le GPU du pilote), mis bout a bout
 *     dans l'ordre de Vulkan-Loader sous Linux : les GPU separes d'abord, puis les integres (la NVIDIA, puis
 *     l'Intel) ; KORIN_VK_GPU (ci-dessous) choisit autrement. Les fonctions qui prennent un VkPhysicalDevice passent
 *     par un trampoline (vkloader_gen.h) vers la fonction du pilote de ce GPU ;
 *   * appareil (VkDevice) : cree par le pilote du GPU ; le chargeur met sa table (struct vkl_device : les fonctions
 *     du pilote pour cet appareil) dans le premier mot de l'appareil, de ses files et de ses tampons de commandes
 *     (le mot que les pilotes laissent au chargeur, VK_LOADER_DATA) ; vkGetDeviceProcAddr rend les fonctions du
 *     pilote directement, sauf celles qui creent ces objets ou prennent une surface ; les trampolines d'appareil
 *     (vkGetInstanceProcAddr d'une fonction d'appareil) lisent ce premier mot ;
 *   * surfaces (VkSurfaceKHR, VK_EXT_headless_surface et la structure de Korin, vulkan_korin.h) : un objet du
 *     chargeur, une surface dans chaque pilote qui a VK_KHR_surface ; les GPU d'un pilote sans surface ne savent
 *     pas montrer (vkGetPhysicalDeviceSurfaceSupportKHR : VK_FALSE) ; NVK de Korin a la WSI depuis le 07/12 ;
 *   * messagers de VK_EXT_debug_utils et de VK_EXT_debug_report : un par pilote ;
 *   * pas de couches (vkEnumerateInstanceLayerProperties : aucune ; celles demandees sont ignorees, comme avant).
 *
 * KORIN_VK_GPU : les pilotes a prendre, dans l'ordre ou leurs GPU sont rendus, separes par des virgules : intel
 * (ou anv), nvidia (ou nvk) ; KORIN_VK_GPU=intel : anv seul, comme avant (NVK pas meme charge). Absent : tous, les
 * GPU separes d'abord. VK_LOADER_DEBUG (n'importe quelle valeur) : ce que fait le chargeur, sur la sortie d'erreur.
 */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <vulkan/vulkan.h>

#define EXPORT __attribute__ ((visibility ("default")))
#define H __attribute__ ((visibility ("hidden")))

/* anv, dans ce kit (renomme par build-vkkit-pc.sh) */
H PFN_vkVoidFunction anv_icdGetInstanceProcAddr (VkInstance instance, const char *name);
H VkResult anv_icdNegotiateLoaderICDInterfaceVersion (uint32_t *version);
H PFN_vkVoidFunction anv_icdGetPhysicalDeviceProcAddr (VkInstance instance, const char *name);
/* le programme (libposix) : faibles, un programme relie a une libvkkit.a d'avant ne les donne pas au kit */
void *armpi_kit_open (const char *name, unsigned min_version) __attribute__ ((weak, visibility ("default")));
void *armpi_kit_fn (const void *kit, unsigned rank) __attribute__ ((weak, visibility ("default")));
/* (vkkit.c, le chargeur de ce kit : la table de symboles du programme, la fin de sa zone par thread) */
H long vkkit_sub_area (const void **imp, long *n, long *tls_off, long *tls_size);

EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vk_icdGetInstanceProcAddr (VkInstance instance, const char *name);
typedef VkResult (VKAPI_PTR *PFN_vkl_negotiate) (uint32_t *version);	/* (vk_icd.h) */

#define VKL_MAX_ICD 2
enum { ICD_ANV, ICD_NVK };

struct vkl_icd {
	int kind;
	const char *name;
	PFN_vkGetInstanceProcAddr gipa;
	PFN_vkCreateInstance create;
	uint32_t api;
	uint32_t next;
	VkExtensionProperties *ext;
};

struct vkl_iinst {			/* l'instance d'un pilote */
	struct vkl_icd *icd;
	int idx;			/* (son rang : celui de sa surface dans struct vkl_surface) */
	VkInstance h;
	int surface;			/* VK_KHR_surface demandee et donnee par ce pilote */
	uint32_t npd;
	VkPhysicalDevice *pdh;
	PFN_vkDestroyInstance destroy;
	PFN_vkEnumeratePhysicalDevices enum_pd;
	PFN_vkEnumeratePhysicalDeviceGroups enum_groups;
	PFN_vkGetDeviceProcAddr gdpa;
	PFN_vkCreateHeadlessSurfaceEXT create_headless;
	PFN_vkDestroySurfaceKHR destroy_surface;
	PFN_vkCreateDebugUtilsMessengerEXT cdum;
	PFN_vkDestroyDebugUtilsMessengerEXT ddum;
	PFN_vkSubmitDebugUtilsMessageEXT sdum;
	PFN_vkCreateDebugReportCallbackEXT cdrc;
	PFN_vkDestroyDebugReportCallbackEXT ddrc;
	PFN_vkDebugReportMessageEXT drm;
	PFN_vkVoidFunction pd_fn[];	/* (VKL_NPD : les fonctions d'appareil physique du pilote) */
};

struct vkl_pdev {
	const void *tag;		/* (le premier mot d'un objet distribuable) */
	struct vkl_iinst *ii;
	VkPhysicalDevice handle;
	VkPhysicalDeviceType type;
	uint32_t rank;			/* (son rang dans vkEnumeratePhysicalDevices) */
};

struct vkl_inst {
	const void *tag;
	int nii;
	struct vkl_iinst *ii[VKL_MAX_ICD];
	uint32_t npd;
	struct vkl_pdev *pd;
};

#define VKL_DEV_MAGIC 0x564B4C4445564943ull	/* « VKLDEVIC » */
struct vkl_device;

struct vkl_surface {
	uint64_t magic;
	VkSurfaceKHR h[VKL_MAX_ICD];
};
#define VKL_SURF_MAGIC 0x564B4C5355524641ull

static const char s_tag_inst[] = "vkloader : instance", s_tag_pd[] = "vkloader : GPU";

/* ---- messages */
static int s_debug;

static void say (const char *fmt, ...) __attribute__ ((format (printf, 1, 2)));
static void say (const char *fmt, ...)
{
	char b[512];
	__builtin_va_list ap;
	__builtin_va_start (ap, fmt);
	int n = vsnprintf (b, sizeof b - 1, fmt, ap);
	__builtin_va_end (ap);
	if (n < 0)
		return;
	if (n > (int) sizeof b - 2)
		n = sizeof b - 2;
	b[n++] = '\n';
	write (2, b, n);
}

__attribute__ ((noreturn)) static void vkl_absent (const char *fn, const char *icd)
{
	say ("vkkit : fonction Vulkan absente du pilote %s : %s", icd, fn);
	abort ();
}

/* ---- tables et trampolines (gen_loader.py) */
#include "vkloader_gen.h"

struct vkl_device {
	uint64_t magic;
	const struct vkl_iinst *ii;
	VkDevice handle;
	PFN_vkVoidFunction fn[VKL_NDEV];
};

static inline PFN_vkVoidFunction vkl_pd_fn (const struct vkl_pdev *p, int i)
{
	PFN_vkVoidFunction f = p->ii->pd_fn[i];
	if (!f)
		vkl_absent (vkl_pd_names[i], p->ii->icd->name);
	return f;
}

static inline PFN_vkVoidFunction vkl_dev_fn (const void *h, int i)
{
	const struct vkl_device *d = *(const struct vkl_device *const *) h;
	PFN_vkVoidFunction f = d->fn[i];
	if (!f)
		vkl_absent (vkl_dev_names[i], d->ii->icd->name);
	return f;
}

#define VKL_TRAMPOLINES
#include "vkloader_gen.h"

static int find_name (const char *const *tab, int n, const char *name)
{
	int lo = 0, hi = n - 1;
	while (lo <= hi) {
		int m = (lo + hi) / 2, c = strcmp (name, tab[m]);
		if (c == 0)
			return m;
		if (c < 0)
			hi = m - 1;
		else
			lo = m + 1;
	}
	return -1;
}

/* ---- les pilotes (une fois par process) */
static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
static int s_ready;
static struct vkl_icd s_icd[VKL_MAX_ICD];
static int s_nicd;
static int s_anv_only;			/* anv seul : le chargeur s'efface */
static int s_by_type = 1;		/* (KORIN_VK_GPU absent : les GPU separes d'abord) */
static uint32_t s_next;
static VkExtensionProperties *s_ext;	/* les extensions d'instance de tous les pilotes */

static const char *kind_name (int k)
{
	return k == ICD_ANV ? "anv (Intel)" : "NVK (NVIDIA)";
}

/* NVK : le kit vkkitnv, lie a ce process -> son vk_icdGetInstanceProcAddr, NULL s'il n'est pas la */
static PFN_vkGetInstanceProcAddr load_nvk (void)
{
	if (!armpi_kit_open || !armpi_kit_fn) {
		if (s_debug)
			say ("vkloader : NVK : programme relie a une libvkkit.a d'avant le 30/11 (pas d'armpi_kit_open)");
		return NULL;
	}
	void *k = armpi_kit_open ("vkkitnv", 4);
	if (!k) {
		if (s_debug)
			say ("vkloader : NVK : pas de /lib/vkkitnv.so");
		return NULL;
	}
	long (*init) (const void *, long, long, long) = (long (*) (const void *, long, long, long)) armpi_kit_fn (k, 1);
	void *(*sym) (const char *) = (void *(*) (const char *)) armpi_kit_fn (k, 2);
	const char *(*err) (void) = (const char *(*) (void)) armpi_kit_fn (k, 3);
	const void *imp;
	long n, off, size;
	if (!init || !sym || !err || vkkit_sub_area (&imp, &n, &off, &size) != 0)
		return NULL;
	if (init (imp, n, off, size) != 0) {
		/* (un symbole du programme qui manque, une zone par thread trop petite : une libvkkit.a d'avant) */
		say ("vkkit : NVK ecarte : %s", err ());
		return NULL;
	}
	PFN_vkGetInstanceProcAddr gipa = (PFN_vkGetInstanceProcAddr) sym ("vk_icdGetInstanceProcAddr");
	PFN_vkl_negotiate neg = (PFN_vkl_negotiate) sym ("vk_icdNegotiateLoaderICDInterfaceVersion");
	uint32_t v = 7;
	if (!gipa || (neg && (neg (&v) != VK_SUCCESS || v < 3))) {
		say ("vkkit : NVK ecarte : interface du pilote");
		return NULL;
	}
	return gipa;
}

static void add_icd (int kind)
{
	PFN_vkGetInstanceProcAddr gipa;
	if (kind == ICD_ANV) {
		uint32_t v = 7;
		anv_icdNegotiateLoaderICDInterfaceVersion (&v);
		gipa = anv_icdGetInstanceProcAddr;
	} else
		gipa = load_nvk ();
	if (!gipa)
		return;
	struct vkl_icd *c = &s_icd[s_nicd];
	memset (c, 0, sizeof *c);
	c->kind = kind;
	c->name = kind_name (kind);
	c->gipa = gipa;
	c->create = (PFN_vkCreateInstance) gipa (NULL, "vkCreateInstance");
	if (!c->create)
		return;
	PFN_vkEnumerateInstanceVersion ev = (PFN_vkEnumerateInstanceVersion) gipa (NULL, "vkEnumerateInstanceVersion");
	c->api = VK_API_VERSION_1_0;
	if (ev)
		ev (&c->api);
	PFN_vkEnumerateInstanceExtensionProperties ee = (PFN_vkEnumerateInstanceExtensionProperties)
		gipa (NULL, "vkEnumerateInstanceExtensionProperties");
	if (ee && ee (NULL, &c->next, NULL) == VK_SUCCESS && c->next) {
		c->ext = calloc (c->next, sizeof *c->ext);
		if (!c->ext || ee (NULL, &c->next, c->ext) < 0)
			c->next = 0;
	}
	s_nicd++;
}

static int icd_has_ext (const struct vkl_icd *c, const char *name)
{
	for (uint32_t i = 0; i < c->next; i++)
		if (!strcmp (c->ext[i].extensionName, name))
			return 1;
	return 0;
}

static void init_locked (void)
{
	s_debug = getenv ("VK_LOADER_DEBUG") != NULL;
	int order[VKL_MAX_ICD] = { ICD_ANV, ICD_NVK }, n = 2;
	const char *e = getenv ("KORIN_VK_GPU");
	if (e && *e) {
		int o[VKL_MAX_ICD], m = 0;
		char w[16];
		while (*e) {
			size_t l = strcspn (e, ", ");
			if (l && l < sizeof w) {
				memcpy (w, e, l);
				w[l] = 0;
				int k = !strcasecmp (w, "intel") || !strcasecmp (w, "anv") ? ICD_ANV
					: !strcasecmp (w, "nvidia") || !strcasecmp (w, "nvk") ? ICD_NVK : -1;
				int dup = 0;
				for (int i = 0; i < m; i++)
					dup |= o[i] == k;
				if (k >= 0 && !dup && m < VKL_MAX_ICD)
					o[m++] = k;
			}
			e += l;
			while (*e == ',' || *e == ' ')
				e++;
		}
		if (m) {
			memcpy (order, o, sizeof o);
			n = m;
			s_by_type = 0;
		}
	}
	for (int i = 0; i < n; i++)
		add_icd (order[i]);
	s_anv_only = s_nicd == 1 && s_icd[0].kind == ICD_ANV;
	/* l'union des extensions d'instance (la version la plus haute de chacune) */
	uint32_t tot = 0;
	for (int i = 0; i < s_nicd; i++)
		tot += s_icd[i].next;
	s_ext = tot ? calloc (tot, sizeof *s_ext) : NULL;
	for (int i = 0; i < s_nicd && s_ext; i++)
		for (uint32_t j = 0; j < s_icd[i].next; j++) {
			const VkExtensionProperties *x = &s_icd[i].ext[j];
			uint32_t k;
			for (k = 0; k < s_next; k++)
				if (!strcmp (s_ext[k].extensionName, x->extensionName))
					break;
			if (k == s_next)
				s_ext[s_next++] = *x;
			else if (x->specVersion > s_ext[k].specVersion)
				s_ext[k].specVersion = x->specVersion;
		}
	if (s_debug) {
		say ("vkloader : %d pilote(s)%s, %u extensions d'instance", s_nicd,
		     s_anv_only ? " (anv seul : ses fonctions telles quelles)" : "", s_next);
		for (int i = 0; i < s_nicd; i++)
			say ("vkloader :   %s, Vulkan %u.%u.%u, %u extensions d'instance", s_icd[i].name,
			     VK_API_VERSION_MAJOR (s_icd[i].api), VK_API_VERSION_MINOR (s_icd[i].api),
			     VK_API_VERSION_PATCH (s_icd[i].api), s_icd[i].next);
	}
}

static void vkl_init (void)
{
	if (__atomic_load_n (&s_ready, __ATOMIC_ACQUIRE))
		return;
	pthread_mutex_lock (&s_lock);
	if (!s_ready) {
		init_locked ();
		__atomic_store_n (&s_ready, 1, __ATOMIC_RELEASE);
	}
	pthread_mutex_unlock (&s_lock);
}

static VkResult copy_out (uint32_t *count, void *dst, const void *src, uint32_t n, size_t sz)
{
	if (!dst) {
		*count = n;
		return VK_SUCCESS;
	}
	uint32_t m = *count < n ? *count : n;
	if (m)
		memcpy (dst, src, m * sz);
	*count = m;
	return m < n ? VK_INCOMPLETE : VK_SUCCESS;
}

/* ---- commandes globales */
static VKAPI_ATTR VkResult VKAPI_CALL vkl_EnumerateInstanceExtensionProperties (const char *layer, uint32_t *count,
										VkExtensionProperties *props)
{
	if (layer)
		return VK_ERROR_LAYER_NOT_PRESENT;
	return copy_out (count, props, s_ext, s_next, sizeof *s_ext);
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_EnumerateInstanceLayerProperties (uint32_t *count, VkLayerProperties *props)
{
	(void) props;
	*count = 0;
	return VK_SUCCESS;
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_EnumerateInstanceVersion (uint32_t *version)
{
	uint32_t v = VK_API_VERSION_1_0;
	for (int i = 0; i < s_nicd; i++)
		if (s_icd[i].api > v)
			v = s_icd[i].api;
	*version = v;
	return VK_SUCCESS;
}

static int is_inst (VkInstance h)
{
	return h && *(const void *const *) (const void *) h == s_tag_inst;
}

static void free_inst (struct vkl_inst *li, const VkAllocationCallbacks *alloc, int destroy)
{
	for (int i = 0; i < li->nii; i++) {
		struct vkl_iinst *ii = li->ii[i];
		if (destroy && ii->destroy)
			ii->destroy (ii->h, alloc);
		free (ii->pdh);
		free (ii);
	}
	free (li->pd);
	free (li);
}

static int type_rank (VkPhysicalDeviceType t)
{
	switch (t) {
	case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: return 0;
	case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return 1;
	case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: return 2;
	case VK_PHYSICAL_DEVICE_TYPE_CPU: return 3;
	default: return 4;
	}
}

static VkResult enum_icd_pd (struct vkl_iinst *ii)
{
	uint32_t n = 0;
	VkResult r = ii->enum_pd ? ii->enum_pd (ii->h, &n, NULL) : VK_ERROR_INITIALIZATION_FAILED;
	if (r != VK_SUCCESS || !n)
		return r;
	ii->pdh = calloc (n, sizeof *ii->pdh);
	if (!ii->pdh)
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	r = ii->enum_pd (ii->h, &n, ii->pdh);
	if (r < 0)
		return r;
	ii->npd = n;
	return VK_SUCCESS;
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_CreateInstance (const VkInstanceCreateInfo *ci,
							  const VkAllocationCallbacks *alloc, VkInstance *out)
{
	vkl_init ();
	if (s_anv_only)
		return s_icd[0].create (ci, alloc, out);
	if (!s_nicd)
		return VK_ERROR_INCOMPATIBLE_DRIVER;
	for (uint32_t i = 0; i < ci->enabledExtensionCount; i++) {
		int ok = 0;
		for (int k = 0; k < s_nicd && !ok; k++)
			ok = icd_has_ext (&s_icd[k], ci->ppEnabledExtensionNames[i]);
		if (!ok) {
			if (s_debug)
				say ("vkloader : extension d'instance inconnue : %s", ci->ppEnabledExtensionNames[i]);
			return VK_ERROR_EXTENSION_NOT_PRESENT;
		}
	}
	struct vkl_inst *li = calloc (1, sizeof *li);
	const char **names = calloc (ci->enabledExtensionCount + 1, sizeof *names);
	if (!li || !names) {
		free (li);
		free (names);
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	}
	li->tag = s_tag_inst;
	VkResult first = VK_ERROR_INCOMPATIBLE_DRIVER;
	for (int k = 0; k < s_nicd; k++) {
		struct vkl_icd *c = &s_icd[k];
		/* les extensions demandees que ce pilote a ; pas de couches */
		VkInstanceCreateInfo cc = *ci;
		uint32_t m = 0;
		int surf = 0;
		for (uint32_t i = 0; i < ci->enabledExtensionCount; i++)
			if (icd_has_ext (c, ci->ppEnabledExtensionNames[i])) {
				names[m++] = ci->ppEnabledExtensionNames[i];
				surf |= !strcmp (ci->ppEnabledExtensionNames[i], VK_KHR_SURFACE_EXTENSION_NAME);
			}
		cc.enabledExtensionCount = m;
		cc.ppEnabledExtensionNames = m ? names : NULL;
		cc.enabledLayerCount = 0;
		cc.ppEnabledLayerNames = NULL;
		VkInstance h;
		VkResult r = c->create (&cc, alloc, &h);
		if (r != VK_SUCCESS) {
			if (s_debug)
				say ("vkloader : %s : vkCreateInstance : VkResult %d", c->name, (int) r);
			if (first == VK_ERROR_INCOMPATIBLE_DRIVER)
				first = r;
			continue;
		}
		struct vkl_iinst *ii = calloc (1, sizeof *ii + VKL_NPD * sizeof (PFN_vkVoidFunction));
		if (!ii) {
			PFN_vkDestroyInstance d = (PFN_vkDestroyInstance) c->gipa (h, "vkDestroyInstance");
			if (d)
				d (h, alloc);
			first = VK_ERROR_OUT_OF_HOST_MEMORY;
			continue;
		}
		ii->icd = c;
		ii->idx = li->nii;
		ii->h = h;
#define GET(f, n) ii->f = (__typeof__ (ii->f)) c->gipa (h, n)
		GET (destroy, "vkDestroyInstance");
		GET (enum_pd, "vkEnumeratePhysicalDevices");
		GET (enum_groups, "vkEnumeratePhysicalDeviceGroups");
		GET (gdpa, "vkGetDeviceProcAddr");
		GET (create_headless, "vkCreateHeadlessSurfaceEXT");
		GET (destroy_surface, "vkDestroySurfaceKHR");
		GET (cdum, "vkCreateDebugUtilsMessengerEXT");
		GET (ddum, "vkDestroyDebugUtilsMessengerEXT");
		GET (sdum, "vkSubmitDebugUtilsMessageEXT");
		GET (cdrc, "vkCreateDebugReportCallbackEXT");
		GET (ddrc, "vkDestroyDebugReportCallbackEXT");
		GET (drm, "vkDebugReportMessageEXT");
#undef GET
		ii->surface = surf && ii->destroy_surface;
		for (int i = 0; i < VKL_NPD; i++)
			ii->pd_fn[i] = c->gipa (h, vkl_pd_names[i]);
		li->ii[li->nii++] = ii;
		/* les GPU des autres pilotes que anv d'abord : sans eux, le chemin d'anv seul */
		if (c->kind != ICD_ANV) {
			VkResult e = enum_icd_pd (ii);
			if (e < 0 && s_debug)
				say ("vkloader : %s : vkEnumeratePhysicalDevices : VkResult %d", c->name, (int) e);
		}
	}
	free (names);
	if (!li->nii) {
		free (li);
		return first;
	}
	int anv = -1, others = 0;
	for (int i = 0; i < li->nii; i++)
		if (li->ii[i]->icd->kind == ICD_ANV)
			anv = i;
		else
			others += li->ii[i]->npd;
	if (anv >= 0 && !others) {
		/* aucun GPU hors d'anv : l'instance d'anv telle quelle (le chargeur s'efface pour elle) */
		*out = li->ii[anv]->h;
		for (int i = 0; i < li->nii; i++)
			if (i != anv && li->ii[i]->destroy)
				li->ii[i]->destroy (li->ii[i]->h, alloc);
		for (int i = 0; i < li->nii; i++) {
			free (li->ii[i]->pdh);
			free (li->ii[i]);
		}
		free (li);
		if (s_debug)
			say ("vkloader : aucun GPU hors d'anv : l'instance d'anv seule");
		return VK_SUCCESS;
	}
	if (anv >= 0) {
		VkResult e = enum_icd_pd (li->ii[anv]);
		if (e < 0 && s_debug)
			say ("vkloader : anv : vkEnumeratePhysicalDevices : VkResult %d", (int) e);
	}
	/* les GPU du chargeur, dans l'ordre (tri stable : par sorte de GPU, puis par pilote) */
	uint32_t n = 0;
	for (int i = 0; i < li->nii; i++)
		n += li->ii[i]->npd;
	li->pd = n ? calloc (n, sizeof *li->pd) : NULL;
	if (n && !li->pd) {
		free_inst (li, alloc, 1);
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	}
	for (int i = 0; i < li->nii; i++) {
		struct vkl_iinst *ii = li->ii[i];
		PFN_vkGetPhysicalDeviceProperties gp =
			(PFN_vkGetPhysicalDeviceProperties) ii->pd_fn[VKL_PD_vkGetPhysicalDeviceProperties];
		for (uint32_t j = 0; j < ii->npd; j++) {
			struct vkl_pdev p = { s_tag_pd, ii, ii->pdh[j], VK_PHYSICAL_DEVICE_TYPE_OTHER, 0 };
			VkPhysicalDeviceProperties pp;
			if (gp) {
				gp (ii->pdh[j], &pp);
				p.type = pp.deviceType;
			}
			uint32_t at = li->npd;
			if (s_by_type)
				while (at > 0 && type_rank (li->pd[at - 1].type) > type_rank (p.type))
					at--;
			memmove (&li->pd[at + 1], &li->pd[at], (li->npd - at) * sizeof *li->pd);
			li->pd[at] = p;
			li->npd++;
			if (s_debug)
				say ("vkloader : %s : %s", ii->icd->name, gp ? pp.deviceName : "?");
		}
	}
	for (uint32_t j = 0; j < li->npd; j++)
		li->pd[j].rank = j;
	if (s_debug)
		say ("vkloader : instance a %d pilote(s), %u GPU", li->nii, li->npd);
	*out = (VkInstance) li;
	return VK_SUCCESS;
}

/* ---- commandes d'instance */
static VKAPI_ATTR void VKAPI_CALL vkl_DestroyInstance (VkInstance instance, const VkAllocationCallbacks *alloc)
{
	if (instance)
		free_inst ((struct vkl_inst *) instance, alloc, 1);
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_EnumeratePhysicalDevices (VkInstance instance, uint32_t *count,
								    VkPhysicalDevice *out)
{
	struct vkl_inst *li = (struct vkl_inst *) instance;
	if (!out) {
		*count = li->npd;
		return VK_SUCCESS;
	}
	uint32_t m = *count < li->npd ? *count : li->npd;
	for (uint32_t i = 0; i < m; i++)
		out[i] = (VkPhysicalDevice) &li->pd[i];
	*count = m;
	return m < li->npd ? VK_INCOMPLETE : VK_SUCCESS;
}

static struct vkl_pdev *find_pd (struct vkl_inst *li, const struct vkl_iinst *ii, VkPhysicalDevice h)
{
	for (uint32_t i = 0; i < li->npd; i++)
		if (li->pd[i].ii == ii && li->pd[i].handle == h)
			return &li->pd[i];
	return NULL;
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_EnumeratePhysicalDeviceGroups (VkInstance instance, uint32_t *count,
									 VkPhysicalDeviceGroupProperties *props)
{
	struct vkl_inst *li = (struct vkl_inst *) instance;
	/* les groupes de chaque pilote, leurs GPU traduits, dans l'ordre de leur premier GPU */
	VkPhysicalDeviceGroupProperties *all = calloc (li->npd ? li->npd : 1, sizeof *all);
	uint32_t n = 0;
	if (!all)
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	for (int i = 0; i < li->nii; i++) {
		struct vkl_iinst *ii = li->ii[i];
		uint32_t m = 0;
		if (!ii->npd)
			continue;
		if (ii->enum_groups && ii->enum_groups (ii->h, &m, NULL) == VK_SUCCESS && m && n + m <= li->npd) {
			for (uint32_t j = 0; j < m; j++)
				all[n + j].sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GROUP_PROPERTIES;
			if (ii->enum_groups (ii->h, &m, all + n) < 0)
				m = 0;
		} else
			m = 0;
		if (!m) {	/* (un groupe par GPU) */
			for (uint32_t j = 0; j < ii->npd && n + j < li->npd; j++) {
				all[n + j].physicalDeviceCount = 1;
				all[n + j].physicalDevices[0] = ii->pdh[j];
				all[n + j].subsetAllocation = VK_FALSE;
			}
			m = ii->npd;
		}
		for (uint32_t j = n; j < n + m; j++)
			for (uint32_t k = 0; k < all[j].physicalDeviceCount; k++) {
				struct vkl_pdev *p = find_pd (li, ii, all[j].physicalDevices[k]);
				all[j].physicalDevices[k] = p ? (VkPhysicalDevice) p : VK_NULL_HANDLE;
			}
		n += m;
	}
	/* (tri par le rang du premier GPU) */
	for (uint32_t i = 1; i < n; i++) {
		VkPhysicalDeviceGroupProperties g = all[i];
		uint32_t r = g.physicalDeviceCount ? ((struct vkl_pdev *) g.physicalDevices[0])->rank : UINT32_MAX, j = i;
		while (j > 0 && (all[j - 1].physicalDeviceCount ?
				 ((struct vkl_pdev *) all[j - 1].physicalDevices[0])->rank : UINT32_MAX) > r) {
			all[j] = all[j - 1];
			j--;
		}
		all[j] = g;
	}
	VkResult r = VK_SUCCESS;
	if (!props)
		*count = n;
	else {
		uint32_t m = *count < n ? *count : n;
		for (uint32_t i = 0; i < m; i++) {
			props[i].physicalDeviceCount = all[i].physicalDeviceCount;
			memcpy (props[i].physicalDevices, all[i].physicalDevices, sizeof props[i].physicalDevices);
			props[i].subsetAllocation = all[i].subsetAllocation;
		}
		*count = m;
		r = m < n ? VK_INCOMPLETE : VK_SUCCESS;
	}
	free (all);
	return r;
}

/* surfaces : une par pilote qui en a */
static VKAPI_ATTR VkResult VKAPI_CALL vkl_CreateHeadlessSurfaceEXT (VkInstance instance,
								    const VkHeadlessSurfaceCreateInfoEXT *ci,
								    const VkAllocationCallbacks *alloc, VkSurfaceKHR *out)
{
	struct vkl_inst *li = (struct vkl_inst *) instance;
	struct vkl_surface *s = calloc (1, sizeof *s);
	if (!s)
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	s->magic = VKL_SURF_MAGIC;
	VkResult r = VK_ERROR_EXTENSION_NOT_PRESENT;
	int made = 0;
	for (int i = 0; i < li->nii; i++) {
		struct vkl_iinst *ii = li->ii[i];
		if (!ii->surface || !ii->create_headless)
			continue;
		VkResult e = ii->create_headless (ii->h, ci, alloc, &s->h[i]);
		if (e == VK_SUCCESS)
			made++;
		else {
			s->h[i] = VK_NULL_HANDLE;
			r = e;
		}
	}
	if (!made) {
		free (s);
		return r;
	}
	*out = (VkSurfaceKHR) (uintptr_t) s;
	return VK_SUCCESS;
}

static VKAPI_ATTR void VKAPI_CALL vkl_DestroySurfaceKHR (VkInstance instance, VkSurfaceKHR surface,
							 const VkAllocationCallbacks *alloc)
{
	struct vkl_inst *li = (struct vkl_inst *) instance;
	struct vkl_surface *s = (struct vkl_surface *) (uintptr_t) surface;
	if (!s)
		return;
	for (int i = 0; i < li->nii; i++)
		if (s->h[i] && li->ii[i]->destroy_surface)
			li->ii[i]->destroy_surface (li->ii[i]->h, s->h[i], alloc);
	free (s);
}

/* la surface du pilote d'un GPU (VK_NULL_HANDLE : ce pilote n'en a pas) */
static VkSurfaceKHR surf_of (int idx, VkSurfaceKHR surface)
{
	const struct vkl_surface *s = (const struct vkl_surface *) (uintptr_t) surface;
	return s && s->magic == VKL_SURF_MAGIC ? s->h[idx] : VK_NULL_HANDLE;
}

/* messagers : un par pilote */
struct vkl_msgr {
	uint64_t h[VKL_MAX_ICD];
};

static VKAPI_ATTR VkResult VKAPI_CALL vkl_CreateDebugUtilsMessengerEXT (VkInstance instance,
									const VkDebugUtilsMessengerCreateInfoEXT *ci,
									const VkAllocationCallbacks *alloc,
									VkDebugUtilsMessengerEXT *out)
{
	struct vkl_inst *li = (struct vkl_inst *) instance;
	struct vkl_msgr *m = calloc (1, sizeof *m);
	int made = 0;
	if (!m)
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	for (int i = 0; i < li->nii; i++) {
		struct vkl_iinst *ii = li->ii[i];
		VkDebugUtilsMessengerEXT h;
		if (ii->cdum && ii->cdum (ii->h, ci, alloc, &h) == VK_SUCCESS) {
			m->h[i] = (uint64_t) (uintptr_t) h;
			made++;
		}
	}
	if (!made) {
		free (m);
		return VK_ERROR_EXTENSION_NOT_PRESENT;
	}
	*out = (VkDebugUtilsMessengerEXT) (uintptr_t) m;
	return VK_SUCCESS;
}

static VKAPI_ATTR void VKAPI_CALL vkl_DestroyDebugUtilsMessengerEXT (VkInstance instance,
								    VkDebugUtilsMessengerEXT messenger,
								    const VkAllocationCallbacks *alloc)
{
	struct vkl_inst *li = (struct vkl_inst *) instance;
	struct vkl_msgr *m = (struct vkl_msgr *) (uintptr_t) messenger;
	if (!m)
		return;
	for (int i = 0; i < li->nii; i++)
		if (m->h[i] && li->ii[i]->ddum)
			li->ii[i]->ddum (li->ii[i]->h, (VkDebugUtilsMessengerEXT) (uintptr_t) m->h[i], alloc);
	free (m);
}

static VKAPI_ATTR void VKAPI_CALL vkl_SubmitDebugUtilsMessageEXT (VkInstance instance,
								  VkDebugUtilsMessageSeverityFlagBitsEXT sev,
								  VkDebugUtilsMessageTypeFlagsEXT types,
								  const VkDebugUtilsMessengerCallbackDataEXT *data)
{
	struct vkl_inst *li = (struct vkl_inst *) instance;
	for (int i = 0; i < li->nii; i++)	/* (une fois : au premier pilote qui sait) */
		if (li->ii[i]->sdum) {
			li->ii[i]->sdum (li->ii[i]->h, sev, types, data);
			return;
		}
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_CreateDebugReportCallbackEXT (VkInstance instance,
									const VkDebugReportCallbackCreateInfoEXT *ci,
									const VkAllocationCallbacks *alloc,
									VkDebugReportCallbackEXT *out)
{
	struct vkl_inst *li = (struct vkl_inst *) instance;
	struct vkl_msgr *m = calloc (1, sizeof *m);
	int made = 0;
	if (!m)
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	for (int i = 0; i < li->nii; i++) {
		struct vkl_iinst *ii = li->ii[i];
		VkDebugReportCallbackEXT h;
		if (ii->cdrc && ii->cdrc (ii->h, ci, alloc, &h) == VK_SUCCESS) {
			m->h[i] = (uint64_t) (uintptr_t) h;
			made++;
		}
	}
	if (!made) {
		free (m);
		return VK_ERROR_EXTENSION_NOT_PRESENT;
	}
	*out = (VkDebugReportCallbackEXT) (uintptr_t) m;
	return VK_SUCCESS;
}

static VKAPI_ATTR void VKAPI_CALL vkl_DestroyDebugReportCallbackEXT (VkInstance instance,
								    VkDebugReportCallbackEXT cb,
								    const VkAllocationCallbacks *alloc)
{
	struct vkl_inst *li = (struct vkl_inst *) instance;
	struct vkl_msgr *m = (struct vkl_msgr *) (uintptr_t) cb;
	if (!m)
		return;
	for (int i = 0; i < li->nii; i++)
		if (m->h[i] && li->ii[i]->ddrc)
			li->ii[i]->ddrc (li->ii[i]->h, (VkDebugReportCallbackEXT) (uintptr_t) m->h[i], alloc);
	free (m);
}

static VKAPI_ATTR void VKAPI_CALL vkl_DebugReportMessageEXT (VkInstance instance, VkDebugReportFlagsEXT flags,
							     VkDebugReportObjectTypeEXT type, uint64_t object,
							     size_t location, int32_t code, const char *layer,
							     const char *msg)
{
	struct vkl_inst *li = (struct vkl_inst *) instance;
	for (int i = 0; i < li->nii; i++)
		if (li->ii[i]->drm) {
			li->ii[i]->drm (li->ii[i]->h, flags, type, object, location, code, layer, msg);
			return;
		}
}

/* ---- commandes d'appareil physique ecrites a la main */
#define PD(p) const struct vkl_pdev *p = (const struct vkl_pdev *) physicalDevice

static VKAPI_ATTR VkResult VKAPI_CALL vkl_CreateDevice (VkPhysicalDevice physicalDevice, const VkDeviceCreateInfo *ci,
							const VkAllocationCallbacks *alloc, VkDevice *out)
{
	PD (p);
	const struct vkl_iinst *ii = p->ii;
	/* VkDeviceGroupDeviceCreateInfo : les GPU du chargeur remplaces par ceux du pilote, le temps de l'appel (dans
	 * la chaine du programme, comme le fait Vulkan-Loader ; remise en etat ensuite) */
	VkBaseInStructure *link = NULL;
	const VkBaseInStructure *orig = NULL;
	VkDeviceGroupDeviceCreateInfo g;
	VkPhysicalDevice *hs = NULL;
	for (VkBaseInStructure *pv = (VkBaseInStructure *) ci; pv->pNext; pv = (VkBaseInStructure *) pv->pNext)
		if (pv->pNext->sType == VK_STRUCTURE_TYPE_DEVICE_GROUP_DEVICE_CREATE_INFO) {
			const VkDeviceGroupDeviceCreateInfo *gi = (const VkDeviceGroupDeviceCreateInfo *) pv->pNext;
			if (gi->physicalDeviceCount && gi->pPhysicalDevices) {
				hs = calloc (gi->physicalDeviceCount, sizeof *hs);
				if (!hs)
					return VK_ERROR_OUT_OF_HOST_MEMORY;
				for (uint32_t k = 0; k < gi->physicalDeviceCount; k++) {
					const struct vkl_pdev *q = (const struct vkl_pdev *) gi->pPhysicalDevices[k];
					if (!q || q->ii != ii) {	/* (deux pilotes dans un groupe : impossible) */
						free (hs);
						return VK_ERROR_INITIALIZATION_FAILED;
					}
					hs[k] = q->handle;
				}
				g = *gi;
				g.pPhysicalDevices = hs;
				link = pv;
				orig = pv->pNext;
				link->pNext = (const VkBaseInStructure *) &g;
			}
			break;
		}
	VkResult r = ((PFN_vkCreateDevice) vkl_pd_fn (p, VKL_PD_vkCreateDevice)) (p->handle, ci, alloc, out);
	if (link)
		link->pNext = orig;
	free (hs);
	if (r != VK_SUCCESS)
		return r;
	struct vkl_device *d = calloc (1, sizeof *d);
	if (!d) {
		PFN_vkDestroyDevice dd = (PFN_vkDestroyDevice) ii->gdpa (*out, "vkDestroyDevice");
		if (dd)
			dd (*out, alloc);
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	}
	d->magic = VKL_DEV_MAGIC;
	d->ii = ii;
	d->handle = *out;
	for (int i = 0; i < VKL_NDEV; i++)
		d->fn[i] = ii->gdpa (*out, vkl_dev_names[i]);
	/* le premier mot de l'appareil : la table du chargeur (VK_LOADER_DATA, laisse au chargeur par le pilote) */
	*(void **) (void *) *out = d;
	return VK_SUCCESS;
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_EnumerateDeviceLayerProperties (VkPhysicalDevice physicalDevice,
									  uint32_t *count, VkLayerProperties *props)
{
	(void) physicalDevice;
	(void) props;
	*count = 0;
	return VK_SUCCESS;
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_GetPhysicalDeviceSurfaceSupportKHR (VkPhysicalDevice physicalDevice,
									      uint32_t family, VkSurfaceKHR surface,
									      VkBool32 *supported)
{
	PD (p);
	VkSurfaceKHR s = surf_of (p->ii->idx, surface);
	PFN_vkGetPhysicalDeviceSurfaceSupportKHR f =
		(PFN_vkGetPhysicalDeviceSurfaceSupportKHR) p->ii->pd_fn[VKL_PD_vkGetPhysicalDeviceSurfaceSupportKHR];
	if (!s || !f) {		/* (un pilote sans surface : ce GPU ne sait pas montrer) */
		*supported = VK_FALSE;
		return VK_SUCCESS;
	}
	return f (p->handle, family, s, supported);
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_GetPhysicalDeviceSurfaceCapabilitiesKHR (VkPhysicalDevice physicalDevice,
										   VkSurfaceKHR surface,
										   VkSurfaceCapabilitiesKHR *caps)
{
	PD (p);
	VkSurfaceKHR s = surf_of (p->ii->idx, surface);
	PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR f = (PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR)
		p->ii->pd_fn[VKL_PD_vkGetPhysicalDeviceSurfaceCapabilitiesKHR];
	return s && f ? f (p->handle, s, caps) : VK_ERROR_SURFACE_LOST_KHR;
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_GetPhysicalDeviceSurfaceCapabilities2EXT (VkPhysicalDevice physicalDevice,
										    VkSurfaceKHR surface,
										    VkSurfaceCapabilities2EXT *caps)
{
	PD (p);
	VkSurfaceKHR s = surf_of (p->ii->idx, surface);
	PFN_vkGetPhysicalDeviceSurfaceCapabilities2EXT f = (PFN_vkGetPhysicalDeviceSurfaceCapabilities2EXT)
		p->ii->pd_fn[VKL_PD_vkGetPhysicalDeviceSurfaceCapabilities2EXT];
	return s && f ? f (p->handle, s, caps) : VK_ERROR_SURFACE_LOST_KHR;
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_GetPhysicalDeviceSurfaceFormatsKHR (VkPhysicalDevice physicalDevice,
									      VkSurfaceKHR surface, uint32_t *count,
									      VkSurfaceFormatKHR *formats)
{
	PD (p);
	VkSurfaceKHR s = surf_of (p->ii->idx, surface);
	PFN_vkGetPhysicalDeviceSurfaceFormatsKHR f =
		(PFN_vkGetPhysicalDeviceSurfaceFormatsKHR) p->ii->pd_fn[VKL_PD_vkGetPhysicalDeviceSurfaceFormatsKHR];
	if ((surface && !s) || !f) {
		*count = 0;
		return VK_SUCCESS;
	}
	return f (p->handle, s, count, formats);
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_GetPhysicalDeviceSurfacePresentModesKHR (VkPhysicalDevice physicalDevice,
										   VkSurfaceKHR surface,
										   uint32_t *count,
										   VkPresentModeKHR *modes)
{
	PD (p);
	VkSurfaceKHR s = surf_of (p->ii->idx, surface);
	PFN_vkGetPhysicalDeviceSurfacePresentModesKHR f = (PFN_vkGetPhysicalDeviceSurfacePresentModesKHR)
		p->ii->pd_fn[VKL_PD_vkGetPhysicalDeviceSurfacePresentModesKHR];
	if ((surface && !s) || !f) {
		*count = 0;
		return VK_SUCCESS;
	}
	return f (p->handle, s, count, modes);
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_GetPhysicalDevicePresentRectanglesKHR (VkPhysicalDevice physicalDevice,
										 VkSurfaceKHR surface, uint32_t *count,
										 VkRect2D *rects)
{
	PD (p);
	VkSurfaceKHR s = surf_of (p->ii->idx, surface);
	PFN_vkGetPhysicalDevicePresentRectanglesKHR f = (PFN_vkGetPhysicalDevicePresentRectanglesKHR)
		p->ii->pd_fn[VKL_PD_vkGetPhysicalDevicePresentRectanglesKHR];
	if (!s || !f) {
		*count = 0;
		return VK_SUCCESS;
	}
	return f (p->handle, s, count, rects);
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_GetPhysicalDeviceSurfaceCapabilities2KHR (
	VkPhysicalDevice physicalDevice, const VkPhysicalDeviceSurfaceInfo2KHR *info, VkSurfaceCapabilities2KHR *caps)
{
	PD (p);
	VkPhysicalDeviceSurfaceInfo2KHR i = *info;
	i.surface = surf_of (p->ii->idx, info->surface);
	PFN_vkGetPhysicalDeviceSurfaceCapabilities2KHR f = (PFN_vkGetPhysicalDeviceSurfaceCapabilities2KHR)
		p->ii->pd_fn[VKL_PD_vkGetPhysicalDeviceSurfaceCapabilities2KHR];
	if ((info->surface && !i.surface) || !f)
		return VK_ERROR_SURFACE_LOST_KHR;
	return f (p->handle, &i, caps);
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_GetPhysicalDeviceSurfaceFormats2KHR (
	VkPhysicalDevice physicalDevice, const VkPhysicalDeviceSurfaceInfo2KHR *info, uint32_t *count,
	VkSurfaceFormat2KHR *formats)
{
	PD (p);
	VkPhysicalDeviceSurfaceInfo2KHR i = *info;
	i.surface = surf_of (p->ii->idx, info->surface);
	PFN_vkGetPhysicalDeviceSurfaceFormats2KHR f = (PFN_vkGetPhysicalDeviceSurfaceFormats2KHR)
		p->ii->pd_fn[VKL_PD_vkGetPhysicalDeviceSurfaceFormats2KHR];
	if ((info->surface && !i.surface) || !f) {
		*count = 0;
		return VK_SUCCESS;
	}
	return f (p->handle, &i, count, formats);
}

/* ---- commandes d'appareil ecrites a la main */
static struct vkl_device *dev_of (const void *h)
{
	if (!h)
		return NULL;
	struct vkl_device *d = *(struct vkl_device *const *) h;
	if ((uintptr_t) d == 0x01CDC0DE || (uintptr_t) d < 4096 || d->magic != VKL_DEV_MAGIC)	/* (ICD_LOADER_MAGIC) */
		return NULL;
	return d;
}

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkl_GetDeviceProcAddr (VkDevice device, const char *name);

static VKAPI_ATTR void VKAPI_CALL vkl_DestroyDevice (VkDevice device, const VkAllocationCallbacks *alloc)
{
	struct vkl_device *d = dev_of (device);
	if (!d)
		return;
	PFN_vkDestroyDevice f = (PFN_vkDestroyDevice) d->fn[VKL_DEV_vkDestroyDevice];
	if (f)
		f (device, alloc);
	free (d);
}

static VKAPI_ATTR void VKAPI_CALL vkl_GetDeviceQueue (VkDevice device, uint32_t family, uint32_t index, VkQueue *queue)
{
	struct vkl_device *d = dev_of (device);
	((PFN_vkGetDeviceQueue) vkl_dev_fn (device, VKL_DEV_vkGetDeviceQueue)) (device, family, index, queue);
	if (*queue)
		*(void **) (void *) *queue = d;
}

static VKAPI_ATTR void VKAPI_CALL vkl_GetDeviceQueue2 (VkDevice device, const VkDeviceQueueInfo2 *info, VkQueue *queue)
{
	struct vkl_device *d = dev_of (device);
	((PFN_vkGetDeviceQueue2) vkl_dev_fn (device, VKL_DEV_vkGetDeviceQueue2)) (device, info, queue);
	if (*queue)
		*(void **) (void *) *queue = d;
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_AllocateCommandBuffers (VkDevice device,
								  const VkCommandBufferAllocateInfo *info,
								  VkCommandBuffer *cbs)
{
	struct vkl_device *d = dev_of (device);
	VkResult r = ((PFN_vkAllocateCommandBuffers) vkl_dev_fn (device, VKL_DEV_vkAllocateCommandBuffers)) (device,
													     info, cbs);
	if (r == VK_SUCCESS)
		for (uint32_t i = 0; i < info->commandBufferCount; i++)
			if (cbs[i])
				*(void **) (void *) cbs[i] = d;
	return r;
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_CreateSwapchainKHR (VkDevice device, const VkSwapchainCreateInfoKHR *ci,
							      const VkAllocationCallbacks *alloc,
							      VkSwapchainKHR *swapchain)
{
	struct vkl_device *d = dev_of (device);
	VkSwapchainCreateInfoKHR c = *ci;
	c.surface = surf_of (d->ii->idx, ci->surface);
	if (!c.surface)
		return VK_ERROR_SURFACE_LOST_KHR;
	return ((PFN_vkCreateSwapchainKHR) vkl_dev_fn (device, VKL_DEV_vkCreateSwapchainKHR)) (device, &c, alloc,
											     swapchain);
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_CreateSharedSwapchainsKHR (VkDevice device, uint32_t n,
								     const VkSwapchainCreateInfoKHR *ci,
								     const VkAllocationCallbacks *alloc,
								     VkSwapchainKHR *swapchains)
{
	struct vkl_device *d = dev_of (device);
	VkSwapchainCreateInfoKHR *c = calloc (n ? n : 1, sizeof *c);
	if (!c)
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	for (uint32_t i = 0; i < n; i++) {
		c[i] = ci[i];
		c[i].surface = surf_of (d->ii->idx, ci[i].surface);
		if (!c[i].surface) {
			free (c);
			return VK_ERROR_SURFACE_LOST_KHR;
		}
	}
	VkResult r = ((PFN_vkCreateSharedSwapchainsKHR) vkl_dev_fn (device, VKL_DEV_vkCreateSharedSwapchainsKHR)) (
		device, n, c, alloc, swapchains);
	free (c);
	return r;
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_GetDeviceGroupSurfacePresentModesKHR (VkDevice device, VkSurfaceKHR surface,
										VkDeviceGroupPresentModeFlagsKHR *modes)
{
	struct vkl_device *d = dev_of (device);
	VkSurfaceKHR s = surf_of (d->ii->idx, surface);
	if (!s)
		return VK_ERROR_SURFACE_LOST_KHR;
	return ((PFN_vkGetDeviceGroupSurfacePresentModesKHR) vkl_dev_fn (
		device, VKL_DEV_vkGetDeviceGroupSurfacePresentModesKHR)) (device, s, modes);
}

/* les objets du chargeur nommes par VK_EXT_debug_utils / debug_marker : ceux du pilote de l'appareil */
static uint64_t obj_of (const struct vkl_device *d, int kind, uint64_t h)
{
	if (!h)
		return h;
	if (kind == 1)		/* instance */
		return (uint64_t) (uintptr_t) d->ii->h;
	if (kind == 2) {	/* GPU */
		const struct vkl_pdev *p = (const struct vkl_pdev *) (uintptr_t) h;
		return p->tag == s_tag_pd ? (uint64_t) (uintptr_t) p->handle : h;
	}
	if (kind == 3)		/* surface */
		return (uint64_t) (uintptr_t) surf_of (d->ii->idx, (VkSurfaceKHR) (uintptr_t) h);
	return h;
}

static int utils_kind (VkObjectType t)
{
	return t == VK_OBJECT_TYPE_INSTANCE ? 1 : t == VK_OBJECT_TYPE_PHYSICAL_DEVICE ? 2
		: t == VK_OBJECT_TYPE_SURFACE_KHR ? 3 : 0;
}

static int report_kind (VkDebugReportObjectTypeEXT t)
{
	return t == VK_DEBUG_REPORT_OBJECT_TYPE_INSTANCE_EXT ? 1 : t == VK_DEBUG_REPORT_OBJECT_TYPE_PHYSICAL_DEVICE_EXT ? 2
		: t == VK_DEBUG_REPORT_OBJECT_TYPE_SURFACE_KHR_EXT ? 3 : 0;
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_SetDebugUtilsObjectNameEXT (VkDevice device,
								      const VkDebugUtilsObjectNameInfoEXT *info)
{
	struct vkl_device *d = dev_of (device);
	VkDebugUtilsObjectNameInfoEXT i = *info;
	i.objectHandle = obj_of (d, utils_kind (info->objectType), info->objectHandle);
	return ((PFN_vkSetDebugUtilsObjectNameEXT) vkl_dev_fn (device, VKL_DEV_vkSetDebugUtilsObjectNameEXT)) (device,
													       &i);
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_SetDebugUtilsObjectTagEXT (VkDevice device,
								     const VkDebugUtilsObjectTagInfoEXT *info)
{
	struct vkl_device *d = dev_of (device);
	VkDebugUtilsObjectTagInfoEXT i = *info;
	i.objectHandle = obj_of (d, utils_kind (info->objectType), info->objectHandle);
	return ((PFN_vkSetDebugUtilsObjectTagEXT) vkl_dev_fn (device, VKL_DEV_vkSetDebugUtilsObjectTagEXT)) (device,
													     &i);
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_DebugMarkerSetObjectNameEXT (VkDevice device,
								       const VkDebugMarkerObjectNameInfoEXT *info)
{
	struct vkl_device *d = dev_of (device);
	VkDebugMarkerObjectNameInfoEXT i = *info;
	i.object = obj_of (d, report_kind (info->objectType), info->object);
	return ((PFN_vkDebugMarkerSetObjectNameEXT) vkl_dev_fn (device, VKL_DEV_vkDebugMarkerSetObjectNameEXT)) (device,
														 &i);
}

static VKAPI_ATTR VkResult VKAPI_CALL vkl_DebugMarkerSetObjectTagEXT (VkDevice device,
								      const VkDebugMarkerObjectTagInfoEXT *info)
{
	struct vkl_device *d = dev_of (device);
	VkDebugMarkerObjectTagInfoEXT i = *info;
	i.object = obj_of (d, report_kind (info->objectType), info->object);
	return ((PFN_vkDebugMarkerSetObjectTagEXT) vkl_dev_fn (device, VKL_DEV_vkDebugMarkerSetObjectTagEXT)) (device,
													       &i);
}

/* ---- les fonctions du chargeur, par nom */
enum { NEED_NONE, NEED_SURFACE, NEED_HEADLESS, NEED_UTILS, NEED_REPORT };
struct vkl_named {
	const char *name;
	PFN_vkVoidFunction fn;
	int need;
};
#define F(n, need) { "vk" #n, (PFN_vkVoidFunction) vkl_##n, need }
static const struct vkl_named s_named[] = {
	{ "vkGetInstanceProcAddr", (PFN_vkVoidFunction) vk_icdGetInstanceProcAddr, NEED_NONE },
	{ "vkCreateInstance", (PFN_vkVoidFunction) vkl_CreateInstance, NEED_NONE },
	{ "vkEnumerateInstanceExtensionProperties", (PFN_vkVoidFunction) vkl_EnumerateInstanceExtensionProperties, NEED_NONE },
	{ "vkEnumerateInstanceLayerProperties", (PFN_vkVoidFunction) vkl_EnumerateInstanceLayerProperties, NEED_NONE },
	{ "vkEnumerateInstanceVersion", (PFN_vkVoidFunction) vkl_EnumerateInstanceVersion, NEED_NONE },
	{ "vkDestroyInstance", (PFN_vkVoidFunction) vkl_DestroyInstance, NEED_NONE },
	{ "vkEnumeratePhysicalDevices", (PFN_vkVoidFunction) vkl_EnumeratePhysicalDevices, NEED_NONE },
	{ "vkEnumeratePhysicalDeviceGroups", (PFN_vkVoidFunction) vkl_EnumeratePhysicalDeviceGroups, NEED_NONE },
	{ "vkEnumeratePhysicalDeviceGroupsKHR", (PFN_vkVoidFunction) vkl_EnumeratePhysicalDeviceGroups, NEED_NONE },
	F (CreateHeadlessSurfaceEXT, NEED_HEADLESS),
	F (DestroySurfaceKHR, NEED_SURFACE),
	F (CreateDebugUtilsMessengerEXT, NEED_UTILS),
	F (DestroyDebugUtilsMessengerEXT, NEED_UTILS),
	F (SubmitDebugUtilsMessageEXT, NEED_UTILS),
	F (CreateDebugReportCallbackEXT, NEED_REPORT),
	F (DestroyDebugReportCallbackEXT, NEED_REPORT),
	F (DebugReportMessageEXT, NEED_REPORT),
	F (CreateDevice, NEED_NONE),
	F (EnumerateDeviceLayerProperties, NEED_NONE),
	F (GetPhysicalDeviceSurfaceSupportKHR, NEED_SURFACE),
	F (GetPhysicalDeviceSurfaceCapabilitiesKHR, NEED_SURFACE),
	F (GetPhysicalDeviceSurfaceFormatsKHR, NEED_SURFACE),
	F (GetPhysicalDeviceSurfacePresentModesKHR, NEED_SURFACE),
	F (GetPhysicalDeviceSurfaceCapabilities2KHR, NEED_SURFACE),
	F (GetPhysicalDeviceSurfaceFormats2KHR, NEED_SURFACE),
	F (GetPhysicalDevicePresentRectanglesKHR, NEED_SURFACE),
	F (GetPhysicalDeviceSurfaceCapabilities2EXT, NEED_SURFACE),
	F (GetDeviceProcAddr, NEED_NONE),
	F (DestroyDevice, NEED_NONE),
	F (GetDeviceQueue, NEED_NONE),
	F (GetDeviceQueue2, NEED_NONE),
	F (AllocateCommandBuffers, NEED_NONE),
	F (CreateSwapchainKHR, NEED_NONE),
	F (CreateSharedSwapchainsKHR, NEED_NONE),
	F (GetDeviceGroupSurfacePresentModesKHR, NEED_NONE),
	F (SetDebugUtilsObjectNameEXT, NEED_NONE),
	F (SetDebugUtilsObjectTagEXT, NEED_NONE),
	F (DebugMarkerSetObjectNameEXT, NEED_NONE),
	F (DebugMarkerSetObjectTagEXT, NEED_NONE),
};
#undef F

static int needed (const struct vkl_inst *li, int need)
{
	for (int i = 0; i < li->nii; i++) {
		const struct vkl_iinst *ii = li->ii[i];
		if (need == NEED_NONE || (need == NEED_SURFACE && ii->surface) ||
		    (need == NEED_HEADLESS && ii->surface && ii->create_headless) || (need == NEED_UTILS && ii->cdum) ||
		    (need == NEED_REPORT && ii->cdrc))
			return 1;
	}
	return 0;
}

/* vkGetInstanceProcAddr d'une instance du chargeur */
static PFN_vkVoidFunction inst_proc (const struct vkl_inst *li, const char *name)
{
	for (size_t i = 0; i < sizeof s_named / sizeof s_named[0]; i++)
		if (!strcmp (name, s_named[i].name))
			return needed (li, s_named[i].need) ? s_named[i].fn : NULL;
	int k = find_name (vkl_pd_names, VKL_NPD, name);
	if (k >= 0) {
		for (int i = 0; i < li->nii; i++)
			if (li->ii[i]->pd_fn[k])
				return vkl_pd_tramp[k];
		return NULL;
	}
	k = find_name (vkl_dev_names, VKL_NDEV, name);
	return k >= 0 ? vkl_dev_tramp[k] : NULL;
}

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkl_GetDeviceProcAddr (VkDevice device, const char *name)
{
	const struct vkl_device *d = dev_of (device);
	if (!d || !name)
		return NULL;
	for (size_t i = 0; i < sizeof s_named / sizeof s_named[0]; i++)
		if (!strcmp (name, s_named[i].name)) {
			int k = find_name (vkl_dev_names, VKL_NDEV, name);
			if (k < 0)
				break;		/* (une commande d'instance : celle du pilote, NULL) */
			return d->fn[k] ? s_named[i].fn : NULL;
		}
	return d->ii->gdpa (device, name);
}

/* ---- l'interface d'un pilote, exportee par le kit : celle du chargeur */
EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vk_icdGetInstanceProcAddr (VkInstance instance, const char *name)
{
	if (!name)
		return NULL;
	if (!instance) {
		vkl_init ();
		if (s_anv_only)
			return anv_icdGetInstanceProcAddr (NULL, name);
		if (!strcmp (name, "vkGetInstanceProcAddr"))
			return (PFN_vkVoidFunction) vk_icdGetInstanceProcAddr;
		if (!strcmp (name, "vkCreateInstance"))
			return (PFN_vkVoidFunction) vkl_CreateInstance;
		if (!strcmp (name, "vkEnumerateInstanceExtensionProperties"))
			return (PFN_vkVoidFunction) vkl_EnumerateInstanceExtensionProperties;
		if (!strcmp (name, "vkEnumerateInstanceLayerProperties"))
			return (PFN_vkVoidFunction) vkl_EnumerateInstanceLayerProperties;
		if (!strcmp (name, "vkEnumerateInstanceVersion"))
			return (PFN_vkVoidFunction) vkl_EnumerateInstanceVersion;
		return NULL;
	}
	if (is_inst (instance))
		return inst_proc ((const struct vkl_inst *) instance, name);
	return anv_icdGetInstanceProcAddr (instance, name);	/* (une instance d'anv seul) */
}

EXPORT VKAPI_ATTR VkResult VKAPI_CALL vk_icdNegotiateLoaderICDInterfaceVersion (uint32_t *version)
{
	return anv_icdNegotiateLoaderICDInterfaceVersion (version);
}

EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vk_icdGetPhysicalDeviceProcAddr (VkInstance instance, const char *name)
{
	if (!is_inst (instance))
		return anv_icdGetPhysicalDeviceProcAddr (instance, name);
	if (!name || find_name (vkl_pd_names, VKL_NPD, name) < 0)
		return NULL;
	return inst_proc ((const struct vkl_inst *) instance, name);
}
