struct OutputArea
	cached_offset dq ?
	definition dq ?		; pointer to ValueDefinition
ends

struct AreaHeader
	flags dd ?			; AREA_#
	base_address_length dd ?
	uninitialized_length dd ?
ends

AREA_VIRTUAL = 1
AREA_VARIABLE = 2
AREA_SHIFT_TRACKING_DISABLED = 4

create_output_area:
; in:
;  rsi - base address in format of VALTYPE_NUMERIC value
;  ecx = length of base address value
; out:
;  rbx - AreaHeader
;  rdx - ValueDefinition
	mov	rax,[current_output_area_entry]
	test	rax,rax
	jz	create_first_output_area
	push	rcx
	lea	rcx,[rax+sizeof.OutputArea*2]
	cmp	rcx,[output_areas_list_end]
	jbe	get_next_output_entry
	mov	rax,[output_areas_list]
	sub	rcx,rax
	sub	[current_output_area_entry],rax
	sub	[initial_output_area_entry],rax
	sub	[output_areas_list_end],rax
	call	grow_stack
	mov	[output_areas_list],rax
	add	[current_output_area_entry],rax
	add	[initial_output_area_entry],rax
	add	rax,rcx
	mov	rdi,rax
	mov	rax,[output_areas_list_end]
	mov	[output_areas_list_end],rdi
	sub	rcx,rax
	sub	rdi,rcx
	shr	ecx,2
	xor	eax,eax
	rep	stosd
	mov	rax,[current_output_area_entry]
    get_next_output_entry:
	add	rax,sizeof.OutputArea
	cmp	[initial_output_area_entry],0
	je	another_initial_output_area
	mov	rdi,[rax-sizeof.OutputArea+OutputArea.definition]
	mov	ecx,[rdi+ValueDefinition.value_length]
	mov	rdi,[rdi+ValueDefinition.value]
	mov	ebx,[rdi+AreaHeader.uninitialized_length]
	sub	rcx,sizeof.AreaHeader
	mov	r10d,[rdi+AreaHeader.base_address_length]
	sub	rcx,r10
	jz	prior_uninitialized_length_ok
	and	dword [prior_uninitialized_length],0
	and	dword [prior_uninitialized_length+4],0
    prior_uninitialized_length_ok:
	add	dword [prior_uninitialized_length],ebx
	adc	dword [prior_uninitialized_length+4],0
	xor	edx,edx
	add	ecx,ebx
	adc	edx,0
	add	ecx,dword [rax-sizeof.OutputArea+OutputArea.cached_offset]
	adc	edx,dword [rax-sizeof.OutputArea+OutputArea.cached_offset+4]
	mov	dword [rax+OutputArea.cached_offset],ecx
	mov	dword [rax+OutputArea.cached_offset+4],edx
	pop	rcx
	jmp	new_output_entry_ready
    another_initial_output_area:
	pop	rcx
	jmp	create_initial_output_area
    create_first_output_area:
	mov	rax,[output_areas_list]
    create_initial_output_area:
	mov	[initial_output_area_entry],rax
	and	dword [rax+OutputArea.cached_offset],0
	and	dword [rax+OutputArea.cached_offset+4],0
	and	dword [prior_uninitialized_length],0
	and	dword [prior_uninitialized_length+4],0
    new_output_entry_ready:
	mov	[current_output_area_entry],rax
	lea	rbx,[rax+OutputArea.definition]
	call	create_area
	retn

