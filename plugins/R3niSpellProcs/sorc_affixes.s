.intel_syntax noprefix
.text
.global gate, encode_clone, decode_visual, decode_event
# The normal validator still checks player, parent, aim, level and equipped stat.
gate:
    cmp eax, 49                 # Lightning
    jne charged
    cmp ecx, 98
    jne previous
    cmp DWORD PTR [rbp-32], 459
    je allow
    jmp deny
charged:
    cmp eax, 38                 # Charged Bolt
    jne previous
    cmp ecx, 56
    jne previous
    cmp DWORD PTR [rbp-32], 467
    je allow
    jmp deny
previous:
    jmp amazon_and_original
# The first twenty visual clones are contiguous. IDs 842..853 are other spells.
encode_clone:
    cmp r15d, 20
    jne old_clone
    mov r15d, 854
    jmp encoded
old_clone:
    add r15d, 822
    jmp encoded
decode_visual:
    cmp eax, 854
    jne old_visual
    mov eax, 20
    jmp decoded_visual
old_visual:
    sub eax, 822
    cmp eax, 20
    jb decoded_visual
    mov eax, -1
    jmp decoded_visual
decode_event:
    cmp eax, 854
    jne old_event
    mov eax, 20
    jmp decoded_event
old_event:
    sub eax, 822
    jmp decoded_event
.global remember_bolt, replay_bolt, queue_bolt_visual, draw_bolt
# Native server function 17 writes init type 1 and the loop ordinal to
# missileParams+0x70/+0x74. The event has one free byte after its stage.
remember_bolt:
    mov BYTE PTR [rcx+rax+0x2e], 0
    cmp r15d, 854
    jne queued
    mov dl, BYTE PTR [r12+0x74]
    mov BYTE PTR [rcx+rax+0x2f], dl
    jmp queued
replay_bolt:
    cmp DWORD PTR [rsi+0x18], 854
    jne server_args
    mov DWORD PTR [rbp+0x70],1
    movzx eax,BYTE PTR [rsi+0x2f]
    mov DWORD PTR [rbp+0x74],eax
    mov DWORD PTR [rbp],0x21
    mov eax,DWORD PTR [rsi+0x1c]
    add eax,DWORD PTR [rsi+0x24]
    mov DWORD PTR [rbp+0x2c],eax
    mov eax,DWORD PTR [rsi+0x20]
    add eax,DWORD PTR [rsi+0x28]
    mov DWORD PTR [rbp+0x30],eax
server_args:
    mov rcx,rdi
    mov rdx,rbp
    jmp create_server
queue_bolt_visual:
    mov eax,DWORD PTR [rsi+0x14]
    cmp DWORD PTR [rsi+0x18],854
    jne store_level
    movzx ecx,BYTE PTR [rsi+0x2f]
    shl ecx,24
    or eax,ecx
store_level:
    mov DWORD PTR [rbp+0xa8],eax
    jmp visual_payload
draw_bolt:
    cmp ebx,20
    jne client_args
    movzx ecx,BYTE PTR [rbp+0x23]
    mov BYTE PTR [rbp+0x23],0
    mov DWORD PTR [rbp+0x50],1
    mov DWORD PTR [rbp+0x54],ecx
client_args:
    lea rcx,[rbp-0x20]
    mov edx,esi
    jmp create_client
