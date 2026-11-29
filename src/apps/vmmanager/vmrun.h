/*
 * vmrun.h -- Machines virtuelles : ce qui touche aux process et aux fichiers. Lancer QEMU (sortie dans qemu.log),
 * lancer qemu-img et lire ce qu'il dit, l'état des machines qui tournent (/tmp/vmmanager/<clé>.run : l'app,
 * rouverte, les retrouve), le port QMP libre, la mémoire et les cœurs de l'hôte. POSIX, avec ce que Korin a de plus
 * sous __armpi__ (la liste des process du noyau : le nom du process d'un pid).
 */
#ifndef VMRUN_H
#define VMRUN_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VM_RUN_DIR	"/tmp/vmmanager"

/* le dossier des .run : VM_RUN_DIR (la variable VMMANAGER_RUN_DIR le change, pour l'essai sur l'hôte) */
const char *vm_run_dir (void);

/* une machine qui tourne */
struct vm_run
{
	int pid;
	int port;			/* son port QMP */
	long started;			/* l'heure du démarrage (secondes, temps réel) */
	char dir[256];			/* son dossier (vérifié à la lecture) */
};

/* l'hyperviseur du noyau de Korin (vu par QEMU comme l'accélérateur « nvmm ») : SYS_HV, op 31 -> HV_* ;
 * < 0 : noyau sans hyperviseur (ancien, ou le Pi) */
enum { HV_OFF = 0, HV_AMDV = 1, HV_VTX = 2, HV_NOCPU = 3 };
int hv_state (void);
/* -> 1 : l'accélération matérielle est prête (AMD-V ou VT-x) */
int hv_available (void);

/* l'hôte : mémoire en Mo, cœurs (0 : inconnus) */
int vm_host_mb (void);
int vm_host_cores (void);

/* la clé d'une machine (pour son .run) : le nom de son dossier, réduit à [A-Za-z0-9._-] */
void vm_run_key (const char *dir, char *out, size_t cap);
/* -> 0 : lu, et le process vit encore (sinon le .run est retiré : -1) */
int vm_run_read (const char *dir, struct vm_run *r);
int vm_run_write (const char *dir, const struct vm_run *r);
void vm_run_remove (const char *dir);
/* un port QMP libre (VM_QMP_BASE + n : aucun .run ne le prend, personne n'y répond) ; -1 : aucun */
int vm_run_free_port (void);

/* le process vit-il ? (sous Korin : et son nom est celui de QEMU) -> 1 */
int vm_pid_alive (int pid);
/* ce que le noyau dit du process : le temps de ses threads (ms), leur nombre, son tas (Ko) -> 0 ; -1 inconnu
 * (l'hôte de l'essai : pas d'appel pour cela) */
int vm_proc_stats (int pid, long long *runtime_ms, int *threads, long long *heap_kb);

/* relève un fils fini (sans attendre) -> 1 : fini, *status son code */
int vm_reap (int pid, int *status);

/* lance argv[0] sans attendre, sa sortie et ses erreurs dans log (vidé avant) -> 0, *pid ; sinon errno */
int vm_spawn (char *const *argv, const char *log, int *pid);
/* lance argv[0] et attend sa fin ; ce qu'il écrit dans out -> son code de sortie (>= 0), ou -errno */
int vm_tool (char *const *argv, char *out, size_t cap);

/* utilitaires de fichiers */
int vm_exists (const char *path);		/* 1 : le fichier ou le dossier existe */
int vm_is_dir (const char *path);
long long vm_file_size (const char *path);	/* -1 : absent */
int vm_copy_file (const char *src, const char *dst);	/* -> 0 ; -1 */
int vm_mkdirs (const char *path);		/* les dossiers manquants -> 0 */
/* les dernières lignes d'un fichier (le journal de QEMU) -> octets */
int vm_tail (const char *path, char *out, size_t cap, int lines);

#ifdef __cplusplus
}
#endif

#endif
