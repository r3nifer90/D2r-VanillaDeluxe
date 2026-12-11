.intel_syntax noprefix
.text
# Entry registers: eax skill, ecx missile. Other skills use the 0.3.13 path.
.global arrows, encode_timer, decode_visual, decode_event
arrows:
    # Gate both spells before the shared burst table. Keep the existing
    # table slots so every network missile keeps its original index.
    cmp eax, 47
    jne glacial_spike
    cmp ecx, 62
    je multishot
    jmp old_rules
glacial_spike:
    cmp eax, 55
    jne exploding_arrow
    cmp ecx, 96
    je multishot
    jmp old_rules
exploding_arrow:
    cmp eax, 16
    jne ice
    cmp ecx, 41
    je multishot
    jmp old_rules
ice:
    cmp eax, 21
    jne old_rules
    cmp ecx, 28
    jne old_rules
multishot:
    cmp DWORD PTR [rbp-32], 459
    je check_item_stat
    jmp reject_pair

# The original encoder treats indices 0..19 as consecutive.
# Slot 20 already has its own mapping. Slot 21 is Lightning.
encode_timer:
    cmp r15d, 22
    jne old_encode
    mov r15d, 858
    jmp queue_timer
decode_visual:
    cmp eax, 858
    jne old_visual
    mov eax, 22
    jmp visual_index
decode_event:
    cmp eax, 858
    jne old_event
    mov eax, 22
    jmp event_index
