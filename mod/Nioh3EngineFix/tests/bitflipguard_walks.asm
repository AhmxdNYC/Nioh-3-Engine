; bitflipguard_walks.asm - tree walks for bitflipguard_harness.cpp, instruction for instruction like the game's (3.00.02 addresses).
.code

; +4E516: std::map lower_bound. rcx = the head, edx = the key; returns the node (or the head).
WalkFind proc
    mov r9d, edx
    mov rdx, rcx
    mov r8, rdx
    mov rax, [rdx+8]
    cmp byte ptr [rax+19h], 0
    jne done
again:
    mov ecx, r9d
    cmp dword ptr [rax+20h], ecx
    jae left
    mov rax, [rax+10h]
    jmp check
left:
    mov rdx, rax
    mov rax, [rax]
check:
    cmp byte ptr [rax+19h], 0
    je again
done:
    mov rax, rdx
    ret
WalkFind endp

; +768B08: iterator --. rcx = the address of the iterator; returns rcx.
WalkPrev proc
    mov rax, [rcx]
    xor r9d, r9d
    mov rdx, [rax+10h]
    cmp byte ptr [rdx+19h], r9b
    je down
up:
    mov rdx, [rax+8]
    cmp byte ptr [rdx+19h], r9b
    jne store
    cmp rax, [rdx+10h]
    jne store
    mov [rcx], rdx
    mov rax, rdx
    jmp up
down:
    mov r8, [rdx]
    cmp byte ptr [r8+19h], r9b
    jne store
next:
    mov rax, [r8]
    mov rdx, r8
    mov r8, rax
    cmp byte ptr [rax+19h], r9b
    je next
store:
    mov [rcx], rdx
    mov rax, rcx
    ret
WalkPrev endp

; The same check through r12, which needs one more byte (SIB). rcx = a node; returns its left child, 0 when that is the head.
WalkLeftR12 proc frame
    push r12
    .pushreg r12
    .endprolog
    mov r12, [rcx]
    cmp byte ptr [r12+19h], 0
    mov rax, r12
    je ok
    xor eax, eax
ok:
    pop r12
    ret
WalkLeftR12 endp

; The other operand order: cmp r8, [mem]. rcx = a node; returns its parent.
WalkParentRm proc
    xor r10d, r10d
    mov r11, [rcx+8]
    cmp r10b, byte ptr [r11+19h]
    mov rax, r11
    ret
WalkParentRm endp

; No node of the tree is left in a register: nothing can be proven. rcx = the address of a link.
WalkNoAnchor proc frame
    push rbx
    .pushreg rbx
    push rbp
    .pushreg rbp
    push rsi
    .pushreg rsi
    push rdi
    .pushreg rdi
    push r12
    .pushreg r12
    push r13
    .pushreg r13
    push r14
    .pushreg r14
    push r15
    .pushreg r15
    .endprolog
    mov rax, [rcx]
    xor ecx, ecx
    xor edx, edx
    xor r8d, r8d
    xor r9d, r9d
    xor r10d, r10d
    xor r11d, r11d
    xor ebx, ebx
    xor ebp, ebp
    xor esi, esi
    xor edi, edi
    xor r12d, r12d
    xor r13d, r13d
    xor r14d, r14d
    xor r15d, r15d
    cmp byte ptr [rax+19h], 0
    pop r15
    pop r14
    pop r13
    pop r12
    pop rdi
    pop rsi
    pop rbp
    pop rbx
    ret
WalkNoAnchor endp

; Compared with 1, not with 0: not the end check. rcx = a node.
CompareOne proc
    mov rax, [rcx]
    mov dl, 1
    cmp byte ptr [rax+19h], dl
    ret
CompareOne endp

; Other reads and a write through the left link. rcx = a node.
ReadOther proc
    mov rax, [rcx]
    movzx eax, byte ptr [rax+19h]
    ret
ReadOther endp
ReadKey proc
    mov rax, [rcx]
    cmp dword ptr [rax+20h], 0
    ret
ReadKey endp
WriteNil proc
    mov rax, [rcx]
    mov byte ptr [rax+19h], 0
    ret
WriteNil endp
end
