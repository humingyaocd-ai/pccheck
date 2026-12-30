.text
.code32
.global syscall3
syscall3:
    pushl %esi
    pushl %edi
    ljmp $0x33,$syscall64
return32:
    popl %edi
    popl %esi
    ret

.code64
syscall64:
    movl %esp,%esp
    movl 12(%rsp),%eax
    movl 16(%rsp),%edi
    movl 20(%rsp),%esi
    movl 24(%rsp),%edx
    cmpl $1,%eax
    je exit
    cmpl $3,%eax
    je read
    cmpl $4,%eax
    je write
    cmpl $5,%eax
    je open
    cmpl $6,%eax
    je close
    cmpl $19,%eax
    je seek
    cmpl $125,%eax
    je protect
    movl $-38,%eax
    jmp resume
exit:
    movl $60,%eax
    jmp invoke
read:
    xorl %eax,%eax
    jmp invoke
write:
    movl $1,%eax
    jmp invoke
open:
    movl $2,%eax
    jmp invoke
close:
    movl $3,%eax
    jmp invoke
seek:
    movl $8,%eax
    jmp invoke
protect:
    movl $10,%eax
invoke:
    syscall
resume:
    pushq $0x23
    leaq return32(%rip),%rcx
    pushq %rcx
    lretq
.section .note.GNU-stack,"",@progbits
