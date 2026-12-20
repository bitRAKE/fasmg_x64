; Private AMD64 calling convention
; RBP points to the character translation table. RSI and RDI normally
; walk packed token streams. Save full registers on the stack, including
; when preserving a caller's counter or intermediate arithmetic result.
; R8-R11, vector registers 0-5 and K1-K2 are volatile. R12-R15 are reserved
; for the host. All state is private to one thread. Use plain loads
; and stores for exchanges. Memory XCHG implicitly locks the bus or
; cache line even without a LOCK prefix.
; Addresses and dispatch entries occupy eight bytes. Individual byte
; lengths, token offsets and numeric limbs generally occupy four.

struct Workspace
	memory_start dq ?
	memory_end dq ?
    if defined VERIFY_MEMORY
	reserved_end dq ?		; furthest address covered by any request
    end if
ends

struct SourceContext
	number_of_entries dd ?
      ; entries SourceEntry[]
ends

struct SourceEntry
	type db ?			; SOURCE_#
	flags db ?			; SRCF_#
	saved_result db ?
	reserved db ?
	name dq ?
	name_length dd ?
	text dq ?
	offset dd ?
	line_number dd ?
	number_of_attached_lines dd ?
	line_offset dd ?
	local_namespace dq ?
ends

struct RecognitionContext
	base_namespace dq ?		; SymbolTree_Root
	base_label dq ?		; SymbolTree_Foliage
ends

struct LineEmbedding
	previous_pointer dq ?
	previous_end dq ?
	recognition_context dq ?
	definition dq ?
	whitespace dq ?
ends

struct LineExcerpt
	data_start dq ?
	data_end dq ?
	recognition_context dq ?
	leftover_context dq ?
ends

SOURCE_FILE = 0
SOURCE_MEMORY = 1
SOURCE_MACRO = 2
SOURCE_CALM = 3

SRCF_PREPROCESSED = 1
SRCF_ALM_STATEMENT = 2

PMODE_RETAIN_COMMENTS = 1
PMODE_ISOLATE_LINES = 2

AMODE_SKIP = 1
AMODE_DEFINITION = 2
AMODE_POSTPONED = 4
AMODE_CALM_DEFINITION = 8

TRACE_ERROR_STACK = 1
TRACE_DISPLAY = 2

assembly_init:
; in:
;  al = any combination of TRACE_# flags

	mov	[trace_mode],al

	xor	eax,eax
	lea	rdi,[variables]
	mov	ecx,(variables_end - variables) shr 2
	rep	stosd
    if (variables_end - variables) and 11b
	mov	cl,(variables_end - variables) and 11b
	rep	stosb
    end if
	lea	rdi,[characters]
      prepare_characters:
	stosb
	inc	al
	jnz	prepare_characters
	lea	rsi,[characters+'a']
	lea	rdi,[characters+'A']
	mov	ecx,'z'+1-'a'
	rep	movsb
	lea	rdi,[characters]
	lea	rsi,[control_characters]
	mov	cl,control_characters.count
      mark_control_characters:
	lodsb
	mov	byte [rdi+rax],20h
	loop	mark_control_characters
	lea	rsi,[syntactical_characters]
	mov	cl,syntactical_characters.count
      mark_syntactical_characters:
	lodsb
	mov	byte [rdi+rax],0
	loop	mark_syntactical_characters

	lea	rsi,[include_variable]
	xor	ecx,ecx
	call	get_environment_variable
	mov	rcx,rax
	call	malloc_fixed
	mov	[include_paths],rax
	mov	rdi,rax
	call	get_environment_variable

	mov	cl,10
	call	create_string_map
	mov	[file_source_cache],rbx

	mov	cl,12
	call	create_string_map
	mov	[memory_source_cache],rbx

	mov	cl,10
	call	create_string_map
	mov	[file_data_cache],rbx

	mov	cl,7
	call	create_string_map
	mov	[auxiliary_output_areas],rbx

	; The host may supply an initial zero-filled symbol arena. Ordinary
	; chained allocations take over automatically when it fills up.
	call	initialize_tree_arena
	mov	ecx,sizeof.SymbolTree_Root + sizeof.SymbolTree_Node
	call	create_tree_element
	mov	[root_namespace],rax

	call	create_parameter_namespace
	mov	[root_parameter_namespace],rax

	mov	ecx,4*sizeof.SymbolTree_Leaf
	call	create_tree_element
	mov	[rax+SymbolTree_Leaf.class],SYMCLASS_INSTRUCTION
	mov	[rax+SymbolTree_Leaf.flags],SYM_VARIABLE
	mov	[interceptor_symbol],rax
	add	rax,sizeof.SymbolTree_Leaf
	mov	[rax+SymbolTree_Leaf.class],SYMCLASS_STRUCTURE
	mov	[rax+SymbolTree_Leaf.flags],SYM_VARIABLE
	mov	[label_interceptor_symbol],rax
	add	rax,sizeof.SymbolTree_Leaf
	mov	[rax+SymbolTree_Leaf.class],SYMCLASS_INSTRUCTION
	mov	[rax+SymbolTree_Leaf.flags],SYM_VARIABLE
	mov	[other_interceptor_symbol],rax
	add	rax,sizeof.SymbolTree_Leaf
	mov	[void_symbol],rax

	mov	ecx,400
	call	malloc_growable
	mov	[tree_stack_base],rax
	add	rax,rcx
	mov	[tree_stack_end],rax

	mov	ecx,4000
	call	malloc_growable
	mov	[source_context],rax
	mov	[source_context_maximum_length],ecx

	mov	ecx,1000
	call	malloc_growable
	mov	[line_embeddings],rax
	mov	[line_embeddings_maximum_length],ecx

	mov	ecx,1000
	call	malloc_growable
	mov	[display_buffer],rax
	mov	[display_buffer_length],ecx

	mov	ecx,1000
	call	malloc_growable
	mov	[macro_buffer],rax
	mov	[macro_buffer_length],ecx

	mov	ecx,32*6*sizeof.ExpressionTerm
	call	malloc_fixed
	mov	[temporary_terms],rax
	mov	[free_temporary_terms],rax

	mov	ecx,4*sizeof.FloatData
	call	malloc_fixed
	mov	[temporary_floats],rax

	lea	rdx,[output_areas]
	call	initialize_workspace
	xor	eax,eax
	mov	[number_of_line_embeddings],eax
	mov	[virtual_area],rax

	mov	ecx,1000
	call	malloc_growable
	mov	[directives_stack_base],rax
	add	rax,rcx
	mov	[directives_stack_end],rax

	mov	ecx,1000
	call	malloc_growable
	mov	[counters_stack_base],rax
	add	rax,rcx
	mov	[counters_stack_end],rax

	mov	ecx,400
	call	malloc_growable
	mov	[operator_stack_base],rax
	add	rax,rcx
	mov	[operator_stack_end],rax

	mov	ecx,400
	call	malloc_growable
	mov	[condition_stack_base],rax
	add	rax,rcx
	mov	[condition_stack_end],rax

	mov	ecx,400
	call	malloc_growable
	mov	[assembly_stack_base],rax
	add	rax,rcx
	mov	[assembly_stack_end],rax

	lea	rdx,[preprocessing_workspace]
	call	initialize_workspace

	lea	rdx,[assembly_workspace]
	call	initialize_workspace

	lea	rdx,[identifier_workspace]
	call	initialize_workspace

	lea	rdx,[auxiliary_workspace]
	call	initialize_workspace

	lea	rdx,[value_workspace]
	call	initialize_workspace

	lea	rdx,[expression_workspace]
	call	initialize_workspace

	lea	rdx,[calculation_workspace]
	call	initialize_workspace

	lea	rdx,[calm_code_buffer]
	call	initialize_workspace

	lea	rdx,[calm_literals_buffer]
	call	initialize_workspace

	lea	rdx,[calm_auxiliary_buffer]
	call	initialize_workspace

	mov	ecx,256*8
	call	malloc_fixed
	mov	[operator_table],rax
	mov	rdi,rax
	mov	ecx,256
	xor	eax,eax
	rep	stosq
	lea	rsi,[separating_operators]
    register_operators:
	lodsb
	test	al,al
	jz	operators_registered
	movzx	ebx,al
	shl	ebx,3
	add	rbx,[operator_table]
	mov	ecx,sizeof.ValueDefinition
	call	create_tree_element
	mov	rdx,rax
	mov	rax,[rbx]
	mov	[rbx],rdx
	mov	[rdx+ValueDefinition.previous],rax
	inc	[rdx+ValueDefinition.reference_count]
	lodsb
	mov	[rdx+ValueDefinition.type],al
	lodsb
	mov	[rdx+ValueDefinition.flags],al
	lodsb
	mov	[rdx+ValueDefinition.attribute],al
	lodsq
	mov	[rdx+ValueDefinition.value],rax
	jmp	register_operators
    operators_registered:

	xor	eax,eax
	mov	[name_volatile],al
	mov	[name_token],rax
	mov	[name_kind],NAME_CASEINSENSITIVE
	or	[symbol_required],1
	or	[symbol_expected],1
	mov	rax,[root_namespace]
	mov	[current_context.base_namespace],rax
	lea	rsi,[symbols]
    register_internal_symbols:
	lodsb
	test	al,al
	jnz	prepare_internal_symbol
	lodsb
	test	al,al
	jz	internal_symbols_registered
	and	[current_context.base_namespace],0
    prepare_internal_symbol:
	movzx	ecx,al

	xor	ebx,ebx
	mov	edx,FNV_OFFSET
    hash_internal_symbol:
	movzx	eax,byte [rsi+rbx]
	xor	dl,[rbp+rax]
	imul	edx,FNV_PRIME
	inc	rbx
	cmp	rbx,rcx
	jb	hash_internal_symbol

	mov	rbx,[current_context.base_namespace]
	test	rbx,rbx
	jz	register_internal_namespace
	mov	al,[rsi+rcx]
	mov	[symbol_class],al
	push	rsi
	call	scan_namespace
	pop	rsi
	add	rsi,rcx
	mov	ecx,sizeof.ValueDefinition
	call	create_tree_element
	mov	rdx,rax
	mov	rax,[rbx+SymbolTree_Leaf.definition]
	mov	[rbx+SymbolTree_Leaf.definition],rdx
	mov	[rdx+ValueDefinition.previous],rax
	inc	[rdx+ValueDefinition.reference_count]
	lodsb
	lodsb
	mov	[rdx+ValueDefinition.type],al
	lodsb
	mov	[rdx+ValueDefinition.flags],al
	lodsb
	mov	[rdx+ValueDefinition.attribute],al
	lodsq
	mov	[rdx+ValueDefinition.value],rax
	jmp	register_internal_symbols
    register_internal_namespace:
	mov	[symbol_class],SYMCLASS_EXPRESSION
	mov	rbx,[root_namespace]
	push	rsi
	call	scan_namespace
	pop	rsi
	add	rsi,rcx
	mov	ecx,sizeof.ValueDefinition
	call	create_tree_element
	mov	[rbx+SymbolTree_Leaf.definition],rax
	inc	[rax+ValueDefinition.reference_count]
	mov	[rax+ValueDefinition.type],VALTYPE_RESERVED
	mov	[rax+ValueDefinition.flags],VAL_INTERNAL
	call	get_symbol_namespace
	mov	[current_context.base_namespace],rbx
	jmp	register_internal_symbols
    internal_symbols_registered:

	retn

assembly_shutdown:

	call	discard_errors

	mov	rbx,[auxiliary_output_areas]
	test	rbx,rbx
	jz	auxiliary_output_areas_released
	call	destroy_string_map
    auxiliary_output_areas_released:

	mov	rbx,[value_definition_chain]
    release_values_from_chain:
	test	rbx,rbx
	jz	values_released
	cmp	[rbx+ValueDefinition.block_length],0
	je	release_next_value
	mov	rax,[rbx+ValueDefinition.value]
	call	mfree
    release_next_value:
	mov	rbx,[rbx+ValueDefinition.interlink]
	jmp	release_values_from_chain
    values_released:

	mov	rax,[include_paths]
	call	mfree

	mov	rbx,[file_source_cache]
	test	rbx,rbx
	jz	file_source_cache_released
	lea	rdi,[mfree]
	call	iterate_through_map
	mov	rbx,[file_source_cache]
	call	destroy_string_map
    file_source_cache_released:

	mov	rbx,[file_data_cache]
	test	rbx,rbx
	jz	file_data_cache_released
	lea	rdi,[release_file_data]
	call	iterate_through_map
	mov	rbx,[file_data_cache]
	call	destroy_string_map
    file_data_cache_released:

	mov	rbx,[memory_source_cache]
	test	rbx,rbx
	jz	memory_source_cache_released
	lea	rdi,[mfree]
	call	iterate_through_map
	mov	rbx,[memory_source_cache]
	call	destroy_string_map
    memory_source_cache_released:

	mov	rax,[tree_stack_base]
	call	mfree
	mov	rax,[source_context]
	call	mfree
	mov	rax,[line_embeddings]
	call	mfree
	mov	rax,[output_areas.memory_start]
	call	release_span
	mov	rax,[directives_stack_base]
	call	mfree
	mov	rax,[counters_stack_base]
	call	mfree
	mov	rax,[operator_stack_base]
	call	mfree
	mov	rax,[condition_stack_base]
	call	mfree
	mov	rax,[assembly_stack_base]
	call	mfree

	mov	rax,[preprocessing_workspace.memory_start]
	call	release_span
	mov	rax,[assembly_workspace.memory_start]
	call	release_span
	mov	rax,[identifier_workspace.memory_start]
	call	release_span
	mov	rax,[value_workspace.memory_start]
	call	release_span
	mov	rax,[expression_workspace.memory_start]
	call	release_span
	mov	rax,[calculation_workspace.memory_start]
	call	release_span
	mov	rax,[auxiliary_workspace.memory_start]
	call	release_span
	mov	rax,[calm_code_buffer.memory_start]
	call	release_span
	mov	rax,[calm_literals_buffer.memory_start]
	call	release_span
	mov	rax,[calm_auxiliary_buffer.memory_start]
	call	release_span

	mov	rax,[display_buffer]
	call	mfree
	mov	rax,[macro_buffer]
	call	mfree
	mov	rax,[temporary_terms]
	call	mfree
	mov	rax,[temporary_floats]
	call	mfree
	mov	rax,[operator_table]
	call	mfree

	mov	rax,[tree_blocks]
	call	release_chained_blocks
	call	release_tree_arena

	mov	rax,[storage_blocks]
	call	release_chained_blocks

	retn

    release_chained_blocks:
	test	rax,rax
	jz	blocks_released
	mov	rbx,[rax]
	call	mfree
	mov	rax,rbx
	jmp	release_chained_blocks
      blocks_released:
	retn

    release_file_data:
	test	rax,rax
	jz	file_data_released
	mov	rbx,[rax+FileData.cache]
	call	mfree
      release_file_cache:
	mov	rax,rbx
	test	rax,rax
	jz	file_data_released
	mov	rbx,[rbx+FileCache.next]
	call	mfree
	jmp	release_file_cache
      file_data_released:
	retn

    release_auxiliary_output:
	test	rax,rax
	jz	auxiliary_output_released
	dec	[rax+ValueDefinition.reference_count]
	xor	eax,eax
	mov	[rdx+MapEntry.value],rax
      auxiliary_output_released:
	retn