create_area:
; in:
;  rbx - where pointer to ValueDefinition should be stored, may already hold a previously used one (should contain null otherwise)
;  rsi - base address in format of VALTYPE_NUMERIC value
;  ecx = length of base address value
; out:
;  rbx - AreaHeader
;  rdx - ValueDefinition
	mov	[address_length],ecx
	mov	rdx,[rbx]
	test	rdx,rdx
	jz	current_area_definition_unusable
	cmp	[rdx+ValueDefinition.reference_count],1
	je	area_definition_ready
	dec	[rdx+ValueDefinition.reference_count]
    current_area_definition_unusable:
	lea	rcx,[retired_definition]
      retrieve_retired_detached_value:
	mov	rdx,[rcx]
	test	rdx,rdx
	jz	create_area_definition
	cmp	[rdx+ValueDefinition.reference_count],0
	jne	retired_detached_value_immutable
	xor	r11d,r11d
	mov	rax,[rdx+ValueDefinition.previous]
	mov	[rdx+ValueDefinition.previous],r11
	mov	[rcx],rax
	jmp	adopt_area_definition
      retired_detached_value_immutable:
	lea	rcx,[rdx+ValueDefinition.previous]
	jmp	retrieve_retired_detached_value
    create_area_definition:
	mov	ecx,sizeof.ValueDefinition
	call	create_tree_element
	mov	rcx,[value_definition_chain]
	mov	[value_definition_chain],rax
	mov	[rax+ValueDefinition.interlink],rcx
	mov	rdx,rax
    adopt_area_definition:
	mov	[rbx],rdx
	or	[rdx+ValueDefinition.flags],VAL_DETACHED
	inc	[rdx+ValueDefinition.reference_count]
    area_definition_ready:
	mov	ecx,[address_length]
	add	rcx,sizeof.AreaHeader
	mov	eax,[rdx+ValueDefinition.block_length]
	test	rax,rax
	jz	allocate_area_block
	cmp	rcx,rax
	jbe	initialize_area_block
	push	rcx rdx
	xor	r11d,r11d
	mov	rax,[rdx+ValueDefinition.value]
	mov	[rdx+ValueDefinition.value],r11
	call	mfree
	pop	rdx rcx
    allocate_area_block:
	push	rdx
	call	malloc_growable
	pop	rdx
	mov	[rdx+ValueDefinition.value],rax
	mov	[rdx+ValueDefinition.block_length],ecx
    initialize_area_block:
	mov	rbx,[rdx+ValueDefinition.value]
	lea	rdi,[rbx+sizeof.AreaHeader]
	mov	ecx,[address_length]
	mov	[rbx+AreaHeader.base_address_length],ecx
	rep	movsb
	mov	[rbx+AreaHeader.uninitialized_length],ecx
	mov	[rbx+AreaHeader.flags],ecx
	sub	rdi,rbx
	mov	[rdx+ValueDefinition.value_length],edi
	mov	[rdx+ValueDefinition.type],VALTYPE_AREA
	mov	ecx,[current_pass]
	mov	[rdx+ValueDefinition.pass],ecx
	retn

initialize_output:
; in: ecx = number of bytes that should be added to output
; out: rdi - output buffer to be filled with data
; preserves: rsi
	mov	rdx,[current_area]
	mov	rbx,[rdx+ValueDefinition.value]
	add	ecx,[rbx+AreaHeader.uninitialized_length]
	jc	output_out_of_memory
	mov	eax,[rdx+ValueDefinition.value_length]
	lea	rdi,[rbx+rax]
	add	ecx,eax
	jc	output_out_of_memory
	mov	[rdx+ValueDefinition.value_length],ecx
	cmp	ecx,[rdx+ValueDefinition.block_length]
	jbe	area_reserve_sufficient
	mov	rax,[rdx+ValueDefinition.value]
	sub	rdi,rax
	push	rdx
	push	rcx
	bsr	edx,ecx
	xchg	rcx,rdx
	dec	cl
	shr	edx,cl
	inc	rdx
	shl	edx,cl
	pop	rcx
	cmp	rdx,rcx
	jbe	output_out_of_memory
	xchg	rcx,rdx
	call	realloc
	pop	rdx
	mov	rbx,rax
	add	rdi,rax
	mov	[rdx+ValueDefinition.value],rbx
	mov	[rdx+ValueDefinition.block_length],ecx
    area_reserve_sufficient:
	mov	ecx,[rbx+AreaHeader.uninitialized_length]
	jrcxz	output_buffer_ready
	xor	eax,eax
	rep	stosb
	mov	[rbx+AreaHeader.uninitialized_length],eax
    output_buffer_ready:
	retn
    output_out_of_memory:
	jmp	out_of_memory

