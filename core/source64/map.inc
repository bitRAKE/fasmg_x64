; this is a simple map used primarily for the source cache

struct Map
	hash_mask dd ?
	free_space_length dd ?
	linked_blocks dq ?
	free_space dq ?
ends

struct MapEntry
	name dq ?
	name_length dd ?
	padding dd ?
	value dq ?
	next_entry dq ?
ends

create_string_map:
; in: cl = number of hash bits
; out: rbx - new map
; preserves: rsi
	mov	ebx,4
	shl	ebx,cl
	lea	rcx,[sizeof.Map+rbx*8]
	call	malloc_fixed
	xchg	rbx,rax
	mov	rcx,rax
	dec	rax
	mov	[rbx+Map.hash_mask],eax
	lea	rdi,[rbx+sizeof.Map]
	xor	eax,eax
	rep	stosq
	mov	[rbx+Map.linked_blocks],rax
    allocate_map_block:
	; Keep both ends of a chain node in one 64-byte line. The block
	; link consumes one qword, leaving 127 entries at either heap parity.
	assert	sizeof.MapEntry = 32
	mov	ecx,1000h
	call	malloc_fixed
	mov	rdx,[rbx+Map.linked_blocks]
	mov	[rbx+Map.linked_blocks],rax
	mov	[rax],rdx
	lea	rdx,[rax+8+31]
	and	rdx,-32
	mov	[rbx+Map.free_space],rdx
	mov	[rbx+Map.free_space_length],127*sizeof.MapEntry
	retn

destroy_string_map:
; in: rbx - map
; preserves: rsi, rdi
	mov	rax,rbx
	mov	rbx,[rbx+Map.linked_blocks]
	call	mfree
    free_map_blocks:
	test	rbx,rbx
	jz	string_map_destroyed
	mov	rax,rbx
	mov	rbx,[rbx]
	call	mfree
	jmp	free_map_blocks
    string_map_destroyed:
	retn

get_from_map:
; in:
;  rbx - map
;  rsi - string
;  ecx = string length, zero for ASCIIZ string
; out:
;  rax = value
;  cf set when no entry found
; preserves: rbx, [rsi], rdi
; note: when entry is found, rsi is replaced with pointer to the same string in persistent storage
	call	get_bucket
	test	rax,rax
	jz	not_found_in_map
	call	find_map_entry
	jc	not_found_in_map
	mov	rax,[rax+MapEntry.value]
	retn
    get_bucket:
	call	hash_string
	and	edx,[rbx+Map.hash_mask]
	mov	rax,[rbx+sizeof.Map+rdx*8]
	retn
    find_map_entry:
	cmp	[rax+MapEntry.name_length],ecx
	jne	next_map_entry
	push	rdi
	mov	rdi,[rax+MapEntry.name]
	test	rdi,rdi
	jz	not_this_map_entry
	push	rcx rsi
	repe	cmpsb
	pop	rsi rcx
	jne	not_this_map_entry
	mov	rsi,rdi
	sub	rsi,rcx
	pop	rdi
	clc
	retn
    not_this_map_entry:
	pop	rdi
    next_map_entry:
	mov	rax,[rax+MapEntry.next_entry]
	test	rax,rax
	jnz	find_map_entry
    not_found_in_map:
	stc
	retn

put_into_map:
; in:
;  rbx - map
;  rsi - string
;  ecx = string length, zero for ASCIIZ string
;  rax = value
; preserves: rbx, [rsi], rdi
; note:
;  rsi is replaced with pointer to the same string in persistent storage,
;  an ASCIIZ string is a key with length including the terminating zero
;  and when it is put into persistent storage, final zero is copied as well
	push	rax
	call	get_bucket
	test	rax,rax
	jz	new_bucket
	call	find_map_entry
	jnc	put_value_into_map_entry
	mov	rax,[rbx+sizeof.Map+rdx*8]
    find_free_map_entry:
	cmp	[rax+MapEntry.name],0
	je	fill_map_entry
	mov	rdx,rax
	mov	rax,[rax+MapEntry.next_entry]
	test	rax,rax
	jnz	find_free_map_entry
	call	allocate_map_entry
	mov	[rdx+MapEntry.next_entry],rax
	jmp	new_map_entry
    new_bucket:
	call	allocate_map_entry
	mov	[rbx+sizeof.Map+rdx*8],rax
    new_map_entry:
	mov	[rax+MapEntry.next_entry],0
    fill_map_entry:
	mov	[rax+MapEntry.name_length],ecx
	push	rax
	call	store_string
	pop	rax
	mov	[rax+MapEntry.name],rsi
    put_value_into_map_entry:
	pop	[rax+MapEntry.value]
	retn
    allocate_map_entry:
	mov	rax,[rbx+Map.free_space]
	add	[rbx+Map.free_space],sizeof.MapEntry
	sub	[rbx+Map.free_space_length],sizeof.MapEntry
	jc	map_out_of_free_space
	retn
    map_out_of_free_space:
	push	rcx rdx
	call	allocate_map_block
	pop	rdx rcx
	jmp	allocate_map_entry

remove_from_map:
; in:
;  rbx - map
;  rsi - string
;  ecx = string length, zero for ASCIIZ string
; preserves: rbx, [rsi], rdi
	call	get_bucket
	test	rax,rax
	jz	not_found_in_map
	call	find_map_entry
	jc	not_found_in_map
	mov	qword [rax+MapEntry.name],0
	retn

iterate_through_map:
; in:
;  rbx - map
;  rdi - callback function
; callback:
;  rax = value
;  rsi - string
;  ecx = string length
;  rdx - MapEntry
	mov	ecx,[rbx+Map.hash_mask]
	inc	rcx
	add	rbx,sizeof.Map
    iterate_through_hash_table:
	mov	rdx,[rbx]
    iterate_through_bucket:
	test	rdx,rdx
	jz	end_of_bucket
	push	rbx rcx rdx rdi
	mov	rax,[rdx+MapEntry.value]
	mov	rsi,[rdx+MapEntry.name]
	mov	ecx,[rdx+MapEntry.name_length]
	call	rdi
	pop	rdi rdx rcx rbx
	mov	rdx,[rdx+MapEntry.next_entry]
	jmp	iterate_through_bucket
    end_of_bucket:
	add	rbx,8
	loop	iterate_through_hash_table
	retn

hash_string:
; in: rsi - string, ecx = string length, zero for ASCIIZ string
; out: ecx = string length, edx = 32-bit hash
; preserves: rbx, rsi, rdi
	mov	edx,FNV_OFFSET
	jrcxz	hash_asciiz
	xor	eax,eax
    hash_known_length:
	movzx	r10d,byte [rsi+rax]
	inc	rax
	xor	edx,r10d
	imul	edx,FNV_PRIME
	cmp	rax,rcx
	jb	hash_known_length
	retn
    hash_asciiz:
	movzx	eax,byte [rsi+rcx]
	inc	rcx
	xor	edx,eax
	imul	edx,FNV_PRIME
	test	al,al
	jnz	hash_asciiz
	retn