assembly_pass:
; in:
;  rsi - ASCIIZ string containing source text
;  rdx - path to source file
; out:
;  cf clear if another pass is needed
; note:
;  if both string and file sources are present, they are assembled as combined text
	mov	[source_file],rdx
	inc	[current_pass]
	call	discard_errors
	mov	rax,[directives_stack_base]
	mov	[directives_stack],rax
	mov	rax,[root_namespace]
	mov	[current_context.base_namespace],rax
	mov	rdx,[counters_stack_base]
	mov	[current_counter],rdx
	xor	eax,eax
	mov	[rdx],al
	mov	[preprocessing_mode],al
	mov	[next_pass_needed],al
	mov	[assembly_mode],al
	mov	[use_raw_values],al
	mov	[shift_tracking],al
	mov	[current_area],rax
	mov	[current_output_area_entry],rax
	mov	[initial_output_area_entry],rax
	mov	[predicted_shift],eax
	mov	[display_data_length],eax
	mov	[macro_end_position],rax
	mov	[proxy_number],eax
	mov	[output_extension],rax
	mov	[output_extension_length],eax
	mov	[output_executable],al
	mov	rbx,[source_context]
	mov	[rbx+SourceContext.number_of_entries],eax
	add	rbx,sizeof.SourceContext
	mov	rdi,rbx
	mov	ecx,sizeof.SourceEntry shr 2
	assert	sizeof.SourceEntry and 11b = 0
	rep	stosd
	mov	[line_start],rax
	mov	[line_end],rax
	test	rsi,rsi
	jz	read_main_source_file
	cmp	byte [rsi],0
	je	read_main_source_file
	push	rbx
	call	use_source
	pop	rbx
	mov	[rbx+SourceEntry.type],SOURCE_MEMORY
	jmp	fill_main_source_entry
      read_main_source_file:
	mov	rsi,[source_file]
	test	rsi,rsi
	jz	no_source_to_assemble
	cmp	byte [rsi],0
	je	no_source_to_assemble
	push	rbx
	call	read_source
	pop	rbx
	test	rax,rax
	jz	main_source_file_not_found
	mov	[rbx+SourceEntry.type],SOURCE_FILE
      fill_main_source_entry:
	mov	[rbx+SourceEntry.name],rsi
	mov	[rbx+SourceEntry.text],rax
	mov	rax,[root_parameter_namespace]
	and	[rax+SymbolTree_Root.parameters],0
	mov	[local_parameter_namespace],rax
	mov	[rbx+SourceEntry.local_namespace],rax
	mov	rbx,[source_context]
	inc	[rbx+SourceContext.number_of_entries]
	lea	rsi,[zero_value]
	mov	ecx,4+8
	call	create_output_area
	mov	[current_area],rdx
	inc	[rdx+ValueDefinition.reference_count]
	mov	rbx,[auxiliary_output_areas]
	lea	rdi,[release_auxiliary_output]
	call	iterate_through_map
assembly_line:
	xor	eax,eax
	mov	[value_position],rax
	mov	[current_component],al
	call	clear_line_embeddings
    get_line:
	xor	eax,eax
	mov	[symbol_class],SYMCLASS_PARAMETER
	mov	[symbol_expected],al
	mov	[symbol_required],al
	mov	[name_volatile],al
	mov	[preprocessed_context],rax
	mov	[alm_statement],al
	mov	rbx,[source_context]
	mov	ecx,[rbx+SourceContext.number_of_entries]
	dec	rcx
	imul	ecx,sizeof.SourceEntry
	lea	rbx,[rbx+sizeof.SourceContext+rcx]
	mov	r11d,[rbx+SourceEntry.number_of_attached_lines]
	mov	[rbx+SourceEntry.number_of_attached_lines],eax
	mov	eax,r11d
	inc	rax
	add	[rbx+SourceEntry.line_number],eax
	cmp	[rbx+SourceEntry.type],SOURCE_CALM
	je	calm_virtual_machine
	and	[calm_preprocessed_source],0
	mov	rax,[rbx+SourceEntry.local_namespace]
	mov	[parameter_namespace],rax
	xor	edx,edx
	test	[rax+SymbolTree_Root.flags],NAMESPACE_UNATTACHED
	jnz	no_local_namespace
	mov	rdx,rax
	mov	rcx,[rax+SymbolTree_Root.current_label]
	test	rcx,rcx
	jnz	local_namespace_ok
    no_local_namespace:
	mov	rax,[current_context.base_namespace]
	mov	rcx,[rax+SymbolTree_Root.current_label]
    local_namespace_ok:
	mov	[local_namespace],rdx
	mov	[current_context.base_label],rcx
	cmp	[rbx+SourceEntry.type],SOURCE_MACRO
	je	get_line_from_macro
	and	[name_token],0
	mov	rsi,[rbx+SourceEntry.text]
	mov	eax,[rbx+SourceEntry.offset]
	add	rsi,rax
	mov	[rbx+SourceEntry.line_offset],eax
	cmp	byte [rsi],0
	je	source_ended
	mov	rdi,[preprocessing_workspace.memory_start]
    preprocess_line_from_file:
	mov	ecx,1+sizeof.RecognitionContext+8
	lea	rdx,[preprocessing_workspace]
	call	reserve_workspace
	lodsb
	cmp	al,1Ah
	je	convert_name_symbol
	cmp	al,22h
	je	convert_quoted_string
	cmp	al,27h
	je	convert_quoted_string
	test	al,al
	jz	file_ended
	cmp	al,0Ah
	je	line_ended
	cmp	al,';'
	jne	preprocess_syntactical_character
	xor	edx,edx
	test	[preprocessing_mode],PMODE_RETAIN_COMMENTS
	jz	skip_comment
    preprocess_syntactical_character:
	stosb
	cmp	al,'`'
	je	convert_parameter
	cmp	al,'\'
	jne	preprocess_line_from_file
	test	[preprocessing_mode],PMODE_ISOLATE_LINES
	jnz	preprocess_line_from_file
	mov	rdx,rsi
    detect_line_concatenation:
	mov	al,[rdx]
	inc	rdx
	cmp	al,0Ah
	je	concatenate_line
	cmp	al,';'
	je	concatenation_comment
	cmp	al,20h
	jne	preprocess_line_from_file
	jmp	detect_line_concatenation
    concatenate_line:
	mov	byte [rdi-1],20h
	inc	rsi
	inc	[rbx+SourceEntry.number_of_attached_lines]
	jmp	preprocess_line_from_file
    concatenation_comment:
	test	[preprocessing_mode],PMODE_RETAIN_COMMENTS
	jnz	preprocess_line_from_file
	mov	byte [rdi-1],20h
	mov	rsi,rdx
	inc	[rbx+SourceEntry.number_of_attached_lines]
    skip_comment:
	lodsb
	test	al,al
	jz	file_ended
	cmp	al,0Ah
	je	comment_ended
	cmp	al,22h
	je	skip_quoted_string
	cmp	al,27h
	je	skip_quoted_string
	cmp	al,1Ah
	jne	skip_comment
	lodsd
	lea	rsi,[rsi+rax+16]
	jmp	skip_comment
    comment_ended:
	test	rdx,rdx
	jnz	preprocess_line_from_file
	jmp	line_ended
    skip_quoted_string:
	lodsd
	add	rsi,rax
	jmp	skip_comment
    convert_quoted_string:
	stosb
	mov	rax,rsi
	stosq
	lodsd
	add	rsi,rax
	jmp	preprocess_line_from_file
    convert_name_symbol:
	mov	ecx,[rsi]
	lea	rax,[rsi+4+rcx+16]
	push	rax rbx
	mov	rax,[rax-8]
	test	rax,rax
	jz	name_symbol_not_cached
	mov	rsi,rax
      name_symbol_not_cached:
	call	preprocess_symbol
    name_symbol_converted:
	pop	rbx rsi
	jmp	preprocess_line_from_file
    convert_parameter:
	cmp	byte [rsi],1Ah
	jne	preprocess_line_from_file
	lodsb
	mov	ecx,[rsi]
	lea	rax,[rsi+4+rcx+16]
	push	rax rbx
	mov	rax,[rax-8]
	test	rax,rax
	jz	parameter_to_convert_not_cached
	mov	rsi,rax
      parameter_to_convert_not_cached:
	call	preprocess_symbol
	jc	name_symbol_converted
	call	convert_parameter_to_string
	jmp	name_symbol_converted
    file_ended:
	dec	rsi
    line_ended:
	sub	rsi,[rbx+SourceEntry.text]
	mov	[rbx+SourceEntry.offset],esi
	jmp	line_preprocessed
    source_ended:
	mov	rbx,[source_context]
	dec	[rbx+SourceContext.number_of_entries]
	jnz	get_line
	cmp	[rbx+sizeof.SourceContext+SourceEntry.type],SOURCE_MEMORY
	jne	no_more_lines
	mov	rsi,[source_file]
	test	rsi,rsi
	jz	no_more_lines
	cmp	byte [rsi],0
	je	no_more_lines
	lea	rdi,[rbx+sizeof.SourceContext]
	mov	ecx,sizeof.SourceEntry shr 2
	assert	sizeof.SourceEntry and 11b = 0
	xor	eax,eax
	rep	stosd
	call	read_source
	test	rax,rax
	jz	main_source_file_not_found
	mov	rbx,[source_context]
	inc	[rbx+SourceContext.number_of_entries]
	add	rbx,sizeof.SourceContext
	mov	[rbx+SourceEntry.type],SOURCE_FILE
	mov	[rbx+SourceEntry.name],rsi
	mov	[rbx+SourceEntry.text],rax
	mov	rax,[parameter_namespace]
	mov	[rbx+SourceEntry.local_namespace],rax
	jmp	get_line
    no_more_lines:
	jmp	pass_done
    get_line_from_macro:
	mov	rdx,[rbx+SourceEntry.text]
	mov	rsi,[rdx+ValueDefinition.value]
	mov	ecx,[rdx+ValueDefinition.value_length]
	mov	eax,[rbx+SourceEntry.offset]
	test	[rbx+SourceEntry.flags],SRCF_PREPROCESSED
	jnz	use_preprocessed_line
	add	rcx,rsi
	mov	[source_end],rcx
	add	rsi,rax
	cmp	rsi,[source_end]
	je	macro_ended
	mov	[rbx+SourceEntry.line_offset],eax
	mov	rdi,[preprocessing_workspace.memory_start]
    preprocess_line_from_macro:
	cmp	rsi,[source_end]
	je	macro_line_ended
	mov	ecx,1+sizeof.RecognitionContext+8
	lea	rdx,[preprocessing_workspace]
	call	reserve_workspace
	lodsb
	cmp	al,1Ah
	je	reproduce_name_symbol
	test	al,al
	jz	macro_line_ended
	stosb
	cmp	al,22h
	je	reproduce_quoted_string
	cmp	al,27h
	je	reproduce_quoted_string
	cmp	al,30h
	je	reproduce_internal_token
	cmp	al,40h
	je	reproduce_context_token
	cmp	al,'`'
	je	conversion_operator_in_macro
	jmp	preprocess_line_from_macro
    reproduce_quoted_string:
	movsq
	jmp	preprocess_line_from_macro
    reproduce_internal_token:
	mov	ecx,[rsi]
	add	rcx,4
	lea	rdx,[preprocessing_workspace]
	call	reserve_workspace
	lodsd
	stosd
	mov	rcx,rax
	rep	movsb
	jmp	preprocess_line_from_macro
    reproduce_context_token:
	mov	[preprocessed_context],rsi
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	rep	movsd
	cmp	rsi,[source_end]
	je	macro_line_ended
	cmp	byte [rsi],40h
	jne	preprocess_line_from_macro
	inc	rsi
	sub	rdi,sizeof.RecognitionContext
	jmp	reproduce_context_token
    reproduce_name_symbol:
	mov	[name_token],rsi
	lodsq
	push	rsi rbx
	mov	rsi,rax
	call	preprocess_symbol
    name_symbol_reproduced:
	pop	rbx rsi
	jmp	preprocess_line_from_macro
    conversion_operator_in_macro:
	cmp	rsi,[source_end]
	je	macro_ended
	cmp	byte [rsi],1Ah
	jne	preprocess_line_from_macro
	inc	rsi
	mov	[name_token],rsi
	lodsq
	push	rsi rbx
	mov	rsi,rax
	call	preprocess_symbol
	jc	name_symbol_reproduced
	call	convert_parameter_to_string
	jmp	name_symbol_reproduced
    convert_parameter_to_string:
	call	convert_symbolic_value_to_string
	mov	rbx,[memory_source_cache]
	xor	eax,eax
	call	put_into_map
	mov	rdi,[symbol_value_start]
	dec	rdi
	mov	al,22h
	stosb
	mov	rax,rsi
	stosq
	retn
    macro_ended:
	mov	rdx,[rbx+SourceEntry.text]
	and	[rdx+ValueDefinition.flags],not VAL_IN_USE
	dec	[rdx+ValueDefinition.reference_count]
	mov	rbx,[source_context]
	dec	[rbx+SourceContext.number_of_entries]
	jnz	get_line
	jmp	pass_done
    use_preprocessed_line:
	test	rax,rax
	jnz	macro_ended
	dec	rax
	mov	[rbx+SourceEntry.offset],eax
	add	rcx,rsi
	mov	[line_start],rsi
	mov	[line_end],rcx
	jmp	got_line
    macro_line_ended:
	mov	rdx,[rbx+SourceEntry.text]
	sub	rsi,[rdx+ValueDefinition.value]
	mov	[rbx+SourceEntry.offset],esi
    line_preprocessed:
	mov	[line_end],rdi
	mov	rsi,[preprocessing_workspace.memory_start]
	mov	[line_start],rsi
    got_line:
	and	[line_context],0