uninitialized_output:
; in: ecx = number of uninitialized bytes to be added to output
; preserves: rbx, rcx, rsi, rdi
	mov	rdx,[current_area]
	mov	rax,[rdx+ValueDefinition.value]
	add	[rax+AreaHeader.uninitialized_length],ecx
	jc	area_overflow
	mov	edx,[rdx+ValueDefinition.value_length]
	sub	edx,sizeof.AreaHeader
	sub	edx,[rax+AreaHeader.base_address_length]
	add	edx,[rax+AreaHeader.uninitialized_length]
	jc	area_overflow
	retn
    area_overflow:
	lea	rdx,[_area_overflow]
	call	register_error
	mov	rdx,[current_area]
	or	ecx,-1
	mov	rax,[rdx+ValueDefinition.value]
	mov	r10d,[rdx+ValueDefinition.value_length]
	sub	rcx,r10
	add	rcx,sizeof.AreaHeader
	mov	r10d,[rax+AreaHeader.base_address_length]
	add	rcx,r10
	mov	[rax+AreaHeader.uninitialized_length],ecx
	retn

trim_output:
; preserves: rcx, rsi
	xor	eax,eax
	mov	dword [prior_uninitialized_length],eax
	mov	dword [prior_uninitialized_length+4],eax
	mov	rdi,[current_output_area_entry]
    trim_current_output_area:
	mov	rdx,[rdi+OutputArea.definition]
	mov	rax,[rdx+ValueDefinition.value]
	and	[rax+AreaHeader.uninitialized_length],0
	mov	ebx,[rdx+ValueDefinition.value_length]
	sub	rbx,sizeof.AreaHeader
	mov	r10d,[rax+AreaHeader.base_address_length]
	sub	rbx,r10
	jnz	output_trimmed
	cmp	rdi,[initial_output_area_entry]
	je	output_trimmed
	sub	rdi,sizeof.OutputArea
	jmp	trim_current_output_area
    output_trimmed:
	mov	[current_output_area_entry],rdi
	retn

load_from_area:
; in:
;  [value_length] = length of data to load
;  rdi - buffer for loaded data
;  rdx - ValueDefinition with VALTYPE_AREA
;  [data_area_symbol] - SymbolTree_Leaf linked to the same ValueDefinition with update_value_link (required only for predicted loads, can be null)
;  [data_offset] = offset within the area
; out:
;  cf set when data could not be loaded
;  when cf = 0, buffer filled with loaded data
; preserves: rsi
	mov	rax,[rdx+ValueDefinition.value]
	mov	ecx,[rdx+ValueDefinition.pass]
	cmp	ecx,[current_pass]
	je	area_ok
	test	[rax+AreaHeader.flags],AREA_VARIABLE
	jnz	source_area_inaccessible
      area_ok:
	mov	ebx,[data_offset]
	add	ebx,[rax+AreaHeader.base_address_length]
	jc	area_offset_unavailable
	add	ebx,sizeof.AreaHeader
	jc	area_offset_unavailable
	mov	ecx,[rdx+ValueDefinition.value_length]
	sub	ecx,ebx
	jb	load_out_of_initialized_data
	call	prepare_load_length
	jc	area_offset_unavailable
	xchg	rsi,rbx
	add	rsi,rax
	rep	movsb
	mov	rsi,rbx
	cmp	[value_length],0
	je	load_ok
	mov	ecx,[rax+AreaHeader.uninitialized_length]
	jmp	load_uninitialized_data
      load_out_of_initialized_data:
	add	ecx,[rax+AreaHeader.uninitialized_length]
	jc	load_uninitialized_data
	xor	ecx,ecx
      load_uninitialized_data:
	call	prepare_load_length
	jc	area_offset_unavailable
	xor	al,al
	rep	stosb
	cmp	[value_length],0
	je	load_ok
	xor	r11d,r11d
	mov	rbx,[data_area_symbol]
	mov	[data_area_symbol],r11
	test	rbx,rbx
	jz	area_offset_unavailable
	mov	rdx,[rbx+SymbolTree_Leaf.retired_definition]
	test	rdx,rdx
	jz	area_with_no_history
	mov	ecx,[current_pass]
	sub	ecx,[rdx+ValueDefinition.pass]
	cmp	ecx,1
	ja	area_with_no_history
	or	[rbx+SymbolTree_Leaf.flags],SYM_LINK_PREDICTED
	mov	rax,[rdx+ValueDefinition.value]
	jmp	load_from_area
    prepare_load_length:
	cmp	ecx,[value_length]
	jbe	value_length_ok
	mov	ecx,[value_length]
      value_length_ok:
	add	[data_offset],ecx
	jc	load_length_ready
	sub	[value_length],ecx
      load_length_ready:
	retn
    source_area_inaccessible:
	lea	rdx,[_invalid_area]
	jmp	load_failed
    area_with_no_history:
	or	[next_pass_needed],1
    area_offset_unavailable:
	lea	rdx,[_address_out_of_range]
    load_failed:
	call	register_error
	stc
	retn
    load_ok:
	clc
	retn

