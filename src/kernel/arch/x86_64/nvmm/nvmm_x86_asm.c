/* Entrées et sorties de l'invité : traduction pour le noyau de Korin de nvmm_x86_svmfunc.S et nvmm_x86_vmxfunc.S
 * de NetBSD (Maxime Villard, licence BSD-2, voir nvmm_x86_svm.c). Mêmes conventions d'appel :
 *   svm_vmrun(pa du VMCB, gprs)            0
 *   vmx_vmlaunch(gprs), vmx_vmresume(gprs)   0 après une sortie de l'invité, -1 si l'entrée a échoué
 *   _vmx_vmxon(&pa), _vmx_vmxoff()           0, ou -1
 * gprs : NVMM_X64_GPR_* * 8 (RAX 0, RCX 1, RDX 2, RBX 3, RSP 4, RBP 5, RSI 6, RDI 7, R8..R15 8..15).
 * Différence avec NetBSD : la base de la GDT est relue par sgdt (pas de CPUVAR), et DS/ES sont mis au sélecteur
 * de données du noyau de Korin (0x10) plutôt qu'à celui de l'utilisateur. */

__asm__(
	".text\n"
	/* ---------------- SVM ---------------- */
	".globl svm_vmrun\n"
	".type svm_vmrun, @function\n"
	"svm_vmrun:\n"
	"	pushq %rbx\n"
	"	pushq %rbp\n"
	"	pushq %r12\n"
	"	pushq %r13\n"
	"	pushq %r14\n"
	"	pushq %r15\n"
	/* TR de l'hôte */
	"	strw %ax\n"
	"	pushq %rax\n"
	/* GSBASE de l'hôte (celui du noyau : GS pointe sur la struct cpu) */
	"	movq $0xC0000101, %rcx\n"
	"	rdmsr\n"
	"	pushq %rdx\n"
	"	pushq %rax\n"
	/* LDT de l'hôte */
	"	sldtw %ax\n"
	"	pushq %rax\n"
	"	pushq %rsi\n"
	"	pushq %rdi\n"
	"	movq %rsi, %rax\n"
	"	movq 8(%rax), %rcx\n"
	"	movq 16(%rax), %rdx\n"
	"	movq 24(%rax), %rbx\n"
	"	movq 40(%rax), %rbp\n"
	"	movq 48(%rax), %rsi\n"
	"	movq 56(%rax), %rdi\n"
	"	movq 64(%rax), %r8\n"
	"	movq 72(%rax), %r9\n"
	"	movq 80(%rax), %r10\n"
	"	movq 88(%rax), %r11\n"
	"	movq 96(%rax), %r12\n"
	"	movq 104(%rax), %r13\n"
	"	movq 112(%rax), %r14\n"
	"	movq 120(%rax), %r15\n"
	"	popq %rax\n"
	"	vmload %rax\n"
	"	vmrun %rax\n"
	"	vmsave %rax\n"
	"	popq %rax\n"
	"	movq %rcx, 8(%rax)\n"
	"	movq %rdx, 16(%rax)\n"
	"	movq %rbx, 24(%rax)\n"
	"	movq %rbp, 40(%rax)\n"
	"	movq %rsi, 48(%rax)\n"
	"	movq %rdi, 56(%rax)\n"
	"	movq %r8, 64(%rax)\n"
	"	movq %r9, 72(%rax)\n"
	"	movq %r10, 80(%rax)\n"
	"	movq %r11, 88(%rax)\n"
	"	movq %r12, 96(%rax)\n"
	"	movq %r13, 104(%rax)\n"
	"	movq %r14, 112(%rax)\n"
	"	movq %r15, 120(%rax)\n"
	"	popq %rax\n"
	"	lldtw %ax\n"
	"	xorq %rax, %rax\n"
	"	movw %ax, %fs\n"
	"	movw %ax, %gs\n"
	"	popq %rax\n"
	"	popq %rdx\n"
	"	movq $0xC0000101, %rcx\n"
	"	wrmsr\n"
	/* TR : le descripteur repasse « libre » avant ltr */
	"	popq %rax\n"
	"	movzwq %ax, %rdx\n"
	"	subq $16, %rsp\n"
	"	sgdt (%rsp)\n"
	"	movq 2(%rsp), %rax\n"
	"	addq $16, %rsp\n"
	"	andl $~0x0200, 4(%rax,%rdx,1)\n"
	"	ltrw %dx\n"
	"	popq %r15\n"
	"	popq %r14\n"
	"	popq %r13\n"
	"	popq %r12\n"
	"	popq %rbp\n"
	"	popq %rbx\n"
	"	xorq %rax, %rax\n"
	"	retq\n"
	".size svm_vmrun, . - svm_vmrun\n"

	/* ---------------- VMX ---------------- */
	".globl _vmx_vmxon\n"
	"_vmx_vmxon:\n"
	"	vmxon (%rdi)\n"
	"	jz 1f\n"
	"	jc 1f\n"
	"	xorq %rax, %rax\n"
	"	retq\n"
	"1:	movq $-1, %rax\n"
	"	retq\n"

	".globl _vmx_vmxoff\n"
	"_vmx_vmxoff:\n"
	"	vmxoff\n"
	"	jz 1f\n"
	"	jc 1f\n"
	"	xorq %rax, %rax\n"
	"	retq\n"
	"1:	movq $-1, %rax\n"
	"	retq\n"

#define VMX_ENTER(name, insn)                                                         \
	".globl " name "\n" name ":\n"                                                 \
	"	pushq %rbx\n"                                                         \
	"	pushq %rbp\n"                                                         \
	"	pushq %r12\n"                                                         \
	"	pushq %r13\n"                                                         \
	"	pushq %r14\n"                                                         \
	"	pushq %r15\n"                                                         \
	"	sldtw %ax\n"                                                          \
	"	pushq %rax\n"                                                         \
	"	movq %rdi, %rax\n"                                                    \
	"	pushq %rax\n"                                                         \
	"	movq $0x6C14, %rdi\n" /* VMCS_HOST_RSP */                             \
	"	movq %rsp, %rsi\n"                                                    \
	"	vmwrite %rsi, %rdi\n"                                                 \
	"	movq 8(%rax), %rcx\n"                                                 \
	"	movq 16(%rax), %rdx\n"                                                \
	"	movq 24(%rax), %rbx\n"                                                \
	"	movq 40(%rax), %rbp\n"                                                \
	"	movq 48(%rax), %rsi\n"                                                \
	"	movq 56(%rax), %rdi\n"                                                \
	"	movq 64(%rax), %r8\n"                                                 \
	"	movq 72(%rax), %r9\n"                                                 \
	"	movq 80(%rax), %r10\n"                                                \
	"	movq 88(%rax), %r11\n"                                                \
	"	movq 96(%rax), %r12\n"                                                \
	"	movq 104(%rax), %r13\n"                                               \
	"	movq 112(%rax), %r14\n"                                               \
	"	movq 120(%rax), %r15\n"                                               \
	"	movq 0(%rax), %rax\n"                                                 \
	"	" insn "\n"                                                           \
	"	addq $8, %rsp\n"                                                      \
	"	popq %rax\n"                                                          \
	"	lldtw %ax\n"                                                          \
	"	popq %r15\n"                                                          \
	"	popq %r14\n"                                                          \
	"	popq %r13\n"                                                          \
	"	popq %r12\n"                                                          \
	"	popq %rbp\n"                                                          \
	"	popq %rbx\n"                                                          \
	"	movq $-1, %rax\n"                                                     \
	"	retq\n"
	VMX_ENTER("vmx_vmlaunch", "vmlaunch")
	VMX_ENTER("vmx_vmresume", "vmresume")

	/* la sortie de l'invité arrive ici (VMCS_HOST_RIP), sur la pile de vmx_vmlaunch / vmx_vmresume */
	".globl vmx_resume_rip\n"
	"vmx_resume_rip:\n"
	"	pushq %rax\n"
	"	movq 8(%rsp), %rax\n"
	"	movq %rcx, 8(%rax)\n"
	"	movq %rdx, 16(%rax)\n"
	"	movq %rbx, 24(%rax)\n"
	"	movq %rbp, 40(%rax)\n"
	"	movq %rsi, 48(%rax)\n"
	"	movq %rdi, 56(%rax)\n"
	"	movq %r8, 64(%rax)\n"
	"	movq %r9, 72(%rax)\n"
	"	movq %r10, 80(%rax)\n"
	"	movq %r11, 88(%rax)\n"
	"	movq %r12, 96(%rax)\n"
	"	movq %r13, 104(%rax)\n"
	"	movq %r14, 112(%rax)\n"
	"	movq %r15, 120(%rax)\n"
	"	popq %rbx\n"
	"	movq %rbx, 0(%rax)\n"
	"	addq $8, %rsp\n"
	"	popq %rax\n"
	"	lldtw %ax\n"
	"	popq %r15\n"
	"	popq %r14\n"
	"	popq %r13\n"
	"	popq %r12\n"
	"	popq %rbp\n"
	"	popq %rbx\n"
	"	xorq %rax, %rax\n"
	"	retq\n"

	".globl vmx_insn_failvalid\n"
	"vmx_insn_failvalid:\n"
	"	leaq .Lvmx_validstr(%rip), %rdi\n"
	"	call kpanic\n"
	".globl vmx_insn_failinvalid\n"
	"vmx_insn_failinvalid:\n"
	"	leaq .Lvmx_invalidstr(%rip), %rdi\n"
	"	call kpanic\n"
	".section .rodata\n"
	".Lvmx_validstr: .string \"nvmm : VMX fail valid\\n\"\n"
	".Lvmx_invalidstr: .string \"nvmm : VMX fail invalid\\n\"\n"
	".text\n");
