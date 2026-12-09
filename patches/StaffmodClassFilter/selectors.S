.intel_syntax noprefix

# Append a class-specific candidate after the ordinary skill range.
.section .class_tail,"ax"
mov eax,[rsp+0x48]
cmp eax,96
je paladin
cmp eax,126
je barbarian
cmp eax,36
je sorceress
cmp eax,66
jne done
mov eax,585
jmp append_if_lower
sorceress:
mov eax,586
append_if_lower:
cmp esi,eax
jge done
mov esi,eax
jmp append
barbarian:
cmp esi,174
jle warcry
cmp esi,175
je append
cmp esi,582
jg done
mov esi,582
jmp append
warcry:
mov esi,174
jmp append
paladin:
cmp esi,189
jg done
mov rcx,r12
mov edx,24
call 0x373890
test eax,eax
jz done
mov esi,189
append:
jmp 0x58b190
done:
jmp 0x58b349

# These three pieces lie within existing staffmod writes and outside Dual Daggers.
.macro short_jne target
.byte 0x75
.byte \target - . - 1
.endm
.section .legacy_entry,"ax"
cmp ebx,96
short_jne regular
mov rcx,r12
mov edx,51
call 0x373890
test eax,eax
short_jne shield
jmp scepter

.section .legacy_roll,"ax"
scepter:
cmp r15d,4
jne regular
mov rcx,r12
mov edx,24
call 0x373890
test eax,eax
jz regular
mov rcx,r12
call 0x36cc80
mov rcx,rax
mov edx,6
call 0x153b00
jmp rolled

.section .legacy_exit,"ax"
rolled:
cmp eax,5
jne 0x58b4a9
jmp shield_throw
shield:
cmp r15d,4
jne 0x58b583
shield_throw:
mov ebx,189
jmp 0x58b4b4
regular:
mov rcx,r12
call 0x36cc80
jmp 0x58b49c