prepare_area_to_write:
; in:
;  [data_area] - ValueDefinition with VALTYPE_AREA
;  [data_offset] = offset within the area
;  [value_length] = length of data to be written
; out:
;  cf set when writing specified length is not possible
;  when cf = 0:
;   rdi - buffer for specified number of bytes directly within the area
; preserves: rsi
	mov	rdx,[data_area]
	mov	rax,[rdx+ValueDefinition.value]
	or	[rax+AreaHeader.flags],AREA_VARIABLE
	mov	ebx,[data_offset]
	xor	ecx,ecx
	add	ebx,[rax+AreaHeader.base_address_length]
	adc	ecx,0
	add	ebx,sizeof.AreaHeader
	adc	ecx,0
	add	ebx,[value_length]
	adc	ecx,0
	jnz	write_outside_initialized_area
	cmp	ebx,[rdx+ValueDefinition.value_length]
	ja	write_outside_initialized_area
	lea	rdi,[rax+rbx]
	mov	ecx,[value_length]
	sub	rdi,rcx
	retn
    area_to_write_not_accessible:
	stc
	retn
    write_outside_initialized_area:
	sub	ebx,[rdx+ValueDefinition.value_length]
	sbb	ecx,0
	jnz	write_outside_boundaries
	sub	[rax+AreaHeader.uninitialized_length],ebx
	jnc	extend_area
	add	[rax+AreaHeader.uninitialized_length],ebx
    write_outside_boundaries:
	push	rdx
	lea	rdx,[_address_out_of_range]
	call	register_error
	pop	rdx
	test	rcx,rcx
	jnz	area_to_write_not_accessible
	test	[rax+AreaHeader.flags],AREA_VIRTUAL
	jz	area_to_write_not_accessible
	test	[rdx+ValueDefinition.flags],VAL_IN_USE
	jnz	area_to_write_not_accessible
	and	[rax+AreaHeader.uninitialized_length],0
    extend_virtual_area:
	call	expand_value
	jmp	prepare_area_to_write
    extend_area:
	test	[rax+AreaHeader.flags],AREA_VIRTUAL
	jnz	extend_virtual_area
	call	expand_value
	call	update_output_offsets
	jmp	prepare_area_to_write

