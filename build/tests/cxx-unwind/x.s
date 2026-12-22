	.section .rdata,"dr"
	.globl "??_7type_info@@6B@"
"??_7type_info@@6B@":
	.quad 0
	.section .fh4,"drw"
	.globl fh4_room
fh4_room:
	.zero 16384
	.text
	.globl run_jump
	.def run_jump; .scl 2; .type 32; .endef
.seh_proc run_jump
run_jump:
	pushq %rbx
	.seh_pushreg %rbx
	subq $32, %rsp
	.seh_stackalloc 32
	.seh_endprologue
	movq %rcx, %rbx
	leaq jb(%rip), %rcx
	movq %rsp, %rdx
	callq _setjmpex
	testl %eax, %eax
	jne 1f
	movq %rbx, %rcx
	callq hop
	movl $1000, %ecx
	callq note
	jmp 2f
1:	movl $8, %ecx
	callq note
2:	nop
	addq $32, %rsp
	popq %rbx
	retq
.seh_endproc
