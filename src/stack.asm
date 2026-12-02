; x64 stack probing for a CRT-independent entry point.
; Preserves RAX (allocation size) and RCX; touches each guard page.
PUBLIC __chkstk
.code
__chkstk PROC
    push rcx
    push rax
    lea rcx, [rsp+24]
    cmp rax, 1000h
    jb last_page
probe_page:
    sub rcx, 1000h
    test byte ptr [rcx], 0
    sub rax, 1000h
    cmp rax, 1000h
    jae probe_page
last_page:
    sub rcx, rax
    test byte ptr [rcx], 0
    pop rax
    pop rcx
    ret
__chkstk ENDP
END