find_output_area:
; in:
;  [file_offset] = offset within the output
; out:
;  cf set when not found an area that would contain a byte at specified offset
;  when cf = 0:
;   rbx - OutputArea
;   [file_offset] = offset relative to the beginning of the found area (upper 32 bits are zero)
	mov	rsi,[initial_output_area_entry]
	mov	rdi,[current_output_area_entry]
	add	rdi,sizeof.OutputArea
    search_areas:
	mov	rbx,rdi
	sub	rbx,rsi
	jz	output_area_not_found
	test	ebx,1 shl bsf sizeof.OutputArea
	jz	bisect_areas_list
	sub	rbx,sizeof.OutputArea
    bisect_areas_list:
	shr	ebx,1
	add	rbx,rsi
	mov	eax,dword [file_offset]
	mov	edx,dword [file_offset+4]
	sub	eax,dword [rbx+OutputArea.cached_offset]
	sbb	edx,dword [rbx+OutputArea.cached_offset+4]
	jc	search_earlier_areas
	jnz	search_later_areas
	mov	rdx,[rbx+OutputArea.definition]
	mov	ecx,[rdx+ValueDefinition.value_length]
	mov	rdx,[rdx+ValueDefinition.value]
	sub	rcx,sizeof.AreaHeader
	mov	r10d,[rdx+AreaHeader.base_address_length]
	sub	rcx,r10
	add	ecx,[rdx+AreaHeader.uninitialized_length]
	cmp	rax,rcx
	jae	search_later_areas
    output_area_found:
	mov	dword [file_offset],eax
	and	dword [file_offset+4],0
       ; clc
	retn
    output_area_not_found:
	stc
	retn
    search_later_areas:
	lea	rsi,[rbx+sizeof.OutputArea]
	jmp	search_areas
    search_earlier_areas:
	mov	rdi,rbx
	jmp	search_areas

read_from_output:
; in:
;  rdi - buffer for read data
;  [value_length] = length of data to read
;  [file_offset] = offset within the output
; out:
;  [value_length] = number of bytes that were not in the existing output and could not be read
	push	rdi
	call	find_output_area
	pop	rdi
	jc	output_reading_done
    read_output_areas:
	cmp	[value_length],0
	je	output_reading_done
	mov	rdx,[rbx+OutputArea.definition]
	mov	ecx,[rdx+ValueDefinition.value_length]
	mov	rax,rcx
	mov	rdx,[rdx+ValueDefinition.value]
	sub	rcx,sizeof.AreaHeader
	mov	r10d,[rdx+AreaHeader.base_address_length]
	sub	rcx,r10
	sub	dword [file_offset],ecx
	jnc	initialized_load_done
	lea	rsi,[rdx+rax]
	mov	ecx,dword [file_offset]
	neg	ecx
	sub	rsi,rcx

	cmp	ecx,[value_length]
	jbe	initialized_load_length_ok
	mov	ecx,[value_length]
      initialized_load_length_ok:
	sub	[value_length],ecx
	rep	movsb
	mov	dword [file_offset],ecx
      initialized_load_done:
	mov	ecx,[rdx+AreaHeader.uninitialized_length]
	sub	dword [file_offset],ecx
	jnc	uninitialized_load_done
	mov	ecx,dword [file_offset]
	neg	ecx
	cmp	ecx,[value_length]
	jbe	uninitialized_load_length_ok
	mov	ecx,[value_length]
      uninitialized_load_length_ok:
	sub	[value_length],ecx
	xor	al,al
	rep	stosb
	mov	dword [file_offset],ecx
      uninitialized_load_done:
	cmp	rbx,[current_output_area_entry]
	je	output_reading_done
	add	rbx,sizeof.OutputArea
	jmp	read_output_areas
    output_reading_done:
	retn