assemble_instruction:
	mov	rbx,[interceptor_symbol]
	call	get_available_value
	jc	no_interceptor
	test	[rdx+ValueDefinition.flags],VAL_UNCONDITIONAL
	jz	weak_interceptor
	jmp	execute_instruction
      no_interceptor:
	xor	edx,edx
      weak_interceptor:
	mov	[interceptor],rdx
	xor	eax,eax
	mov	[label_interceptor],rax
	test	[assembly_mode],AMODE_CALM_DEFINITION
	jnz	assemble_alm_instruction
	mov	[symbol_definition],al
	mov	[instruction_branch],rax
	mov	dl,SYMCLASS_INSTRUCTION
	call	identify_symbol
	jc	empty_line
	mov	[label_branch],rdx
	mov	al,[symbol_independent]
	mov	[label_independent],al
	test	rbx,rbx
	jz	unrecognized_instruction
	cmp	[rbx+SymbolTree_Leaf.class],SYMCLASS_INSTRUCTION
	jne	labeled_instruction
	cmp	[symbol_independent],-1
	je	unrecognized_instruction
	call	get_available_value
	jc	unrecognized_instruction
	test	[rdx+ValueDefinition.flags],VAL_UNCONDITIONAL
	jnz	execute_instruction
	cmp	[interceptor],0
	jne	unrecognized_instruction
	test	[assembly_mode],AMODE_SKIP or AMODE_DEFINITION
	jnz	unrecognized_instruction
    execute_instruction:
	mov	al,[rdx+ValueDefinition.type]
	cmp	al,VALTYPE_CALM
	je	launch_calm
	cmp	al,VALTYPE_NATIVE_COMMAND
	je	execute_native_instruction
	cmp	al,VALTYPE_SYMBOLIC
	je	use_macro
	cmp	al,VALTYPE_RESERVED
	jne	unrecognized_instruction
	lea	rdx,[_symbolic_self_reference]
	call	register_error
    unrecognized_instruction:
	test	[assembly_mode],AMODE_SKIP
	jnz	assembly_line
	test	[assembly_mode],AMODE_DEFINITION
	jnz	add_line_to_macro
	cmp	[interceptor],0
	jne	execute_interceptor
	cmp	[label_interceptor],0
	jne	execute_label_interceptor
	mov	rbx,[other_interceptor_symbol]
	call	get_available_value
	jnc	execute_other_interceptor
	lea	rdx,[_illegal_instruction]
	call	register_error
	mov	rbx,[label_branch]
	test	rbx,rbx
	jz	assembly_line
	mov	[symbol_class],SYMCLASS_INSTRUCTION
	or	[symbol_required],1
	or	[symbol_expected],1
	call	scan_symbol_branch
	xor	edx,edx
	call	mark_symbol_as_used
	mov	rbx,[instruction_branch]
	test	rbx,rbx
	jz	assembly_line
	mov	[symbol_class],SYMCLASS_STRUCTURE
	or	[symbol_required],1
	or	[symbol_expected],1
	call	scan_symbol_branch
	xor	edx,edx
	call	mark_symbol_as_used
	jmp	assembly_line
    labeled_instruction:
	mov	[label_leaf],rbx
	mov	[label_instruction_start],rsi
	mov	rbx,[label_interceptor_symbol]
	call	get_available_value
	jc	no_label_interceptor
	test	[rdx+ValueDefinition.flags],VAL_UNCONDITIONAL
	jnz	execute_labeled_instruction
	mov	[label_interceptor],rdx
	mov	rax,[embedded_context]
	mov	[label_instruction_context],rax
	jmp	identify_structure_instruction
    no_label_interceptor:
	call	move_to_next_symbol
	jc	unrecognized_instruction	; orphan label
	cmp	al,':'
	je	define_label
	cmp	al,'='
	je	define_numeric_symbol
    identify_structure_instruction:
	mov	dl,SYMCLASS_STRUCTURE
	call	identify_symbol
	mov	[instruction_branch],rdx
	test	rbx,rbx
	jz	unrecognized_instruction
	cmp	[rbx+SymbolTree_Leaf.class],SYMCLASS_STRUCTURE
	jne	unrecognized_instruction
	call	get_available_value
	jc	unrecognized_instruction
	test	[rdx+ValueDefinition.flags],VAL_UNCONDITIONAL
	jnz	execute_labeled_instruction
	test	[assembly_mode],AMODE_SKIP or AMODE_DEFINITION
	jnz	unrecognized_instruction
	cmp	[interceptor],0
	jne	execute_interceptor
	cmp	[label_interceptor],0
	jne	execute_label_interceptor
    execute_labeled_instruction:
	mov	al,[rdx+ValueDefinition.type]
	cmp	al,VALTYPE_CALM
	je	launch_calm
	cmp	al,VALTYPE_SYMBOLIC
	je	use_struc
	cmp	al,VALTYPE_NATIVE_COMMAND
	jne	unrecognized_instruction
    execute_native_instruction:
	mov	eax,[current_pass]
	mov	[rbx+SymbolTree_Leaf.last_use_pass],eax
	jmp	[rdx+ValueDefinition.value]
    empty_line:
	mov	al,[assembly_mode]
	and	al,AMODE_SKIP or AMODE_DEFINITION
	cmp	al,AMODE_DEFINITION
	je	add_line_to_macro
	jmp	assembly_line
    execute_interceptor:
	mov	rbx,[interceptor_symbol]
	mov	rdx,[interceptor]
	xor	eax,eax
	mov	[embedded_context],rax
	mov	rsi,[line_start]
	jmp	execute_instruction
    execute_label_interceptor:
	mov	rbx,[label_interceptor_symbol]
	mov	rdx,[label_interceptor]
	mov	rax,[label_instruction_context]
	mov	[embedded_context],rax
	mov	rsi,[label_instruction_start]
	cmp	[rdx+ValueDefinition.type],VALTYPE_CALM
	je	launch_calm
	jmp	use_struc
    execute_other_interceptor:
	mov	rbx,[other_interceptor_symbol]
	xor	eax,eax
	mov	[embedded_context],rax
	mov	rsi,[line_start]
	jmp	execute_instruction
instruction_assembled:
	cmp	[current_component],0
	jne	extra_characters_on_line
	call	warp_to_next_symbol
	jc	assembly_line
    extra_characters_on_line:
	lea	rdx,[_extra_characters_on_line]
	call	register_error
	jmp	assembly_line
    pass_done:
	mov	dl,DBLOCK_CONTROL
	call	find_directive_block
	jc	assemble_postponed_block
	mov	rsi,rdi
	mov	r10d,[rdi+DirectiveBlock.length_of_data]
	sub	rsi,r10
	lea	rdx,[_missing_end_directive]
	call	register_delayed_error
	call	close_control_directive_block
	jmp	pass_done
    assemble_postponed_block:
	mov	dl,DBLOCK_POSTPONED
	call	find_directive_block
	jc	no_postponed_blocks
	mov	rbx,rdi
	mov	rsi,rdi
	mov	r10d,[rdi+DirectiveBlock.length_of_data]
	sub	rsi,r10
	mov	rdi,[source_context]
	call	clone_source_context
	mov	rdi,rbx
	call	close_directive_block
	or	[assembly_mode],AMODE_POSTPONED
	jmp	assembly_line
    no_postponed_blocks:
	mov	rbx,[root_namespace]
	call	detect_mispredictions
    assemble_suspended_block:
	mov	dl,DBLOCK_SUSPENDED
	call	find_directive_block
	jc	no_suspended_blocks
	cmp	[next_pass_needed],0
	jne	ignore_suspended_block
	mov	rbx,rdi
	mov	rsi,rdi
	mov	r10d,[rdi+DirectiveBlock.length_of_data]
	sub	rsi,r10
	mov	rdi,[source_context]
	call	clone_source_context
	mov	rdi,rbx
	call	close_directive_block
	or	[assembly_mode],AMODE_POSTPONED
	jmp	assembly_line
    ignore_suspended_block:
	call	close_directive_block
	jmp	assemble_suspended_block
    no_suspended_blocks:
	mov	rsi,[directives_stack]
    signal_unclosed_blocks:
	cmp	rsi,[directives_stack_base]
	je	unclosed_blocks_signalled
	sub	rsi,sizeof.DirectiveBlock
	mov	eax,[rsi+DirectiveBlock.length_of_data]
	sub	rsi,rax
	lea	rdx,[_missing_end_directive]
	call	register_delayed_error
	jmp	signal_unclosed_blocks
    unclosed_blocks_signalled:
	xor	r11d,r11d
	mov	rax,[current_area]
	mov	[current_area],r11
	dec	[rax+ValueDefinition.reference_count]
	mov	al,[next_pass_needed]
	sub	al,1
	retn
    main_source_file_not_found:
	mov	rbx,rsi
	lea	rdx,[_source_file_not_found]
	call	register_error
    no_source_to_assemble:
	lea	rsi,[zero_value]
	mov	ecx,4+8
	call	create_output_area
	mov	[current_area],rdx
	inc	[rdx+ValueDefinition.reference_count]
	stc
	retn

initialize_workspace:
; in:
;  rdx - Workspace
; preserves: rbx, rdx, rsi, rdi
	push	rdx
	call	allocate_span
	pop	rdx
	mov	[rdx+Workspace.memory_start],rax
	add	rax,rcx
	mov	[rdx+Workspace.memory_end],rax
	retn

reserve_workspace:
; in:
;  rdx - Workspace
;  rdi - top of used workspace area
;  rcx = size of required reserve
; out:
;  cf set if workspace had to be expanded
;  rdi - top of used workspace area (stable even across growth)
; preserves: rbx, rdx, rsi
    if defined VERIFY_MEMORY
	; Data may only extend over space that was asked for. A short prefix
	; is written into some workspaces before the first request.
	mov	r10,[rdx+Workspace.memory_start]
	add	r10,64
	cmp	[rdx+Workspace.reserved_end],r10
	cmova	r10,[rdx+Workspace.reserved_end]
	cmp	rdi,r10
	jbe	written_space_was_reserved
	int3
      written_space_was_reserved:
	lea	r11,[rdi+rcx]
	cmp	r11,r10
	cmova	r10,r11
	mov	[rdx+Workspace.reserved_end],r10
    end if
	mov	rax,[rdx+Workspace.memory_end]
	sub	rax,rdi
	jc	not_enough_workspace	; cursor past the committed part
	cmp	rax,rcx
	jb	not_enough_workspace
	retn				; CF clear, no relocation
    not_enough_workspace:
	mov	rax,rdi
	sub	rax,[rdx+Workspace.memory_start]
	add	rcx,rax
	jc	out_of_memory
	call	growth_capacity
    grow_workspace:
	; Commit only the additional pages. Entries and cursors stay valid.
	push	rdx
	mov	rax,[rdx+Workspace.memory_start]
	mov	rdx,[rdx+Workspace.memory_end]
	call	extend_span
	pop	rdx
	mov	[rdx+Workspace.memory_end],rax
	stc
	retn

; RCX = required bytes including the used prefix. Grow by 50% so
; repeated appends have amortized constant cost. Only the extra space
; may be clipped. The allocator applies the final 16-byte rounding.
growth_capacity:
	mov	r11d,MAX_BLOCK_SIZE
	cmp	rcx,r11
	ja	out_of_memory
	mov	r10,rcx
	shr	r10,1
	add	rcx,r10
	cmp	rcx,r11
	cmova	rcx,r11
	retn

grow_stack:
; in: RAX = base, RCX = minimum capacity in bytes
; out: RAX = possibly moved base, ECX = actual capacity
; preserves: RBX, RSI, RDI
	call	growth_capacity
	jmp	realloc

