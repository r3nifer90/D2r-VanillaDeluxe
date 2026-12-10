.intel_syntax noprefix
.text
.global install_routes, resurrect, warden
# Called inside the existing LoadPlugin frame, with RBX = plugin context.
install_routes:
    mov rcx, rbx
    mov edx, 0x4b65e5
    lea r8, [rip + expected]
    mov r9d, 16
    lea rax, [rip + resurrect]
    mov [rsp+32], rax
    mov qword ptr [rsp+40], 0
    call register_hook
    test al, al
    jnz enable_original
    mov rax, [rbx+8]
    mov rax, [rax+16]
    test rax, rax
    jz enable_original
    mov rcx, rbx
    lea rdx, [rip + unsupported]
    call rax
enable_original:
    xchg dil, byte ptr [rip + enabled_flag]
    jmp load_resume
unsupported: .asciz "Red Portal Origin Town: unsupported resurrection site; original portal features active."
expected:
    .byte 0x49,0x8b,0xcd,0xe8,0x53,0x4e,0xe9,0xff
    .byte 0x48,0x8b,0xc8,0xe8,0x1b,0x96,0xe3,0xff

# Authoritative resurrection handler. R14 = game, R13 = dead player.
# Replay the replaced room and level reads before consulting portal state.
resurrect:
    sub rsp, 64
    mov rcx, r13
    call [rip + unit_room]
    mov rcx, rax
    call [rip + room_level]
    mov [rsp+32], eax
    lea ecx, [rax-175]
    cmp ecx, 119
    ja native_town
    mov rcx, r13
    call unit_id
    cmp eax, -1
    je native_town
    mov [rsp+36], eax
    lea rcx, [rip + route_lock]
    call [rip + lock_shared]
    cmp r14, [rip + current_game]
    jne no_route
    mov rdx, [rip + current_epoch]
    test rdx, rdx
    jz no_route
    mov ecx, [rsp+36]
    lea r8, [rip + travellers]
    lea r9, [rip + travellers_end]
next_row:
    cmp [r8], r14
    jne advance
    cmp [r8+8], rdx
    jne advance
    cmp [r8+16], ecx
    jne advance
    mov eax, [rsp+32]
    mov r10d, [r8+24]
    cmp eax, r10d
    je check_town
    # A Warden room immediately follows its odd-numbered map.
    test r10b, 1
    jz no_route
    inc r10d
    cmp eax, r10d
    jne no_route
check_town:
    mov eax, [r8+20]
    cmp eax, 1
    je found
    cmp eax, 40
    je found
    cmp eax, 75
    je found
    cmp eax, 103
    je found
    cmp eax, 109
    je found
    jmp no_route
advance:
    add r8, 48
    cmp r8, r9
    jne next_row
no_route:
    lea rcx, [rip + route_lock]
    call [rip + unlock_shared]
native_town:
    mov eax, [rsp+32]
    mov r11, [rip + unit_room]
    add r11, 0x4b65f5-0x34b440
    add rsp, 64
    jmp r11
found:
    mov [rsp+40], eax
    lea rcx, [rip + route_lock]
    call [rip + unlock_shared]
    mov eax, [rsp+40]
    mov r11, [rip + unit_room]
    add r11, 0x4b6614-0x34b440
    add rsp, 64
    jmp r11

# EAX contains the origin act. Keep it intact for the native comparison.
warden:
    mov rcx, [rsp+0x90]
    cmp ecx, ebp
    je portal_resume
    cmp ebp, 175
    jb portal_mismatch
    cmp ebp, 293
    ja portal_mismatch
    test ebp, 1
    jz portal_mismatch
    lea r10d, [rbp+1]
    cmp ecx, r10d
    jne portal_mismatch
    jmp portal_resume