rewrite_output:
; in:
;  rsi - data to write
;  [value_length] = length of data to write
;  [file_offset] = offset within the output
; out:
;  [value_length] = number of bytes that were not in the existing output and could not be rewritten
	push	rsi
	call	find_output_area
	pop	rsi
	jc	output_rewriting_done
    rewrite_output_areas:
	cmp	[value_length],0
	je	output_rewriting_done
	mov	rdx,[rbx+OutputArea.definition]
	mov	ecx,[rdx+ValueDefinition.value_length]
	mov	rdx,[rdx+ValueDefinition.value]
	sub	rcx,sizeof.AreaHeader
	mov	r10d,[rdx+AreaHeader.base_address_length]
	sub	rcx,r10
	mov	edi,[rdx+AreaHeader.uninitialized_length]
	add	rcx,rdi
	sub	dword [file_offset],ecx
	jnc	rewrite_next_area
	mov	eax,[value_length]
	xor	ecx,ecx
	add	eax,edi
	adc	ecx,ecx
	add	eax,dword [file_offset]
	adc	ecx,0
	jz	rewrite_initialized_data
	cmp	rax,rdi
	jbe	rewrite_uninitialized_data
	mov	rax,rdi
      rewrite_uninitialized_data:
	test	rax,rax
	jz	rewrite_initialized_data
	push	rbx
	sub	[rdx+AreaHeader.uninitialized_length],eax
	mov	rdx,[rbx+OutputArea.definition]
	mov	rbx,rax
	call	expand_value
	call	update_output_offsets
	pop	rbx
      rewrite_initialized_data:
	mov	rdx,[rbx+OutputArea.definition]
	mov	ecx,[rdx+ValueDefinition.value_length]
	mov	rdi,[rdx+ValueDefinition.value]
	or	[rdi+AreaHeader.flags],AREA_VARIABLE
	mov	r10d,[rdi+AreaHeader.uninitialized_length]
	add	rdi,r10
	add	rdi,rcx
	mov	ecx,dword [file_offset]
	neg	ecx
	sub	rdi,rcx

	cmp	ecx,[value_length]
	jbe	rewrite_length_ok
	mov	ecx,[value_length]
      rewrite_length_ok:
	sub	[value_length],ecx
	rep	movsb
	mov	dword [file_offset],ecx
      rewrite_next_area:
	cmp	rbx,[current_output_area_entry]
	je	output_rewriting_done
	add	rbx,sizeof.OutputArea
	jmp	rewrite_output_areas
    output_rewriting_done:
	retn

update_output_offsets:
; in:
;  rdx - ValueDefinition of output area that had some of uninitialized data made initialized
; preserves: rsi
	mov	rax,[current_output_area_entry]
	cmp	rdx,[rax+OutputArea.definition]
	je	output_offsets_ok
	and	dword [prior_uninitialized_length],0
	and	dword [prior_uninitialized_length+4],0
    recount_prior_uninitialized_length:
	cmp	rax,[initial_output_area_entry]
	je	output_offsets_ok
	sub	rax,sizeof.OutputArea
	mov	rdi,[rax+OutputArea.definition]
	mov	rbx,[rdi+ValueDefinition.value]
	mov	ecx,[rbx+AreaHeader.uninitialized_length]
	add	dword [prior_uninitialized_length],ecx
	adc	dword [prior_uninitialized_length+4],0
	cmp	rdx,rdi
	je	output_offsets_ok
	mov	ecx,[rdi+ValueDefinition.value_length]
	sub	rcx,sizeof.AreaHeader
	mov	r10d,[rbx+AreaHeader.base_address_length]
	sub	rcx,r10
	jz	recount_prior_uninitialized_length
    output_offsets_ok:
	retn