create_source_entry:
; out:
;  cf set when the maximum number of entries in context has been exceeded
;  when cf = 0:
;   rbx - new SourceEntry in the main SourceContext
; preserves: rdx, rsi
	mov	rbx,[source_context]
	mov	eax,[rbx+SourceContext.number_of_entries]
	cmp	eax,[maximum_depth_of_stack]
	jae	source_context_full
	inc	[rbx+SourceContext.number_of_entries]
	imul	rax,sizeof.SourceEntry
	add	rax,sizeof.SourceContext
	mov	rdi,rax
	add	rax,sizeof.SourceEntry
	mov	r10d,[source_context_maximum_length]
	cmp	rax,r10
	jbe	source_context_length_ok
	mov	rcx,rax
	mov	rax,rbx
	mov	rbx,rdx
	call	grow_stack
	mov	[source_context],rax
	mov	[source_context_maximum_length],ecx
	mov	rdx,rbx
	mov	rbx,rax
    source_context_length_ok:
	add	rbx,rdi
	mov	rdi,rbx
	assert	sizeof.SourceEntry = 48
	pxor	xmm0,xmm0
	movdqu	[rdi],xmm0
	movdqu	[rdi+16],xmm0
	movdqu	[rdi+32],xmm0
	add	rdi,sizeof.SourceEntry
	cmp	[alm_statement],0
	je	source_entry_created
	mov	[rdi-sizeof.SourceEntry+SourceEntry.flags],SRCF_ALM_STATEMENT
    source_entry_created:
	clc
	retn
    source_context_full:
	stc
	retn

create_parameter_namespace:
; out:
;  rax - SymbolTree_Root
; preserves: rbx, rdx, rsi, rdi
	mov	ecx,sizeof.SymbolTree_Root + sizeof.SymbolTree_Node
	call	create_tree_element
	or	[rax+SymbolTree_Root.attributes],SYMTREE_LOCAL
	or	[rax+SymbolTree_Root.flags],NAMESPACE_UNATTACHED
	retn

clone_source_context:
; in:
;  rsi - SourceContext
;  rdi - buffer
; out:
;  rdi = pointer advanced past the stored data
; preserves: rbx
	cmp	rdi,[source_context]
	sete	[source_context_affected]
	mov	eax,[rsi+SourceContext.number_of_entries]
	assert	sizeof.SourceContext = 4
	movsd
	test	rax,rax
	jnz	clone_source_entry
	retn
    clone_source_entry:
	assert	SOURCE_FILE < SOURCE_MACRO & SOURCE_MEMORY < SOURCE_MACRO & SOURCE_CALM > SOURCE_MACRO
	cmp	[rsi+SourceEntry.type],SOURCE_MACRO
	jb	copy_source_entry
	mov	rdx,[rsi+SourceEntry.text]
	inc	[rdx+ValueDefinition.reference_count]
	cmp	[source_context_affected],0
	je	copy_source_entry
	or	[rdx+ValueDefinition.flags],VAL_IN_USE
      copy_source_entry:
	assert	sizeof.SourceEntry = 48
	movdqu	xmm0,[rsi]
	movdqu	xmm1,[rsi+16]
	movdqu	xmm2,[rsi+32]
	movdqu	[rdi],xmm0
	movdqu	[rdi+16],xmm1
	movdqu	[rdi+32],xmm2
	add	rsi,sizeof.SourceEntry
	add	rdi,sizeof.SourceEntry
	dec	rax
	jnz	clone_source_entry
	retn

release_source_context:
; in:
;  rax - SourceContext
; preserves: rax, rbx, rsi, rdi
	cmp	rax,[source_context]
	sete	[source_context_affected]
	push	rax
	mov	ecx,[rax+SourceContext.number_of_entries]
	add	rax,sizeof.SourceContext
	test	rcx,rcx
	jnz	release_source_entry
	pop	rax
	retn
    release_source_entry:
	assert	SOURCE_FILE < SOURCE_MACRO & SOURCE_MEMORY < SOURCE_MACRO & SOURCE_CALM > SOURCE_MACRO
	cmp	[rax+SourceEntry.type],SOURCE_MACRO
	jb	source_entry_released
	mov	rdx,[rax+SourceEntry.text]
	dec	[rdx+ValueDefinition.reference_count]
	cmp	[source_context_affected],0
	je	source_entry_released
	and	[rdx+ValueDefinition.flags],not VAL_IN_USE
      source_entry_released:
	add	rax,sizeof.SourceEntry
	loop	release_source_entry
	pop	rax
	retn

get_file_source_entry:
; out:
;  rbx - SourceEntry in the main SourceContext
; preserves: rdx, rsi, rdi
	mov	rbx,[source_context]
	mov	ecx,[rbx+SourceContext.number_of_entries]
	mov	rax,rcx
	imul	eax,sizeof.SourceEntry
	lea	rbx,[rbx+sizeof.SourceContext+rax]
      find_file_source_entry:
	sub	rbx,sizeof.SourceEntry
	cmp	[rbx+SourceEntry.type],SOURCE_FILE
	loopne	find_file_source_entry
	retn

preprocess_symbol:
; in:
;  rsi - contents of the name token (32-bit length and name followed by two hashes)
;  rdi - pointer into preprocessing_workspace where the preprocessed text should be stored
; out:
;  rdi - just after the preprocessed text
;  cf set when symbol was used as-is (was not recognized as a parameter)
;  when cf = 0:
;   [symbol_value_start] - start of the preprocessed text
;   [symbol_value_end] - end of the preprocessed text (the same as rdi)
	mov	rax,rdi
	sub	rax,[preprocessing_workspace.memory_start]
	mov	[symbol_value_start],rax
	mov	[symbol_data],rsi
	lodsd
	mov	rcx,rax
	mov	eax,[rsi+rcx+4]
	mov	[case_insensitive_hash],eax
	mov	edx,[rsi+rcx]
	mov	[name_kind],NAME_CASESENSITIVE
	mov	rbx,[parameter_namespace]
	call	scan_namespace
	jnc	parameter_found
	mov	[name_kind],NAME_CASEINSENSITIVE
	mov	rbx,[parameter_namespace]
	test	[rbx+SymbolTree_Root.attributes],SYMTREE_WITH_CASEINSENSITIVE_PARAMETERS
	jz	no_local_parameter_recognized
	mov	edx,[case_insensitive_hash]
	call	scan_namespace
	jnc	parameter_found
    no_local_parameter_recognized:
	cmp	byte [rsi],'%'
	jne	no_parameter_recognized
	cmp	ecx,2
	ja	no_parameter_recognized
	jb	current_counter_value
	cmp	byte [rsi+1],'%'
	je	current_limit_value
    no_parameter_recognized:
	mov	rdi,[preprocessing_workspace.memory_start]
	add	rdi,[symbol_value_start]
	mov	al,1Ah
	stosb
	mov	rax,[symbol_data]
	stosq
	stc
	retn
    parameter_found:
	mov	rdi,[preprocessing_workspace.memory_start]
	add	rdi,[symbol_value_start]
	mov	rdx,[rbx+SymbolTree_Leaf.definition]
	mov	al,[rdx+ValueDefinition.type]
	cmp	al,VALTYPE_SYMBOLIC
	je	simple_parameter_value
	cmp	al,VALTYPE_SYMBOLIC_SEQUENCE
	je	iterator_value
	cmp	al,VALTYPE_NUMERIC_SEQUENCE
	je	named_counter_value
	cmp	al,VALTYPE_NATIVE_COMMAND
	jne	no_parameter_recognized
	jmp	[rdx+ValueDefinition.value]
    current_counter_value:
	mov	rbx,[parameter_namespace]
	test	[rbx+SymbolTree_Root.parameters],SPECPARM_COUNTER
	jz	no_parameter_recognized
	mov	rsi,[current_counter]
	mov	dl,DBLOCK_CONTROL
	call	find_directive_block
      find_breakable_block:
	jc	no_parameter_recognized
	test	[rdi+DirectiveBlock.flags],CTRLF_BREAKABLE
	jz	look_deeper_for_breakable_block
	mov	rax,[parameter_namespace]
	cmp	rax,[rdi+DirectiveBlock.parameter_namespace]
	je	found_breakable_block
      look_deeper_for_breakable_block:
	mov	esi,[rdi+DirectiveBlock.prior_counter_position]
	add	rsi,[counters_stack_base]
	call	find_next_directive_block
	jmp	find_breakable_block
      found_breakable_block:
	cmp	byte [rsi],0
	je	no_parameter_recognized
	mov	rdi,[preprocessing_workspace.memory_start]
	add	rdi,[symbol_value_start]
	movzx	ecx,byte [rsi]
	add	rcx,6
	lea	rdx,[preprocessing_workspace]
	call	reserve_workspace
	mov	al,30h
	stosb
	mov	rdx,rdi
	xor	eax,eax
	lodsb
	stosd
	mov	rcx,rax
	rep	movsb
	test	byte [rdi-1],80h
	jz	parameter_replaced
	xor	al,al
	stosb
	inc	dword [rdx]
	jmp	parameter_replaced
    current_limit_value:
	mov	rbx,[parameter_namespace]
	test	[rbx+SymbolTree_Root.parameters],SPECPARM_LIMIT
	jz	no_parameter_recognized
	mov	dl,DBLOCK_CONTROL
	call	find_directive_block
      find_block_with_limit:
	jc	no_parameter_recognized
	test	[rdi+DirectiveBlock.flags],CTRLF_BREAKABLE
	jz	look_deeper_for_block_with_limit
	test	[rdi+DirectiveBlock.flags],CTRLF_HAS_REPEAT_DATA
	jz	look_deeper_for_block_with_limit
	mov	rax,[parameter_namespace]
	cmp	rax,[rdi+DirectiveBlock.parameter_namespace]
	je	found_block_with_limit
      look_deeper_for_block_with_limit:
	call	find_next_directive_block
	jmp	find_block_with_limit
      found_block_with_limit:
	mov	rbx,rdi
	sub	rbx,sizeof.RepeatData
	mov	rdi,[preprocessing_workspace.memory_start]
	add	rdi,[symbol_value_start]
	mov	ecx,[rbx+RepeatData.limit_length]
	add	rcx,6
	lea	rdx,[preprocessing_workspace]
	call	reserve_workspace
	mov	al,30h
	stosb
	mov	rdx,rdi
	mov	eax,[rbx+RepeatData.limit_length]
	stosd
	sub	rbx,rax
	mov	rsi,rbx
	mov	rcx,rax
	rep	movsb
	test	byte [rdi-1],80h
	jz	parameter_replaced
	xor	al,al
	stosb
	inc	dword [rdx]
	jmp	parameter_replaced
    named_counter_value:
	mov	rdx,[rdx+ValueDefinition.value]
	mov	ebx,[rdx]
	add	rbx,[counters_stack_base]
	cmp	byte [rbx],0
	je	no_parameter_recognized
	add	rdx,4
	movzx	ecx,byte [rbx]
	cmp	ecx,[rdx]
	jae	estimate_counter_length
	mov	ecx,[rdx]
      estimate_counter_length:
	add	rcx,6
	mov	rsi,rdx
	lea	rdx,[preprocessing_workspace]
	call	reserve_workspace
	mov	al,30h
	stosb
	xor	eax,eax
	stosd
	push	rdi
	movzx	ecx,byte [rbx]
	inc	rbx
	lodsd
	sub	rax,rcx
	jnc	counter_base_selected
	add	rcx,rax
	neg	eax
	xchg	rbx,rsi
      counter_base_selected:
	mov	rdx,rax
	jrcxz	counter_added_to_base
	xor	ah,ah
      add_counter_to_base:
	lodsb
	add	al,ah
	setc	ah
	add	al,[rbx]
	adc	ah,0
	inc	rbx
	add	al,-1
	adc	ah,0
	stosb
	loop	add_counter_to_base
      counter_added_to_base:
	mov	rcx,rdx
	jrcxz	counter_carried
      carry_counter:
	lodsb
	add	al,ah
	setc	ah
	add	al,-1
	adc	ah,0
	stosb
	loop	carry_counter
      counter_carried:
	pop	rdx
	mov	al,ah
	dec	al
	jnz	extend_counter_value
	cmp	rdx,rdi
	je	counter_value_finished
	test	byte [rdi-1],80h
	jz	counter_value_finished
      extend_counter_value:
	stosb
      counter_value_finished:
	mov	rcx,rdi
	sub	rcx,rdx
	mov	[rdx-4],ecx
	jmp	parameter_replaced
    iterator_value:
	mov	rdx,[rdx+ValueDefinition.value]
	mov	ebx,[rdx]
	add	rbx,[counters_stack_base]
	movzx	ecx,byte [rbx]
	test	rcx,rcx
	jz	no_parameter_recognized
	push	rdi
	lea	rdi,[value_index]
	xor	eax,eax
	mov	[rdi],eax
	mov	rsi,rbx
	inc	rsi
	rep	movsb
	mov	eax,[value_index]
	pop	rdi
	shl	eax,2
	mov	esi,[rdx+rax]
	mov	ecx,[rdx+rax+4]
	sub	rcx,rsi
	add	rsi,rdx
	jmp	copy_parameter_value
    simple_parameter_value:
	mov	rsi,[rdx+ValueDefinition.value]
	mov	ecx,[rdx+ValueDefinition.value_length]
    copy_parameter_value:
	push	rcx
	lea	rdx,[preprocessing_workspace]
	call	reserve_workspace
	pop	rcx
	cmp	[preprocessed_context],0
	jne	copy_with_preprocessed_context
	rep	movsb
	jmp	parameter_replaced
      copy_token_pointer:
	movsq
	sub	rcx,8
      copy_with_preprocessed_context:
	test	rcx,rcx
	jz	parameter_replaced
	lodsb
	stosb
	dec	rcx
	cmp	al,1Ah
	je	copy_token_pointer
	cmp	al,22h
	je	copy_token_pointer
	cmp	al,27h
	je	copy_token_pointer
	cmp	al,30h
	je	copy_token_data
	cmp	al,40h
	jne	copy_with_preprocessed_context
	mov	rax,rcx
	cmp	qword [rsi],0
	jne	copy_parameter_context
	mov	rdx,rsi
	mov	rsi,[preprocessed_context]
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	rep	movsd
	lea	rsi,[rdx+sizeof.RecognitionContext]
	mov	rcx,rax
	sub	rcx,sizeof.RecognitionContext
	jmp	copy_with_preprocessed_context
      copy_parameter_context:
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	rep	movsd
	mov	rcx,rax
	sub	rcx,sizeof.RecognitionContext
	jmp	copy_with_preprocessed_context
      copy_token_data:
	lodsd
	stosd
	sub	rcx,4
	sub	rcx,rax
	xchg	rcx,rax
	rep	movsb
	xchg	rcx,rax
	jmp	copy_with_preprocessed_context
    local_symbol_name:
	mov	ecx,1+sizeof.RecognitionContext+1+8+1+sizeof.RecognitionContext
	lea	rdx,[preprocessing_workspace]
	call	reserve_workspace
	mov	al,40h
	stosb
	mov	rax,[local_namespace]
	mov	[rdi+RecognitionContext.base_namespace],rax
	xor	eax,eax
	mov	[rdi+RecognitionContext.base_label],rax
	add	rdi,sizeof.RecognitionContext
	mov	al,1Ah
	stosb
	mov	rax,[symbol_data]
	stosq
	mov	al,40h
	stosb
	mov	rsi,[preprocessed_context]
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	test	rsi,rsi
	jz	reset_context
	rep	movsd
	stc
	retn
    reset_context:
	xor	eax,eax
	rep	stosd
	stc
	retn
    parameter_replaced:
	mov	[symbol_value_end],rdi
	mov	rax,[preprocessing_workspace.memory_start]
	add	[symbol_value_start],rax
	clc
	retn

