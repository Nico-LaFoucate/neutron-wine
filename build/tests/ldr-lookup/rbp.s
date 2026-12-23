	.text
	.globl use_rbp
	.def use_rbp; .scl 2; .type 32; .endef
.seh_proc use_rbp
use_rbp:
	pushq %rbp
	.seh_pushreg %rbp
	subq $32, %rsp
	.seh_stackalloc 32
	.seh_endprologue
	movq %r8, %rbp
	movq %r8, (%rsp)	/* a real function has live values here */
	movq %r8, 8(%rsp)
	movq %r8, 16(%rsp)
	movq %r8, 24(%rsp)
	decl %ecx
	callq frame_reg
	nop
	addq $32, %rsp
	popq %rbp
	retq
.seh_endproc
	.globl use_bad
	.def use_bad; .scl 2; .type 32; .endef
.seh_proc use_bad
use_bad:
	pushq %rbp
	.seh_pushreg %rbp
	subq $32, %rsp
	.seh_stackalloc 32
	leaq 32(%rsp), %rbp
	.seh_setframe %rbp, 32
	.seh_endprologue
	movabsq $0x30098E6B0, %rbp
	xorl %eax, %eax
	movl (%rax), %eax
	addq $32, %rsp
	popq %rbp
	retq
.seh_endproc