get_current_address_value:
; out:
;  rsi - address in format of VALTYPE_NUMERIC value
;  ecx = length of address value
; note: the returned value is placed in assembly workspace
	mov	rax,[current_area]
	mov	rsi,[rax+ValueDefinition.value]
	mov	ebx,[rax+ValueDefinition.value_length]
	lea	rdx,[assembly_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	mov	ecx,[rsi+AreaHeader.base_address_length]
	add	rcx,4
	call	reserve_workspace
	mov	ecx,[rsi+AreaHeader.base_address_length]
	sub	rbx,rcx
	sub	rbx,sizeof.AreaHeader
	mov	r10d,[rsi+AreaHeader.uninitialized_length]
	add	rbx,r10
       ; jc	 internal_error
	add	rsi,sizeof.AreaHeader
	xor	eax,eax
	stosd
	lodsd
	mov	rcx,rax
	xor	edx,edx
	jrcxz	offset_added_to_base_address
    add_offset_to_base_address:
	lodsb
	add	al,bl
	setc	dl
	stosb
	shr	ebx,8
	add	rbx,rdx
	loop	add_offset_to_base_address
    offset_added_to_base_address:
	mov	rdx,[assembly_workspace.memory_start]
	add	rdx,4
	mov	rax,rbx
	cmp	byte [rsi-1],80h
	cmc
	sbb	eax,0
	stosd
    optimize_base_address:
	movsx	eax,byte [rdi-2]
	cmp	ah,[rdi-1]
	jne	base_address_ready
	dec	rdi
	cmp	rdi,rdx
	jne	optimize_base_address
    base_address_ready:
	mov	rcx,rdi
	sub	rcx,rdx
	mov	[rdx-4],ecx
	mov	rcx,rsi
    measure_variable_terms:
	lodsq
	test	rax,rax
	jz	variable_terms_measured
	lodsd
	add	rsi,rax
	jmp	measure_variable_terms
    variable_terms_measured:
	xchg	rcx,rsi
	sub	rcx,rsi
	rep	movsb
	mov	rsi,[assembly_workspace.memory_start]
	mov	rcx,rdi
	sub	rcx,rsi
	retn

get_output_length:
; out:
;  edx:eax = length of current output (not counting uninitialized data)
; preserves: rsi
	mov	rbx,[current_output_area_entry]
	mov	eax,dword [rbx+OutputArea.cached_offset]
	mov	edx,dword [rbx+OutputArea.cached_offset+4]
	mov	rdi,[rbx+OutputArea.definition]
	mov	ecx,[rdi+ValueDefinition.value_length]
	mov	rdi,[rdi+ValueDefinition.value]
	sub	rcx,sizeof.AreaHeader
	mov	r10d,[rdi+AreaHeader.base_address_length]
	sub	rcx,r10
	jz	current_area_entirely_uninitialized
	add	eax,ecx
	adc	edx,0
	retn
    current_area_entirely_uninitialized:
	sub	eax,dword [prior_uninitialized_length]
	sbb	edx,dword [prior_uninitialized_length+4]
	retn

get_output_position:
; out:
;  edx:eax = current position in the output (including uninitialized data)
; preserves: rsi
	mov	rbx,[current_output_area_entry]
	mov	eax,dword [rbx+OutputArea.cached_offset]
	mov	edx,dword [rbx+OutputArea.cached_offset+4]
	mov	rdi,[rbx+OutputArea.definition]
	mov	ecx,[rdi+ValueDefinition.value_length]
	mov	rdi,[rdi+ValueDefinition.value]
	sub	rcx,sizeof.AreaHeader
	mov	r10d,[rdi+AreaHeader.base_address_length]
	sub	rcx,r10
	mov	r10d,[rdi+AreaHeader.uninitialized_length]
	add	rcx,r10
	add	eax,ecx
	adc	edx,0
	retn

create_output_path:
; in:
;  rbx - base path and name
;  rsi - file extension
;  ecx = length of the extension
; out:
;  rdx - output path (generated in temporary storage)
	push	rcx
	mov	rdi,rbx
	xor	al,al
	or	ecx,-1
	repne	scasb
	dec	rdi
	mov	rcx,rdi
    locate_extension:
	cmp	rdi,rbx
	je	copy_path_name
	dec	rdi
	mov	al,[rdi]
	cmp	al,'\'
	je	copy_path_name
	cmp	al,'/'
	je	copy_path_name
	cmp	al,'.'
	jne	locate_extension
	mov	rcx,rdi
    copy_path_name:
	sub	rcx,rbx
	push	rcx
	mov	rdi,[preprocessing_workspace.memory_start]
	inc	rcx
	lea	rdx,[preprocessing_workspace]
	call	reserve_workspace
	pop	rcx
	xchg	rsi,rbx
	rep	movsb
	mov	rsi,rbx
	pop	rcx
	mov	rbx,rcx
	add	rcx,2
	call	reserve_workspace
	mov	rcx,rbx
	jrcxz	extension_attached
	mov	al,'.'
	stosb
	rep	movsb
    extension_attached:
	xor	al,al
	stosb
	mov	rdx,[preprocessing_workspace.memory_start]
	retn

write_output_file:
; in:
;  rbx - source path
;  rdi - output path
; out:
;  cf set when write failed
; note:
;  when output path is null, source path is used with replaced or attached extension
	mov	[base_path],rdi
	xor	eax,eax
	mov	[output_failures],eax
	mov	dword [uninitialized_length],eax
	mov	dword [uninitialized_length+4],eax
	mov	rdx,rdi
	test	rdx,rdx
	jnz	create_output_file
	mov	[base_path],rbx
	mov	rsi,[output_extension]
	mov	ecx,[output_extension_length]
	call	create_output_path
    create_output_file:
	mov	al,[output_executable]
	call	create
	jc	output_write_failed
	mov	rsi,[initial_output_area_entry]
    write_area:
	mov	rdx,[rsi+OutputArea.definition]
	mov	rax,[rdx+ValueDefinition.value]
	mov	ecx,[rdx+ValueDefinition.value_length]
	mov	r10d,[rax+AreaHeader.base_address_length]
	sub	rcx,r10
	sub	rcx,sizeof.AreaHeader
	jz	write_next_area
	mov	eax,dword [uninitialized_length]
	or	eax,dword [uninitialized_length+4]
	jz	write_initialized_data
    write_uninitialized_data:
	mov	rdi,[assembly_workspace.memory_start]
	mov	ecx,1000h shr 2
	xor	eax,eax
	rep	stosd
	mov	ecx,1000h
	cmp	dword [uninitialized_length+4],0
	jne	portion_length_ok
	cmp	ecx,dword [uninitialized_length]
	jbe	portion_length_ok
	mov	ecx,dword [uninitialized_length]
    portion_length_ok:
	sub	dword [uninitialized_length],ecx
	sbb	dword [uninitialized_length+4],0
	mov	rdx,[assembly_workspace.memory_start]
	call	write
	jc	file_write_failed
	mov	eax,dword [uninitialized_length]
	or	eax,dword [uninitialized_length+4]
	jnz	write_uninitialized_data
    write_initialized_data:
	mov	rdx,[rsi+OutputArea.definition]
	mov	rax,[rdx+ValueDefinition.value]
	mov	ecx,[rdx+ValueDefinition.value_length]
	mov	edx,[rax+AreaHeader.base_address_length]
	add	rdx,sizeof.AreaHeader
	sub	rcx,rdx
	add	rdx,rax
	call	write
	jc	file_write_failed
    write_next_area:
	mov	rdx,[rsi+OutputArea.definition]
	mov	rax,[rdx+ValueDefinition.value]
	mov	eax,[rax+AreaHeader.uninitialized_length]
	add	dword [uninitialized_length],eax
	adc	dword [uninitialized_length+4],0
	cmp	rsi,[current_output_area_entry]
	je	close_output_file
	add	rsi,sizeof.OutputArea
	jmp	write_area
    close_output_file:
	call	close
	mov	rbx,[auxiliary_output_areas]
	lea	rdi,[write_auxiliary_output_area]
	call	iterate_through_map
	cmp	[output_failures],0
	jne	output_write_failed
	clc
	retn
    file_write_failed:
	call	close
    output_write_failed:
	stc
	retn

write_auxiliary_output_area:
; in:
;  rax = ValueDefinition, null for cached extension not used for auxiliary output
;  rsi - file extension
;  ecx = length of the extension
	test	rax,rax
	jz	auxiliary_output_processed
	mov	rbx,[base_path]
	test	rbx,rbx
	jz	auxiliary_output_processed
	push	rax
	call	create_output_path
	xor	al,al
	call	create
	pop	rdx
	jc	auxiliary_file_creation_failed
	mov	rax,[rdx+ValueDefinition.value]
	mov	ecx,[rdx+ValueDefinition.value_length]
	mov	edx,[rax+AreaHeader.base_address_length]
	add	rdx,sizeof.AreaHeader
	sub	rcx,rdx
	add	rdx,rax
	call	write
	jc	auxiliary_file_write_failed
	call	close
    auxiliary_output_processed:
	retn
    auxiliary_file_write_failed:
	call	close
    auxiliary_file_creation_failed:
	inc	[output_failures]
	retn
