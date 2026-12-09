.intel_syntax noprefix
.text
.global root,create,remember,restore_do,restore_hit,claim,echo,reset
root:
 lea rcx,[rbp-0x40]
 mov rdx,r13
 call root_scope
 mov eax,[rbp-4]
 mov [rsp+0x30],eax
 jmp root_done
create:
 lea rcx,[rbp+0x1d8]
 mov rdx,[rbp+0x278]
 call missile_scope
 mov rcx,rsi
 mov rdx,r13
 jmp create_done
remember:
 mov [rax+0x10],r8
 mov edx,[rsi+20]
 mov [rax+28],edx
 mov dl,1
 jmp remembered
restore_do:
 movsd xmm6,[rdx+16]
 mov eax,[rdx+28]
 mov [rbp-0x50+20],eax
 jmp do_done
restore_hit:
 movsd xmm6,[rdx+16]
 mov eax,[rdx+28]
 mov [rbp-0x60+20],eax
 jmp hit_done
claim:
 mov eax,[r14+20]
 xor r14d,r14d
 test eax,eax
 jz finished
 movzx r11d,ax
 lea r10,[rip+tickets]
 lock cmpxchg [r10+r11*4],r14d
 sete r14b
finished:
 ret
echo:
 mov DWORD PTR [r8+20],0
 jmp remember_origin
reset:
 inc DWORD PTR [rip+generation]
 lea rcx,[rip+cache_lock]
 ret
.global untracked_scope
untracked_scope:
 mov DWORD PTR [rdx+20],0
 jmp QWORD PTR [rip+tls_set_value]