convert_symbolic_value_to_string:
; in:
;  [symbol_value_start] - start of the preprocessed text to convert
;  [symbol_value_end] - end of the preprocessed text to convert
; out:
;  rsi - 32-bit length followed by string data
;  ecx = total length of string data (including the length prefix)
	mov	rsi,[symbol_value_start]
	lea	rdx,[assembly_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	add	rdi,4
      convert_token_to_text:
	mov	rcx,[symbol_value_end]
	sub	rcx,rsi
	jbe	finish_conversion
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	lodsb
	cmp	al,1Ah
	je	convert_name_token_to_text
	cmp	al,22h
	je	convert_string_token_to_text
	cmp	al,27h
	je	convert_string_token_to_text
	cmp	al,30h
	je	convert_internal_number_to_text
	cmp	al,40h
	je	ignore_context_token
	stosb
	jmp	convert_token_to_text
      ignore_context_token:
	add	rsi,sizeof.RecognitionContext
	jmp	convert_token_to_text
      convert_name_token_to_text:
	lodsq
	mov	rbx,rsi
	mov	rsi,rax
	mov	ecx,[rsi]
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	lodsd
	mov	rcx,rax
	rep	movsb
	mov	rsi,rbx
	jmp	convert_token_to_text
      convert_string_token_to_text:
	lodsq
	mov	rbx,rsi
	mov	rsi,rax
	call	enclose_string
	mov	rsi,rbx
	cmp	byte [rsi-8-1],27h
	jne	convert_token_to_text
	dec	rdi
	jmp	convert_token_to_text
      enclose_string:
	mov	ecx,[rsi]
	inc	rcx
	shl	rcx,1
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	lodsd
	mov	rcx,rax
	mov	al,27h
	stosb
      copy_string_characters:
	jrcxz	string_characters_copied
	lodsb
	stosb
	dec	rcx
	cmp	al,27h
	jne	copy_string_characters
	stosb
	jmp	copy_string_characters
      string_characters_copied:
	mov	al,27h
	stosb
	retn
      convert_internal_number_to_text:
	mov	rdx,rsi
	lodsd
	add	rsi,rax
	push	rsi rdi
	call	convert_number_back
	pop	rdi
	mov	rsi,rdx
	mov	ecx,[rsi]
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	lodsd
	mov	rcx,rax
	rep	movsb
	pop	rsi
	jmp	convert_token_to_text
      finish_conversion:
	mov	rsi,[assembly_workspace.memory_start]
	mov	rcx,rdi
	sub	rcx,rsi
	lea	rax,[rcx-4]
	mov	[rsi],eax
	retn

compare_symbolic_values:
; in:
;  rsi - first symbolic value
;  rdi - second symbolic value
;  ecx = length to compare
; out:
;  ecx = zero when values equal, or a number of bytes following the point of difference
;  rsi - the point of difference in first value
;  rdi - the point of difference in second value
	mov	al,[rsi]
	cmp	al,[rdi]
	jne	symbolic_values_compared
	inc	rsi
	inc	rdi
	cmp	al,1Ah
	je	compare_tokens_with_data
	cmp	al,22h
	je	compare_tokens_with_data
	cmp	al,27h
	je	compare_tokens_with_data
	cmp	al,30h
	je	compare_internal_tokens
	cmp	al,40h
	je	compare_context_tokens
	loop	compare_symbolic_values
    symbolic_values_compared:
	retn
    compare_tokens_with_data:
	dec	rcx
	mov	rax,[rsi]
	mov	rdx,[rdi]
	cmp	rax,rdx
	jne	compare_token_data
	add	rsi,8
	add	rdi,8
	sub	rcx,8
	jnz	compare_symbolic_values
	retn
    compare_token_data:
	mov	ebx,[rax]
	cmp	ebx,[rdx]
	jne	symbolic_values_compared
	add	rax,rbx
	add	rdx,rbx
	xchg	rsi,rax
	xchg	rdi,rdx
	xchg	rcx,rbx
	dec	rcx
	shr	ecx,2
	inc	rcx
	cmp	byte [rax-1],1Ah
	jne	compare_token_dwords
	inc	rcx
	add	rsi,4
	add	rdi,4
    compare_token_dwords:
	std
	repe	cmpsd
	cld
	jne	token_data_content_differs
	lea	rsi,[rax+8]
	lea	rdi,[rdx+8]
	mov	rcx,rbx
	sub	rcx,8
	jnz	compare_symbolic_values
	retn
    token_data_content_differs:
	mov	rsi,rax
	mov	rdi,rdx
	mov	rcx,rbx
	retn
    compare_internal_tokens:
	mov	eax,[rsi]
	cmp	eax,[rdi]
	jne	symbolic_values_compared
	add	rsi,4
	add	rdi,4
	sub	rcx,1+4
	sub	rcx,rax
	xchg	rcx,rax
	repe	cmpsb
	je	internal_tokens_equal
	inc	rcx
	dec	rsi
	dec	rdi
	add	rcx,rax
	retn
    internal_tokens_equal:
	add	rcx,rax
	jnz	compare_symbolic_values
	retn
    compare_context_tokens:
	dec	rcx
	assert	sizeof.RecognitionContext and 11b = 0
	mov	edx,sizeof.RecognitionContext shr 2
    compare_contexts:
	mov	eax,[rsi]
	cmp	eax,[rdi]
	jne	symbolic_values_compared
	add	rsi,4
	add	rdi,4
	sub	rcx,4
	jz	symbolic_values_compared
	dec	rdx
	jnz	compare_contexts
	jmp	compare_symbolic_values

move_to_next_symbol:
; in:
;  rsi = pointer into preprocessed line or current embedded value
;  zeroed ecx is recommended for whitespace detection
; out:
;  rsi = pointer advanced past the whitespace and context tokens
;  cf set when reached end of line or embedded value
;  ecx increased when there was whitespace on the way, preserved otherwise
;  when cf = 0:
;   rsi - next symbol
;   al = initial byte of the next symbol
; preserves: rbx, rdx, rdi
; note:
;  [embedded_context] is updated to point to a RecognitionContext that should be in force at the new position (null means current namespace context);
	cmp	rsi,[line_end]
	jb	next_token_available
	stc
	retn
    next_token_available:
	mov	al,[rsi]
	cmp	al,40h
	je	set_embedded_context
	cmp	al,20h
	je	pass_whitespace
	clc
	retn
    pass_whitespace:
	inc	rsi
	inc	rcx
	jmp	move_to_next_symbol
    set_embedded_context:
	inc	rsi
	cmp	[rsi+RecognitionContext.base_namespace],0
	je	restore_embedded_context
	mov	[embedded_context],rsi
	add	rsi,sizeof.RecognitionContext
	jmp	move_to_next_symbol
    restore_embedded_context:
	add	rsi,sizeof.RecognitionContext
	mov	eax,[number_of_line_embeddings]
	test	rax,rax
	jz	clear_embedded_context
	dec	rax
	imul	eax,sizeof.LineEmbedding
	add	rax,[line_embeddings]
	mov	rax,[rax+LineEmbedding.recognition_context]
	mov	[embedded_context],rax
	jmp	move_to_next_symbol
    clear_embedded_context:
	and	[embedded_context],0
	jmp	move_to_next_symbol

warp_to_next_symbol:
; in:
;  rsi = pointer into preprocessed line or current embedded value
;  zeroed ecx is recommended for whitespace detection
; out:
;  rsi - next symbol
;  cf set when end of line reached
;  ecx increased when there was whitespace on the way, preserved otherwise
;  when cf = 0:
;   al = initial byte of the next symbol
; preserves: rbx, rdx, rdi
; note:
;  [embedded_context] is updated to point to a RecognitionContext that should be in force at the new position (null means current namespace context);
	call	move_to_next_symbol
	jc	warp_through_embedding_boundary
	retn
    warp_through_embedding_boundary:
	mov	eax,[number_of_line_embeddings]
	sub	rax,1
	jc	reached_end_of_line
	mov	[number_of_line_embeddings],eax
	imul	eax,sizeof.LineEmbedding
	add	rax,[line_embeddings]
	mov	rsi,rax
	push	rdx
	add	rcx,[rsi+LineEmbedding.whitespace]
	mov	rdx,[rsi+LineEmbedding.recognition_context]
	mov	[embedded_context],rdx
	mov	rdx,[rsi+LineEmbedding.definition]
	dec	[rdx+ValueDefinition.reference_count]
	and	[rdx+ValueDefinition.flags],not VAL_IN_USE
	mov	rdx,[rsi+LineEmbedding.previous_end]
	mov	[line_end],rdx
	mov	rsi,[rsi+LineEmbedding.previous_pointer]
	pop	rdx
	jmp	warp_to_next_symbol
    reached_end_of_line:
       ; stc
	retn

cut_piece_of_line:
; in:
;  rsi = pointer into preprocessed line or current embedded value
;  rdi - LineExcerpt to be filled with information about cut piece of line
;  dl = initial byte of symbol that should end the cut value, zero to cut up to the end of line (or current embedded value)
;  dh = initial byte of symbol that would open the nested piece, zero for no nesting
;  [breakpoint_token] = initial byte of symbol that should unconditionally end the cut value if it is met
; out:
;  rsi = pointer advanced past the cut piece
;  al = initial byte of symbol at pointer, zero when no more symbols there
; preserves: rbx, rdx, rdi
; note: when [breakpoint_token] has the same value as either dl or dh, it has no effect
	mov	[number_of_enclosings],1
	call	move_to_next_symbol
	mov	[rdi+LineExcerpt.data_start],rsi
	mov	[rdi+LineExcerpt.data_end],rsi
	jc	last_piece_in_line
	mov	rcx,[embedded_context]
	mov	[rdi+LineExcerpt.recognition_context],rcx
    cut_piece:
	cmp	al,dh
	je	nested_piece
	cmp	al,dl
	je	close_nested_piece
	cmp	al,[breakpoint_token]
	jne	cut_token
	retn
    nested_piece:
	inc	[number_of_enclosings]
	jmp	cut_token
    close_nested_piece:
	dec	[number_of_enclosings]
	jz	end_of_piece
    cut_token:
	cmp	al,1Ah
	je	cut_token_with_data
	cmp	al,22h
	je	cut_token_with_data
	cmp	al,27h
	je	cut_token_with_data
	cmp	al,30h
	je	cut_internal_token
	inc	rsi
    cut_next_token:
	mov	[rdi+LineExcerpt.data_end],rsi
	call	move_to_next_symbol
	jnc	cut_piece
    last_piece_in_line:
	xor	al,al
    end_of_piece:
	mov	rcx,[embedded_context]
	mov	[rdi+LineExcerpt.leftover_context],rcx
	retn
    cut_token_with_data:
	add	rsi,1+8
	jmp	cut_next_token
    cut_internal_token:
	inc	rsi
	lodsd
	add	rsi,rax
	jmp	cut_next_token

extract_piece_of_line:
; in:
;  rsi = pointer into preprocessed line (not an embedded value)
;  rdi - buffer for token sequence, must be large enough to hold all the remaining tokens in line and an additional context token
;  dl = initial byte of symbol that should end the cut value, zero to cut up to the end of line
;  dh = initial byte of symbol that would open the nested piece, zero for no nesting
;  [breakpoint_token] = initial byte of symbol that should unconditionally end the cut value if it is met
;  [contextless_processing] = zero to have current context added to the extracted value
; out:
;  rsi = pointer advanced past the processed piece
;  rdi - end of the extracted sequence of tokens in provided buffer
;  al = initial byte of symbol at pointer, zero when no more symbols there
;  [context_boundary] = equal to rdi if the extracted sequence ends with a context token
; preserves: rbx, rdx
; note:
;  when [breakpoint_token] has the same value as either dl or dh, it has no effect
	and	[context_boundary],0
	call	move_to_next_symbol
	jc	no_piece_to_extract
	mov	[number_of_enclosings],1
	mov	[whitespace_boundary],rdi
	mov	al,40h
	stosb
	mov	rax,[embedded_context]
	test	rax,rax
	jz	extract_current_context
	xchg	rsi,rax
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	rep	movsd
	mov	rsi,rax
	mov	[context_boundary],rdi
	jmp	extract_piece
    extract_contextless:
	dec	rdi
	jmp	extract_piece
    extract_current_context:
	cmp	[contextless_processing],0
	jne	extract_contextless
	call	store_current_context
    extract_piece:
	lodsb
	cmp	al,dh
	je	nested_piece_to_extract
	cmp	al,dl
	je	close_extracted_nested_piece
	cmp	al,[breakpoint_token]
	je	extraction_breakpoint
    extract_token:
	cmp	al,40h
	je	extract_context_token
	cmp	al,20h
	je	extract_whitespace
	and	[whitespace_boundary],0
	stosb
	cmp	al,1Ah
	je	extract_token_with_data
	cmp	al,22h
	je	extract_token_with_data
	cmp	al,27h
	je	extract_token_with_data
	cmp	al,30h
	je	extract_internal_token
    extract_next_token:
	cmp	rsi,[line_end]
	jne	extract_piece
	xor	al,al
	cmp	[whitespace_boundary],0
	jne	drop_final_whitespace
	retn
    nested_piece_to_extract:
	inc	[number_of_enclosings]
	jmp	extract_token
    close_extracted_nested_piece:
	dec	[number_of_enclosings]
	jnz	extract_token
    extraction_breakpoint:
	dec	rsi
	cmp	[whitespace_boundary],0
	jne	drop_final_whitespace
	retn
    drop_final_whitespace:
	mov	rdi,[whitespace_boundary]
	retn
    no_piece_to_extract:
	xor	al,al
	retn
    extract_whitespace:
	cmp	[whitespace_boundary],0
	jne	whitespace_boundary_ok
	mov	[whitespace_boundary],rdi
    whitespace_boundary_ok:
	stosb
	jmp	extract_next_token
    extract_token_with_data:
	movsq
	jmp	extract_next_token
    extract_internal_token:
	lodsd
	stosd
	mov	rcx,rax
	rep	movsb
	jmp	extract_next_token
    extract_context_token:
	cmp	[whitespace_boundary],0
	jne	context_whitespace_boundary_ok
	mov	[whitespace_boundary],rdi
    context_whitespace_boundary_ok:
	mov	[embedded_context],rsi
	cmp	qword [rsi],0
	jne	embedded_context_for_extraction_ok
	and	[embedded_context],0
    embedded_context_for_extraction_ok:
	call	make_recognition_context_token
	jmp	extract_next_token

make_recognition_context_token:
; in:
;  al = 40h
;  rsi - RecognitionContext (contents of the context token)
;  rdi - buffer for the context token
;  [context_boundary] = equal to rdi if it is at the end of another context token
;  [contextless_processing] = zero to convert context reset into a context switch capturing the current context
; out:
;  rsi - past the processed RecognitionContext
;  rdi - past the extracted context token
;  [context_boundary] - past the extracted context token
; preserves: rbx, rdx
	cmp	rdi,[context_boundary]
	je	reuse_recognition_context
	stosb
	jmp	store_recognition_context
    reuse_recognition_context:
	sub	rdi,sizeof.RecognitionContext
    store_recognition_context:
    ; in:
    ;  rsi - RecognitionContext to read (may have base namespace zeroed to indicate context reset)
    ;  rdi - RecognitionContext to fill
    ; out:
    ;  rsi - past the processed RecognitionContext
    ;  rdi - past the filled RecognitionContext
    ;  [context_boundary] - past the filled RecognitionContext
    ;  [contextless_processing] = zero to convert context reset into a context switch capturing the current context
    ; preserves: rbx, rdx
	cmp	[contextless_processing],0
	jne	copy_recognition_context
	cmp	[rsi+RecognitionContext.base_namespace],0
	je	capture_context_reset
      copy_recognition_context:
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	rep	movsd
	mov	[context_boundary],rdi
	retn
      capture_context_reset:
	add	rsi,sizeof.RecognitionContext
    store_current_context:
    ; in:
    ;  rdi - RecognitionContext to fill
    ; out:
    ;  rdi - past the filled RecognitionContext
    ;  [context_boundary] - past the filled RecognitionContext
    ; preserves: rbx, rdx, rsi
	mov	rax,[current_context.base_namespace]
	mov	rcx,[current_context.base_label]
	mov	[rdi+RecognitionContext.base_namespace],rax
	mov	[rdi+RecognitionContext.base_label],rcx
	add	rdi,sizeof.RecognitionContext
	mov	[context_boundary],rdi
	retn

embed_symbolic_value:
; in:
;  rbx - SymbolTree_Leaf
;  rdx - ValueDefinition
;  rsi = pointer into preprocessed line or current embedded value
;  ecx = number of whitespace tokens to imply after emdedding
; out:
;  rsi = pointer into embedded value
; preserves: rbx, rdx
	mov	eax,[number_of_line_embeddings]
	inc	rax
	mov	[number_of_line_embeddings],eax
	imul	rax,sizeof.LineEmbedding
	mov	r10d,[line_embeddings_maximum_length]
	cmp	rax,r10
	jbe	line_embedding_allocated
	push	rax rcx rdx
	mov	ecx,sizeof.LineEmbedding
	mov	r10d,[line_embeddings_maximum_length]
	add	rcx,r10
	mov	rax,[line_embeddings]
	call	grow_stack
	mov	[line_embeddings_maximum_length],ecx
	mov	[line_embeddings],rax
	pop	rdx rcx rax
    line_embedding_allocated:
	sub	rax,sizeof.LineEmbedding
	add	rax,[line_embeddings]
	mov	[rax+LineEmbedding.whitespace],rcx
	mov	rdi,[line_end]
	mov	[rax+LineEmbedding.previous_pointer],rsi
	mov	[rax+LineEmbedding.previous_end],rdi
	mov	rcx,[embedded_context]
	mov	[rax+LineEmbedding.recognition_context],rcx
	and	[embedded_context],0
	mov	rsi,[rdx+ValueDefinition.value]
	mov	ecx,[rdx+ValueDefinition.value_length]
	add	rcx,rsi
	mov	[line_end],rcx
	mov	[rax+LineEmbedding.definition],rdx
	inc	[rdx+ValueDefinition.reference_count]
	or	[rdx+ValueDefinition.flags],VAL_IN_USE
	retn

clear_line_embeddings:
; preserves: rbx, rcx, rdx, rsi, rdi
; note:
;  when rsi is said to point into preprocessed line or current embedded value, it must be between [line_start] and [line_end];
;  these two pointers change upon entering a symbolic value of evaluated identifier (with embed_symbolic_value)
;  and are restored when warp_to_next_symbol goes past the end of that embedded value;
;  this function needs to be called before setting up a new line for the assembly
;  and it discards the stack of stored [line_start] and [line_end] boundaries
	xor	eax,eax
	mov	[line_start],rax
	mov	[line_end],rax
	mov	[embedded_context],rax
	cmp	eax,[number_of_line_embeddings]
	je	embedded_values_ok
	push	rcx
    discard_line_embedding:
	mov	rcx,rax
	imul	ecx,sizeof.LineEmbedding
	add	rcx,[line_embeddings]
	mov	rcx,[rcx+LineEmbedding.definition]
	dec	[rcx+ValueDefinition.reference_count]
	and	[rcx+ValueDefinition.flags],not VAL_IN_USE
	inc	rax
	cmp	eax,[number_of_line_embeddings]
	jne	discard_line_embedding
	and	[number_of_line_embeddings],0
	pop	rcx
    embedded_values_ok:
	retn

identify_symbol_in_namespace:
; in:
;  rbx - SymbolTree_Root
;  rsi = pointer into preprocessed line or current embedded value
;  dl = SYMCLASS_#
;  [symbol_definition] = non-zero when symbol needs to be identified for the purpose of definition
; out:
;  cf set when there were no more symbols in preprocessed line or current embedded value
;  rsi = pointer advanced past the processed identifier and following whitespace or to the first token of a different symbol
;  ecx = number of whitespace tokens encountered immediately before the new position
;  when cf = 0:
;   rbx - SymbolTree_Leaf, null when no symbol was identified
;   rdx - SymbolTree_Foliage, may be null if either rbx or rdi is null
;   rdi - SymbolTree_Root, null when there was no identifier at all or when identified symbol is not in a namespace
;   [symbol_start] - first token of identified symbol
;   [symbol_independent] = zero when identifier is relative to current label, all bits set for special identifiers
; note:
;  when rbx is null but rdi is not, the identifier was malformed
;  when rdi is null but rbx is not, a special symbol was identified; this is possible only for SYMCLASS_INSTRUCTION and SYMCLASS_STRUCTURE
	mov	[expected_class],dl
	xor	ecx,ecx
	call	move_to_next_symbol
	jnc	namespaces_ok
	retn
identify_symbol:
; in:
;  rsi = pointer into preprocessed line or current embedded value
;  dl = SYMCLASS_#
;  [symbol_definition] = non-zero when symbol needs to be identified for the purpose of definition
; out:
;  cf set when there were no more symbols in preprocessed line or current embedded value
;  rsi = pointer advanced past the processed identifier and following whitespace or to the first token of a different symbol
;  ecx = number of whitespace tokens encountered immediately before the new position
;  [recognition_context] = applied recognition context
;  when cf = 0:
;   rbx - SymbolTree_Leaf, null when no symbol was identified
;   rdx - SymbolTree_Foliage, may be null if either rbx or rdi is null
;   rdi - SymbolTree_Root, null when there was no identifier at all or when identified symbol is not in a namespace
;   [symbol_start] - first token of identified symbol (within current embedded value or preprocessed line)
;   [symbol_independent] = zero when identifier is relative to current label, all bits set for special identifiers
; note:
;  when rbx is null but rdi is not, the identifier was malformed
;  when rdi is null but rbx is not, a special symbol was identified; this is possible only for SYMCLASS_INSTRUCTION and SYMCLASS_STRUCTURE
	mov	[expected_class],dl
	xor	ecx,ecx
	call	move_to_next_symbol
	jc	identification_finished
	xor	ebx,ebx
	mov	rdx,[embedded_context]
	test	rdx,rdx
	jnz	use_namespace
	lea	rdx,[current_context]
    use_namespace:
	mov	rax,[rdx+RecognitionContext.base_namespace]
	mov	[recognition_context.base_namespace],rax
	mov	rax,[rdx+RecognitionContext.base_label]
	mov	[recognition_context.base_label],rax
    namespaces_ok:
	mov	[symbol_start],rsi
	and	[symbol_independent],0
	cmp	[symbol_definition],0
	setnz	al
	shl	al,bsf RECOGNIZE_DEFINITION
	mov	[recognizer_setting],al
	xor	edx,edx
	xor	edi,edi
	mov	al,[rsi]
	cmp	al,1Ah
	je	starting_with_name
	cmp	al,'.'
	je	starting_dot
	cmp	al,'#'
	je	starting_with_concatenation
	cmp	al,'?'
	je	starting_question_mark
    return_no_identifier:
	xor	ebx,ebx
    return_no_namespace:
	xor	edx,edx
	xor	edi,edi
	clc
	retn
    starting_with_name:
	call	detect_numeric_symbol
	jc	return_no_identifier
    valid_starting_name:
	or	[symbol_independent],1
    valid_name:
	inc	rsi
	mov	[name_token],rsi
	lodsq
	mov	rdi,rax
	and	[name_volatile],0
	xor	ecx,ecx
    identify_name:
	mov	dh,[recognizer_setting]
	call	move_to_next_symbol
	jc	run_recognizer
	cmp	al,'#'
	jne	name_complete
	call	check_concatenation
	jnc	name_concatenation
	xor	al,al
    name_complete:
	test	rcx,rcx
	jnz	run_recognizer
	cmp	al,'?'
	jne	run_recognizer
	or	dh,RECOGNIZE_CASE_INSENSITIVE
	inc	rsi
	call	move_to_next_symbol
	jc	run_recognizer
	cmp	al,'#'
	jne	name_modifiers_complete
	call	check_concatenation
	jc	run_recognizer
    name_modifiers_complete:
	test	rcx,rcx
	jnz	run_recognizer
	cmp	al,1Ah
	je	malformed_identifier
    run_recognizer:
	push	rsi rcx
	cmp	rsi,[line_end]
	je	recognize_final_symbol
	test	rcx,rcx
	jnz	recognize_final_symbol
	cmp	byte [rsi],'.'
	jne	recognize_final_symbol
	mov	rsi,rdi
	lodsd
	mov	rcx,rax
	mov	dl,SYMCLASS_EXPRESSION
	and	dh,not RECOGNIZE_DEFINITION
	call	recognize_symbol
	pop	rcx rsi
    dot_operator:
	inc	rsi
	xor	ecx,ecx
	call	move_to_next_symbol
	jc	ending_with_dot
	cmp	al,'#'
	je	name_concatenation_after_dot
	test	rcx,rcx
	jnz	ending_with_dot
	cmp	al,'.'
	je	multiple_dot_operator
    identify_name_after_dot:
	cmp	al,30h
	je	number_after_dot
	cmp	al,1Ah
	jne	ending_with_dot
	call	get_symbol_namespace
	xor	edi,edi
	jmp	valid_name
    name_concatenation_after_dot:
	call	check_concatenation
	jc	ending_with_dot
	cmp	al,'.'
	je	multiple_dot_operator
    number_after_dot:
	call	get_symbol_namespace
	mov	al,[rsi]
	xor	edi,edi
	jmp	name_concatenation
    recognize_final_symbol:
	mov	dl,[expected_class]
	mov	rsi,rdi
	lodsd
	mov	rcx,rax
	call	recognize_symbol
	pop	rcx rsi
    symbol_identified:
	clc
    identification_finished:
	retn
    ending_with_dot:
	mov	al,[expected_class]
	cmp	al,SYMCLASS_EXPRESSION
	jne	find_expected_class
	clc
	retn
    starting_question_mark:
	inc	rsi
	xor	ecx,ecx
	call	move_to_next_symbol
	jc	alone_question_mark
	cmp	al,'#'
	jne	symbol_after_question_mark
	call	check_concatenation
	jc	alone_question_mark
    symbol_after_question_mark:
	test	rcx,rcx
	jnz	alone_question_mark
	cmp	al,'?'
	je	repeated_question_mark
	cmp	[symbol_definition],0
	jne	no_forced_definition
	mov	[expected_class],SYMCLASS_EXPRESSION
	or	[recognizer_setting],RECOGNIZE_DEFINITION
    no_forced_definition:
	cmp	al,'.'
	je	starting_dot
	cmp	al,1Ah
	je	valid_starting_name
	cmp	al,30h
	je	concatenation_with_internal_number
    alone_question_mark:
	mov	dl,[expected_class]
	cmp	dl,SYMCLASS_INSTRUCTION
	je	return_interceptor_symbol
	cmp	dl,SYMCLASS_STRUCTURE
	je	return_label_interceptor_symbol
	mov	rax,[symbol_start]
	cmp	byte [rax],'?'
	jne	malformed_identifier
	mov	rsi,rax
	jmp	return_no_identifier
    return_label_interceptor_symbol:
	mov	rbx,[label_interceptor_symbol]
	jmp	return_special_symbol
    return_interceptor_symbol:
	mov	rbx,[interceptor_symbol]
    return_special_symbol:
	or	[symbol_independent],-1
	jmp	return_no_namespace
    repeated_question_mark:
	inc	rsi
	xor	ecx,ecx
	call	move_to_next_symbol
	jc	return_other_interceptor_symbol
	cmp	al,'#'
	jne	return_other_interceptor_symbol
	call	check_concatenation
	jnc	symbol_after_question_mark
    return_other_interceptor_symbol:
	cmp	[expected_class],SYMCLASS_INSTRUCTION
	jne	malformed_identifier
	mov	rbx,[other_interceptor_symbol]
	jmp	return_special_symbol
    multiple_dot_operator:
	mov	rbx,rdi
	xor	edi,edi
	jmp	starting_dot
    additional_dot:
	inc	rdi
    starting_dot:
	inc	rsi
	xor	ecx,ecx
	call	move_to_next_symbol
	jc	alone_dot
	cmp	al,'#'
	jne	symbol_after_starting_dot
	call	check_concatenation
	jc	alone_dot
    symbol_after_starting_dot:
	test	rcx,rcx
	jnz	alone_dot
	cmp	al,'.'
	je	additional_dot
	cmp	al,30h
	je	name_after_starting_dot
	cmp	al,1Ah
	jne	alone_dot
    name_after_starting_dot:
	test	rbx,rbx
	jnz	name_after_multiple_dot_operator
	call	get_base_label
	mov	rdi,rbx
	mov	al,[rsi]
	jmp	identify_name_after_dot
    name_after_multiple_dot_operator:
	test	rdx,rdx
	jz	parent_namespace_ready
	call	get_symbol_namespace
    parent_namespace_ready:
	call	synthesize_dot_label
	mov	rdi,rbx
	mov	al,[rsi]
	jmp	identify_name_after_dot
    alone_dot:
	test	rbx,rbx
	jz	identify_current_label
	test	rdx,rdx
	jz	malformed_identifier
	push	rcx
	call	get_symbol_namespace
	pop	rcx
	call	synthesize_dot_label
	jmp	get_label_symbol
    malformed_identifier:
	xor	ebx,ebx
	xor	edx,edx
	mov	rdi,[recognition_context.base_namespace]
	jmp	symbol_identified
    identify_current_label:
	call	get_base_label
	mov	rax,[local_namespace]
	test	rax,rax
	jz	get_label_symbol
	cmp	rdx,[rax+SymbolTree_Root.current_label]
	jne	get_label_symbol
	test	[rax+SymbolTree_Root.flags],NAMESPACE_LABEL_FORWARDING
	setnz	[symbol_independent]
    get_label_symbol:
	mov	rdi,rbx
	mov	al,[expected_class]
    find_expected_class:
	mov	[symbol_class],al
	mov	al,[symbol_definition]
	mov	[symbol_required],al
	mov	[symbol_expected],al
	mov	rbx,rdx
	call	scan_symbol_branch
	jnc	current_label_identified
	mov	[symbol_class],SYMCLASS_EXPRESSION
	or	[symbol_required],1
	or	[symbol_expected],1
	mov	rbx,rdx
	call	scan_symbol_branch
      current_label_identified:
	clc
	retn
    get_base_label:
	mov	rdx,[recognition_context.base_label]
	test	rdi,rdi
	jnz	synthesize_dot_label
	test	rdx,rdx
	jnz	current_label_ready
    synthesize_dot_label:
	push	rcx rsi
	mov	rsi,[identifier_workspace.memory_start]
	mov	rax,rdi
	mov	[rsi],eax
	mov	edx,FNV_OFFSET
	xor	ecx,ecx
      hash_dot_label:
	test	rax,rax
	jz	dot_label_synthesised
	xor	dl,al
	imul	edx,FNV_PRIME
	inc	rcx
	shr	eax,8
	jmp	hash_dot_label
      dot_label_synthesised:
	or	[name_volatile],1
	and	[name_token],0
	mov	[name_kind],NAME_NUMERIC
	mov	[symbol_class],SYMCLASS_EXPRESSION
	or	[symbol_required],1
	or	[symbol_expected],1
	test	rbx,rbx
	jnz	identify_dot_label
	mov	rbx,[recognition_context.base_namespace]
      identify_dot_label:
	call	scan_namespace
	pop	rsi rcx
      current_label_ready:
	mov	rbx,[rdx+SymbolTree_Foliage.root]
	retn
    starting_with_concatenation:
	xor	ecx,ecx
	call	check_concatenation
	jc	empty_concatenation
    name_concatenation:
	cmp	al,30h
	je	concatenation_with_internal_number
	cmp	al,1Ah
	jne	empty_concatenation
	test	rdi,rdi
	jz	starting_with_name
	inc	rsi
	lodsq
	push	rbx rsi
	mov	rbx,rax
    attach_to_name:
	mov	rsi,rdi
	mov	rdi,[identifier_workspace.memory_start]
	cmp	rsi,rdi
	jne	initial_concatenation
	lodsd
	add	rsi,rax
	mov	rdi,rsi
	jmp	get_precalculated_hashes
    initial_concatenation:
	test	rsi,rsi
	jz	initial_conversion
	mov	ecx,[rsi]
	add	rcx,4+8
	lea	rdx,[identifier_workspace]
	call	reserve_workspace
	lodsd
	stosd
	mov	rcx,rax
	rep	movsb
    get_precalculated_hashes:
	xchg	rbx,rsi
	mov	ecx,[rsi]
	mov	rax,[identifier_workspace.memory_start]
	add	[rax],ecx
	add	rcx,8
	lea	rdx,[identifier_workspace]
	call	reserve_workspace
	mov	ecx,[rbx]
	mov	edx,[rbx+4]
	lodsd
	lea	rbx,[rsi+rax]
    concatenation_hash:
	movzx	eax,byte [rsi]
	inc	rsi
	movzx	r8d,byte [rbp+rax]
	xor	ecx,eax
	xor	edx,r8d
	imul	ecx,FNV_PRIME
	imul	edx,FNV_PRIME
	stosb
	cmp	rsi,rbx
	jne	concatenation_hash
	mov	rax,rcx
	stosd
	mov	rax,rdx
	stosd
	pop	rsi rbx
	mov	rdi,[identifier_workspace.memory_start]
	or	[name_volatile],1
	and	[name_token],0
	xor	ecx,ecx
	jmp	identify_name
    initial_conversion:
	xor	eax,eax
	stosd
	mov	rsi,rdi
	mov	eax,FNV_OFFSET
	mov	[rsi],eax
	mov	[rsi+4],eax
	jmp	get_precalculated_hashes
    concatenation_with_internal_number:
	inc	rsi
	mov	rdx,rsi
	lodsd
	add	rsi,rax
	push	rbx rsi
	push	rdi
	call	convert_number_back
	pop	rdi
	mov	rbx,rdx
	jmp	attach_to_name
    empty_concatenation:
	test	rdi,rdi
	jnz	identify_name_with_empty_concatenation
	call	move_to_next_symbol
	jc	malformed_identifier
	cmp	al,'.'
	je	starting_dot
	cmp	al,'?'
	je	starting_question_mark
	jmp	malformed_identifier
    identify_name_with_empty_concatenation:
	mov	dh,[recognizer_setting]
	call	move_to_next_symbol
	jc	run_recognizer
	jmp	name_complete

detect_numeric_symbol:
; in:
;  rsi - name token in preprocessed line or in current embedded value
; out:
;  cf set when symbol starting with this token should be considered numeric
; preserves: rbx, rcx, rdx, rsi, rdi
	mov	rax,[rsi+1]
	mov	al,[rax+4]
	cmp	al,'$'
	je	detect_pascal_hexadecimal
	sub	al,'0'
	cmp	al,10
	jb	numeric_symbol_detected
      not_a_numeric_symbol:
	clc
	retn
      detect_pascal_hexadecimal:
	mov	rax,[rsi+1]
	cmp	dword [rax],2
	jb	not_a_numeric_symbol
	movzx	eax,byte [rax+4+1]
	mov	al,[rbp+rax]
	sub	al,'0'
	cmp	al,10
	jb	numeric_symbol_detected
	sub	al,'a'-'0'
	jc	not_a_numeric_symbol
	cmp	al,16-10
	jae	not_a_numeric_symbol
      numeric_symbol_detected:
	stc
	retn

check_concatenation:
; in:
;  rsi - concatenation character in preprocessed line or in current embedded value
;  ecx = number of whitespace tokens encountered immediately before current position
; out:
;  cf set when there is no concatenation applicable to previous symbol
;  rsi = pointer advanced past the processed operator and the whitespace that follows it
;  ecx = number of whitespace tokens encountered immediately before the new position
;  when cf = 0:
;   rsi - symbol that follows concatenation operator
;   al = initial byte of symbol following concatenation operator
; preserves: rbx, rdx, rdi
	test	rcx,rcx
	jnz	no_concatenation
	inc	rsi
	call	move_to_next_symbol
	jc	no_concatenation
	cmp	al,'#'
	je	check_concatenation
	test	rcx,rcx
	jnz	no_concatenation
      ; clc
	retn
    no_concatenation:
	stc
	retn

get_literal:
; in:
;  rsi - token in preprocessed line or in current embedded value, past any initial concatenation characters
; out:
;  al = type of value
;  rsi = pointer advanced past the processed literal and the whitespace that follows it
;  ecx = number of whitespace tokens encountered immediately before the new position
;  when al = 22h:
;   rdx - 32-bit length followed by string data
;  when al = 30h:
;   rdx - 32-bit length followed by numeric data, null when invalid number
;  when al = 2Eh:
;   rdx - FloatData, null when invalid number
;  when al is any other value, it is a simple special character, and rdx is zero
	xor	ecx,ecx
	mov	al,[rsi]
	cmp	al,1Ah
	je	get_literal_number
	cmp	al,22h
	je	get_literal_string
	cmp	al,27h
	je	missing_end_quote
	cmp	al,30h
	je	get_internal_number
	inc	rsi
	mov	dl,al
	call	move_to_next_symbol
	mov	al,dl
	xor	edx,edx
	retn
    get_literal_number:
	mov	rdx,[rsi+1]
	add	rsi,9
    check_for_more_parts_of_number:
	call	move_to_next_symbol
	jc	number_ready_for_conversion
	test	rcx,rcx
	jnz	check_for_number_concatenation
	cmp	al,'.'
	je	get_literal_float
    check_for_number_concatenation:
	cmp	al,'#'
	jne	number_ready_for_conversion
	call	check_concatenation
	jc	number_ready_for_conversion
    number_concatenation:
	cmp	al,30h
	je	attach_internal_number_to_number
	cmp	al,'.'
	je	get_literal_float
	cmp	al,1Ah
	jne	number_ready_for_conversion
    attach_name_to_number:
	mov	rbx,[rsi+1]
	add	rsi,9
	push	rsi
    attach_to_number:
	mov	rsi,rdx
	mov	rdi,[identifier_workspace.memory_start]
	cmp	rsi,rdi
	jne	initial_concatenation_of_number
	lodsd
	add	rsi,rax
	mov	rdi,rsi
	jmp	attach_segment_of_number
    initial_concatenation_of_number:
	mov	ecx,[rsi]
	add	rcx,4
	lea	rdx,[identifier_workspace]
	call	reserve_workspace
	lodsd
	stosd
	mov	rcx,rax
	rep	movsb
    attach_segment_of_number:
	mov	rsi,rbx
	mov	ecx,[rsi]
	mov	rax,[identifier_workspace.memory_start]
	add	[rax],ecx
	lea	rdx,[identifier_workspace]
	call	reserve_workspace
	lodsd
	mov	rcx,rax
	rep	movsb
	pop	rsi
	mov	rdx,[identifier_workspace.memory_start]
	jmp	check_for_more_parts_of_number
    attach_internal_number_to_number:
	mov	rbx,rdx
	inc	rsi
	mov	rdx,rsi
	lodsd
	add	rsi,rax
	push	rsi
	push	rbx
	call	convert_number_back
	mov	rbx,rdx
	pop	rdx
	jmp	attach_to_number
    number_ready_for_conversion:
	push	rcx
	call	convert_number
	pop	rcx
	jc	get_literal_float
	mov	al,30h
	retn
    missing_end_quote:
	lea	rdx,[_missing_end_quote]
	call	register_error
    get_literal_string:
	mov	rdx,[rsi+1]
	add	rsi,9
	call	move_to_next_symbol
	mov	al,22h
	retn
    get_internal_number:
	lea	rdx,[rsi+1]
	mov	eax,[rdx]
	lea	rsi,[rsi+1+4+rax]
	call	move_to_next_symbol
	jc	internal_number_ready
	test	rcx,rcx
	jnz	check_for_internal_number_concatenation
	cmp	al,'.'
	je	convert_internal_number_back
    check_for_internal_number_concatenation:
	cmp	al,'#'
	jne	internal_number_ready
	call	check_concatenation
	jc	internal_number_ready
	cmp	al,1Ah
	je	convert_internal_number_back
	cmp	al,30h
	jne	internal_number_ready
    convert_internal_number_back:
	push	rsi
	call	convert_number_back
	mov	rsi,rdx
	mov	ecx,[rsi]
	add	rcx,4
	mov	rdi,[identifier_workspace.memory_start]
	lea	rdx,[identifier_workspace]
	call	reserve_workspace
	lodsd
	stosd
	mov	rcx,rax
	rep	movsb
	pop	rsi
	mov	rdx,[identifier_workspace.memory_start]
	mov	al,[rsi]
	jmp	number_concatenation
    internal_number_ready:
	mov	al,30h
	retn
    get_literal_float:
	xor	eax,eax
	mov	[zero_digits],eax
	mov	[decimal_places],eax
	mov	[literal_exponent],eax
	mov	[literal_exponent_sign],al
	mov	[literal_fractional_part],al
	mov	[waiting_for_digit],al
	mov	[float_literal_status],al
	push	rsi rcx
	mov	rbx,rdx
	call	start_decimal_converter
	lea	rsi,[rbx+4]
	mov	ecx,[rbx]
    get_float_digit:
	lodsb
	cmp	al,27h
	je	skip_float_digit
	cmp	al,'_'
	je	skip_float_digit
	cmp	al,'9'
	ja	float_nondigit
	sub	al,'0'
	jz	float_digit_zero
	jc	float_nondigit
	test	[float_literal_status],1
	jnz	reject_float_digit
	inc	[decimal_places]
	push	rsi rcx
	xor	r11d,r11d
	mov	ecx,[zero_digits]
	mov	[zero_digits],r11d
	call	convert_decimal_digit
	pop	rcx rsi
	and	[waiting_for_digit],0
      skip_float_digit:
	loop	get_float_digit
	jmp	float_digits_ok
      float_digit_zero:
	test	[float_literal_status],1
	jnz	reject_float_digit
	inc	[decimal_places]
	inc	[zero_digits]
	and	[waiting_for_digit],0
	loop	get_float_digit
      float_digits_ok:
	pop	rcx rsi
	call	move_to_next_symbol
	jc	no_more_tokens_in_float
	cmp	al,'.'
	je	decimal_point
	cmp	al,'#'
	jne	no_more_tokens_in_float
	call	check_concatenation
	jc	no_more_tokens_in_float
	jmp	next_token_in_float
    decimal_point:
	test	rcx,rcx
	jnz	no_more_tokens_in_float
	mov	al,[literal_fractional_part]
	or	al,[literal_exponent_sign]
	jz	decimal_point_allowed
	or	[float_literal_status],-1
    decimal_point_allowed:
	or	[literal_fractional_part],1
	or	[waiting_for_digit],1
	and	[decimal_places],0
    get_following_digits:
	inc	rsi
	xor	ecx,ecx
	call	move_to_adjacent_symbol
	jc	invalid_float_value
    next_token_in_float:
	cmp	al,1Ah
	je	next_digits_section
	cmp	al,30h
	je	internal_number_as_digits
    no_more_tokens_in_float:
	cmp	[waiting_for_digit],0
	jne	invalid_float_value
	cmp	[float_literal_status],-1
	je	invalid_float_value
	call	finish_decimal_conversion
	push	rsi rcx
	mov	rsi,rdi
	xor	ecx,ecx
	cmp	[literal_fractional_part],0
	je	float_decimal_places_ok
	mov	ecx,[decimal_places]
      float_decimal_places_ok:
	mov	r10d,[zero_digits]
	sub	rcx,r10
	neg	ecx
	add	ecx,[literal_exponent]
	jo	float_conversion_failed
	call	multiply_float_by_power_of_ten
	test	[rdi+FloatData.attributes],FLOAT_INFINITE or FLOAT_INDETERMINATE or FLOAT_UNDERFLOW
	jnz	float_conversion_failed
	mov	rdx,rdi
	pop	rcx rsi
	mov	al,2Eh
	retn
    float_conversion_failed:
	pop	rcx rsi
    invalid_float_value:
	xor	edx,edx
	mov	al,2Eh
	retn
    next_digits_section:
	inc	rsi
	lodsq
	xor	ecx,ecx
	push	rsi rcx
	mov	rsi,rax
	lodsd
	mov	rcx,rax
	cmp	[literal_exponent_sign],0
	jne	get_exponent_digit
	jmp	get_float_digit
    internal_number_as_digits:
	inc	rsi
	mov	rdx,rsi
	lodsd
	add	rsi,rax
	xor	ecx,ecx
	push	rsi rcx
	call	convert_number_back
	mov	rsi,rdx
	lodsd
	mov	rcx,rax
	cmp	[literal_exponent_sign],0
	jne	get_exponent_digit
	jmp	get_float_digit
    get_literal_exponent:
	mov	al,[literal_exponent_sign]
	mov	[literal_exponent_sign],1
	test	al,al
	jnz	reject_exponent_digit
	or	[waiting_for_digit],1
	loop	get_exponent_digit
	pop	rcx rsi
	call	move_to_adjacent_symbol
	jc	invalid_float_value
	cmp	al,1Ah
	je	next_digits_section
	cmp	al,30h
	je	internal_number_as_digits
	cmp	al,'+'
	je	get_following_digits
	cmp	al,'-'
	jne	invalid_float_value
	neg	[literal_exponent_sign]
	jmp	get_following_digits
    get_exponent_digit:
	xor	eax,eax
	lodsb
	cmp	al,27h
	je	skip_exponent_digit
	cmp	al,'_'
	je	skip_exponent_digit
	sub	al,'0'
	jc	reject_exponent_digit
	cmp	al,10
	jae	reject_exponent_digit
	test	[float_literal_status],1
	jnz	reject_exponent_digit
	mov	edx,[literal_exponent]
	imul	edx,10
	jo	reject_exponent_digit
	cmp	[literal_exponent_sign],0
	jnl	exponent_digit_ok
	neg	eax
      exponent_digit_ok:
	add	edx,eax
	jo	reject_exponent_digit
	mov	[literal_exponent],edx
	and	[waiting_for_digit],0
      skip_exponent_digit:
	loop	get_exponent_digit
	jmp	float_digits_ok
      reject_exponent_digit:
	or	[float_literal_status],-1
	jmp	skip_exponent_digit
    float_nondigit:
	cmp	[waiting_for_digit],0
	jne	reject_float_digit
	movzx	eax,byte [rsi-1]
	mov	al,[rbp+rax]
	cmp	al,'e'
	je	get_literal_exponent
	cmp	al,'f'
	jne	reject_float_digit
	or	[float_literal_status],1
	jmp	skip_float_digit
      reject_float_digit:
	or	[float_literal_status],-1
	jmp	skip_float_digit
    move_to_adjacent_symbol:
	call	move_to_next_symbol
	jc	adjacent_symbol_ok
	cmp	al,'#'
	je	check_concatenation
	neg	ecx
      adjacent_symbol_ok:
	retn

skip_literal:
; in:
;  rsi - token in preprocessed line or in current embedded value, past any initial concatenation characters
; out:
;  rsi = pointer advanced past the processed literal and the whitespace that follows it
;  ecx = number of whitespace tokens encountered immediately before the new position
	xor	ecx,ecx
	mov	al,[rsi]
	cmp	al,1Ah
	je	skip_literal_number
	cmp	al,22h
	je	skip_literal_string
	cmp	al,27h
	je	skip_literal_string
	cmp	al,30h
	je	skip_internal_number
	inc	rsi
	call	move_to_next_symbol
	retn
    skip_literal_string:
	add	rsi,9
	call	move_to_next_symbol
	retn
    skip_literal_number:
	xor	dh,dh
	inc	rsi
	lodsq
	mov	dl,[rax+4]
	cmp	dl,'0'
	jb	skip_number_segments
	cmp	dl,'9'
	ja	skip_number_segments
	or	dh,1
    check_for_possible_exponent:
	mov	ecx,[rax]
	mov	dl,[rax+4+rcx-1]
	cmp	dl,'e'
	je	possible_exponent
	cmp	dl,'E'
	jne	skip_number_segments
    possible_exponent:
	or	dh,2
	jmp	skip_number_segments
    skip_internal_number:
	inc	rsi
	lodsd
	add	rsi,rax
	mov	dh,1
    skip_number_segments:
	xor	ecx,ecx
	call	move_to_next_symbol
	jc	literal_symbol_skipped
	cmp	al,'#'
	je	check_literal_concatenation
	test	rcx,rcx
	jnz	literal_symbol_skipped
	cmp	al,'.'
	jne	check_for_exponent
    skip_decimal_point:
	inc	rsi
	xor	ecx,ecx
	call	move_to_next_symbol
	jc	literal_symbol_skipped
	cmp	al,'#'
	je	check_literal_concatenation
	test	rcx,rcx
	jnz	literal_symbol_skipped
    skip_attached_segment:
	cmp	al,'.'
	je	skip_decimal_point
	cmp	al,30h
	je	skip_attached_internal_number
	cmp	al,1Ah
	jne	check_for_exponent
    skip_attached_number:
	inc	rsi
	lodsq
	test	dh,1
	jnz	check_for_possible_exponent
	jmp	skip_number_segments
    skip_attached_internal_number:
	inc	rsi
	lodsd
	add	rsi,rax
	and	dh,not 2
	jmp	skip_number_segments
    check_for_exponent:
	cmp	dh,1+2
	jne	literal_symbol_skipped
	cmp	al,'+'
	je	skip_exponent
	cmp	al,'-'
	jne	literal_symbol_skipped
    skip_exponent:
	xor	dh,dh
	jmp	skip_decimal_point
    check_literal_concatenation:
	call	check_concatenation
	jnc	skip_attached_segment
    literal_symbol_skipped:
	retn

get_processed_value:
; in:
;  rsi = pointer into preprocessed line or current embedded value
; out:
;  cf set when there were no more symbols on the line
;  when cf = 0:
;   al = type of value
;   rsi = pointer advanced past the processed element and the whitespace that follows it within the boundaries of current embedded value or preprocessed line
;   ecx = number of whitespace tokens encountered immediately before the new position
;   when al = 1Ah:
;    rbx - SymbolTree_Leaf, null when malformed identifier
;    rdx - ValueDefinition, null when symbol with no valid value
;    additional variables set as by identify_symbol
;   when al = 22h:
;    rdx - 32-bit length followed by string data
;   when al = 30h:
;    rdx - 32-bit length followed by numeric data, null when invalid number
;   when al = 2Eh:
;    rdx - FloatData, null when invalid number
;   when al is any other value, it is a simple special character, and rdx is zero
; note:
;  to detect whitespace between two consecutive symbols, warp_to_next_symbol should be called after this function,
;  since it may further increase ecx when there is additional whitespace outside of current embedded value
;  when [use_raw_values] flag is set, this function is identical to get_raw_value
	call	get_raw_value
	jc	no_more_values
	cmp	al,1Ah
	jne	value_ok
	test	rdx,rdx
	jz	value_ok
	cmp	[rdx+ValueDefinition.type],VALTYPE_SYMBOLIC
	je	symbolic_value
    value_ok:
	clc
	retn
    symbolic_value:
	cmp	[use_raw_values],0
	jne	value_ok
	mov	eax,[current_pass]
	mov	[rbx+SymbolTree_Leaf.last_use_pass],eax
	test	[rbx+SymbolTree_Leaf.flags],SYM_VARIABLE
	jnz	no_infinite_regress
	test	[rdx+ValueDefinition.flags],VAL_IN_USE
	jz	no_infinite_regress
	push	rdx
	lea	rdx,[_symbolic_self_reference]
	call	register_error
	pop	rdx
	retn
    no_infinite_regress:
	call	embed_symbolic_value
	jmp	get_processed_value

get_raw_value:
; same as get_processed_value, but it does not expand symbolic value and returns it just like any other
	call	warp_to_next_symbol
	jc	no_more_values
	and	[symbol_definition],0
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	get_raw_value
	test	rdi,rdi
	jz	literal_value
	mov	rdi,rdx
	test	rbx,rbx
	jz	invalid_symbol_value
	call	get_available_value
	jc	invalid_symbol_value
	mov	al,1Ah
	clc
	retn
    invalid_symbol_value:
	xor	edx,edx
	mov	al,1Ah
	clc
	retn
    literal_value:
	call	get_literal
	clc
	retn
    no_more_values:
       ; stc
	retn
