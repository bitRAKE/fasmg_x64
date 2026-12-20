; Compiled CALM statements start with a dword source line and a
; qword handler. Symbol references are pointers. Jumps and references
; into the literal buffer use offsets so the buffers can move.

struct CompiledMacroHeader
	shared_namespace dq ?
	literals_offset dd ?
	label_argument_leaf dq ?
	label_argument_contextless db ?
	reserved db ?
	reserved2 dw ?
ends

struct CompiledMacroArgument
	symbol_leaf dq ?
	contextless db ?
	reserved db ?
	reserved2 dw ?
	default_value_length dd ?
	default_value_offset dd ?
ends

struct UnresolvedJump
	offset dd ?
	entry_length dd ?
      ; source_context SourceContext
ends

struct MatchedExcerpt
	data_start dq ?
	data_end dq ?
	recognition_context dq ?
	symbol_leaf dq ?
	matcher dq ?
ends

BOOL_NEG = -1
BOOL_AND = -2
BOOL_OR = -3

define_calm_instruction:
	mov	dl,DBLOCK_CALMINSTRUCTION
	mov	ecx,sizeof.MacroData
	call	add_directive_block
	mov	rdx,[rbx+SymbolTree_Leaf.branch]
	call	get_symbol_namespace
	mov	[alm_namespace],rbx
	or	[assembly_mode],AMODE_CALM_DEFINITION
	mov	[calm_definition_active],0
	test	[assembly_mode],AMODE_SKIP
	jnz	assembly_line
	test	[assembly_mode],AMODE_DEFINITION
	jnz	add_line_to_macro
	mov	rax,[calm_code_buffer.memory_start]
	mov	[calm_code_cursor],rax
	mov	rax,[calm_literals_buffer.memory_start]
	mov	[calm_literals_cursor],rax
	mov	rax,[calm_auxiliary_buffer.memory_start]
	mov	[calm_auxiliary_cursor],rax
	call	move_to_next_symbol
	jc	missing_argument
	cmp	al,'('
	je	calm_labeled_instruction
	and	[argument_start],0
	mov	dl,SYMCLASS_INSTRUCTION
    get_calm_instruction_identifier:
	call	get_macro_definition_symbol
	jc	invalid_identifier
	push	rsi
	mov	rax,rbx
	mov	rcx,[alm_namespace]
	call	get_local_anchor
	call	get_symbol_namespace
	or	[rbx+SymbolTree_Root.flags],NAMESPACE_CALM
	mov	[new_local_namespace],rbx
	pop	rsi
	mov	rdi,[calm_code_buffer.memory_start]
	mov	[rdi+CompiledMacroHeader.shared_namespace],rbx
	or	[symbol_definition],1
	mov	rbx,[argument_start]
	test	rbx,rbx
	jz	calm_instruction_label_argument_ok
	push	rsi rdi
	mov	rsi,rbx
	cmp	byte [rsi],'&'
	sete	al
	mov	[rdi+CompiledMacroHeader.label_argument_contextless],al
	jne	calm_instruction_label_prefix_ok
	inc	rsi
    calm_instruction_label_prefix_ok:
	mov	dl,SYMCLASS_EXPRESSION
	mov	rbx,[new_local_namespace]
	call	identify_symbol_in_namespace
	mov	rax,rsi
	pop	rdi rsi
	jc	invalid_argument
	test	rbx,rbx
	jz	invalid_argument
	cmp	byte [rax],')'
	jne	invalid_argument
	call	update_value_definition
	push	rsi rdi
	mov	[value_type],VALTYPE_RESERVED
	xor	ecx,ecx
	call	assign_value
	pop	rdi rsi
    calm_instruction_label_argument_ok:
	mov	[rdi+CompiledMacroHeader.label_argument_leaf],rbx
	add	rdi,sizeof.CompiledMacroHeader
    calm_instruction_argument_declaration:
	call	move_to_next_symbol
	jc	calm_instruction_arguments_declared
	cmp	al,'&'
	sete	al
	mov	[contextless_processing],al
	jne	calm_instruction_argument_name
	inc	rsi
    calm_instruction_argument_name:
	mov	dl,SYMCLASS_EXPRESSION
	push	rdi
	mov	rbx,[new_local_namespace]
	call	identify_symbol_in_namespace
	pop	rdi
	jc	invalid_argument
	test	rbx,rbx
	jz	invalid_argument
	lea	rdx,[calm_code_buffer]
	mov	ecx,sizeof.CompiledMacroArgument+8
	call	reserve_workspace
	mov	[rdi+CompiledMacroArgument.symbol_leaf],rbx
	mov	al,[contextless_processing]
	mov	[rdi+CompiledMacroArgument.contextless],al
	call	update_value_definition
	test	rdx,rdx
	jz	calm_instruction_argument_prepared
	push	rsi rdi
	mov	[value_type],VALTYPE_RESERVED
	xor	ecx,ecx
	call	assign_value
	pop	rdi rsi
	xor	edx,edx
      calm_instruction_argument_prepared:
	call	move_to_next_symbol
	jc	calm_instruction_argument_ready
	cmp	al,':'
	je	calm_instruction_argument_default_value
	cmp	al,'='
	je	calm_instruction_argument_default_value
	cmp	al,'*'
	jne	calm_instruction_argument_ready
	dec	rdx
	inc	rsi
    calm_instruction_argument_ready:
	mov	[rdi+CompiledMacroArgument.default_value_length],edx
	add	rdi,sizeof.CompiledMacroArgument
	call	move_to_next_symbol
	jc	calm_instruction_arguments_declared
	inc	rsi
	cmp	al,'&'
	je	calm_instruction_greedy_argument
	cmp	al,','
	jne	invalid_argument
	call	move_to_next_symbol
	jc	invalid_argument
	jmp	calm_instruction_argument_declaration
    calm_instruction_argument_default_value:
	inc	rsi
	mov	[calm_code_cursor],rdi
	lea	rdx,[calm_literals_buffer]
	mov	rdi,[calm_literals_cursor]
	mov	rcx,[line_end]
	sub	rcx,rsi
	add	rcx,1+sizeof.RecognitionContext
	call	reserve_workspace
	mov	[calm_literals_cursor],rdi
	call	move_to_next_symbol
	jc	calm_plain_default_value
	cmp	al,'<'
	je	calm_enclosed_default_value
    calm_plain_default_value:
	mov	dl,','
	xor	dh,dh
	mov	[breakpoint_token],'&'
	call	extract_piece_of_line
	jmp	calm_default_value_ready
    calm_enclosed_default_value:
	inc	rsi
	mov	dl,'>'
	mov	dh,'<'
	mov	[breakpoint_token],0
	call	extract_piece_of_line
	cmp	al,'>'
	jne	invalid_argument
	inc	rsi
    calm_default_value_ready:
	mov	rdx,rdi
	mov	rdi,[calm_literals_cursor]
	mov	[calm_literals_cursor],rdx
	mov	rax,rdi
	sub	rdx,rdi
	sub	rax,[calm_literals_buffer.memory_start]
	mov	rdi,[calm_code_cursor]
	mov	[rdi+CompiledMacroArgument.default_value_offset],eax
	jmp	calm_instruction_argument_ready
    calm_instruction_greedy_argument:
	assert	CompiledMacroArgument.symbol_leaf = 0
	or	rax,-1
	stosq
	jmp	call_instruction_begin_code
    calm_labeled_instruction:
	inc	rsi
	call	move_to_next_symbol
	jc	missing_argument
	mov	[argument_start],rsi
	mov	rdi,[expression_workspace.memory_start]
	mov	dl,')'
	xor	dh,dh
	mov	[breakpoint_token],dh
	call	cut_piece_of_line
	cmp	al,')'
	jne	invalid_argument
	inc	rsi
	mov	dl,SYMCLASS_STRUCTURE
	jmp	get_calm_instruction_identifier
    calm_instruction_arguments_declared:
	assert	CompiledMacroArgument.symbol_leaf = 0
	xor	eax,eax
	stosq
    call_instruction_begin_code:
	mov	[calm_code_cursor],rdi
	mov	rax,[new_local_namespace]
	mov	[current_context.base_namespace],rax
	and	[calm_line_number],0
	mov	[calm_definition_active],1
	jmp	instruction_assembled

assemble_alm_instruction:
	or	[alm_statement],1
	mov	rbx,[source_context]
	mov	eax,[rbx+SourceContext.number_of_entries]
	dec	rax
	imul	eax,sizeof.SourceEntry
	test	[rbx+sizeof.SourceContext+rax+SourceEntry.flags],SRCF_ALM_STATEMENT
	jnz	identify_alm_instruction
	inc	[calm_line_number]
    identify_alm_instruction:
	call	move_to_next_symbol
	jc	empty_line
	call	get_alm_identifier
	jc	unrecognized_alm_instruction
	mov	dl,SYMCLASS_INSTRUCTION
	call	identify_alm_symbol
	jc	alm_label
	call	get_available_value
	jc	alm_label
	test	[rdx+ValueDefinition.flags],VAL_UNCONDITIONAL
	jnz	execute_alm_instruction
	test	[assembly_mode],AMODE_SKIP
	jnz	assembly_line
	test	[assembly_mode],AMODE_DEFINITION
	jnz	add_line_to_macro
    execute_alm_instruction:
	cmp	[rdx+ValueDefinition.type],VALTYPE_CALM
	je	launch_calm
	cmp	[rdx+ValueDefinition.type],VALTYPE_SYMBOLIC
	je	use_macro
	cmp	[rdx+ValueDefinition.type],VALTYPE_NATIVE_COMMAND
	jne	unrecognized_alm_instruction
	jmp	[rdx+ValueDefinition.value]
    alm_label:
	call	move_to_next_symbol
	jc	unrecognized_alm_instruction
	cmp	al,':'
	jne	unrecognized_alm_instruction
	inc	rsi
	test	[assembly_mode],AMODE_SKIP
	jnz	identify_alm_instruction
	test	[assembly_mode],AMODE_DEFINITION
	jnz	add_label_to_macro
	call	identify_calm_location
	jc	unrecognized_alm_instruction
	call	create_constant_value_definition
	test	rdx,rdx
	jz	assembly_line
	mov	[rdx+ValueDefinition.type],VALTYPE_PLAIN
	mov	rax,[calm_code_cursor]
	sub	rax,[calm_code_buffer.memory_start]
	mov	[rdx+ValueDefinition.value],rax
	mov	eax,[current_pass]
	mov	[rdx+ValueDefinition.pass],eax
	jmp	identify_alm_instruction
    unrecognized_alm_instruction:
	test	[assembly_mode],AMODE_SKIP
	jnz	assembly_line
	test	[assembly_mode],AMODE_DEFINITION
	jnz	add_line_to_macro
	lea	rdx,[_unexpected_instruction]
	call	register_error
	jmp	assembly_line
    get_alm_identifier:
	xor	ecx,ecx
	call	move_to_next_symbol
	jc	malformed_alm_identifier
	cmp	al,1Ah
	je	alm_plain_name
	cmp	al,30h
	je	alm_numeric_name
	cmp	al,'#'
	jne	malformed_alm_identifier
	call	check_concatenation
	jnc	get_alm_identifier
      malformed_alm_identifier:
	stc
	retn
      alm_plain_name:
	inc	rsi
	lodsq
	mov	rbx,rax
	mov	ecx,[rbx]
	mov	eax,[rbx+4+rcx]
	mov	[case_sensitive_hash],eax
	mov	eax,[rbx+4+rcx+4]
	mov	[case_insensitive_hash],eax
      alm_check_for_concatenation:
	xor	ecx,ecx
	call	move_to_next_symbol
	jc	alm_identifier_ok
	cmp	al,'#'
	jne	alm_identifier_ok
	call	check_concatenation
	jc	alm_identifier_ok
	call	move_to_next_symbol
	jc	alm_identifier_ok
	cmp	al,1Ah
	je	alm_concatenation
	cmp	al,30h
	je	alm_concatenation
      alm_identifier_ok:
	mov	[symbol_data],rbx
	cmp	rbx,[assembly_workspace.memory_start]
	je	alm_identifier_volatile
	mov	[name_volatile],0
	clc
	retn
      alm_identifier_volatile:
	sub	rdi,rbx
	sub	rdi,4
	mov	[rbx],edi
	mov	[name_volatile],1
	clc
	retn
      alm_concatenation:
	lea	rdx,[assembly_workspace]
	cmp	rbx,[rdx+Workspace.memory_start]
	je	alm_name_segment
	mov	rdi,[rdx+Workspace.memory_start]
	add	rdi,4
	mov	ecx,[rbx]
	call	reserve_workspace
	xchg	rbx,rsi
	lodsd
	mov	rcx,rax
	rep	movsb
	mov	rsi,rbx
	mov	rbx,[rdx+Workspace.memory_start]
      alm_name_segment:
	lodsb
	cmp	al,30h
	je	alm_attach_numeric_segment
	lodsq
	push	rbx rsi
      alm_append_name:
	mov	rsi,rax
	mov	ecx,[rsi]
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	lodsd
	lea	rbx,[rsi+rax]
	mov	ecx,[case_sensitive_hash]
	mov	edx,[case_insensitive_hash]
      alm_name_hash:
	movzx	eax,byte [rsi]
	inc	rsi
	movzx	r8d,byte [rbp+rax]
	xor	ecx,eax
	xor	edx,r8d
	imul	ecx,FNV_PRIME
	imul	edx,FNV_PRIME
	stosb
	cmp	rsi,rbx
	jne	alm_name_hash
	mov	[case_sensitive_hash],ecx
	mov	[case_insensitive_hash],edx
	pop	rsi rbx
	jmp	alm_check_for_concatenation
      alm_numeric_name:
	inc	rsi
	mov	rbx,[assembly_workspace.memory_start]
	lea	rdi,[rbx+4]
	mov	eax,FNV_OFFSET
	mov	[case_sensitive_hash],eax
	mov	[case_insensitive_hash],eax
      alm_attach_numeric_segment:
	mov	rdx,rsi
	mov	ecx,[rdx]
	lea	rsi,[rsi+4+rcx]
	push	rbx rsi
	push	rdi
	call	convert_number_back
	pop	rdi
	mov	rax,rdx
	jmp	alm_append_name
    identify_alm_symbol:
	mov	[symbol_class],dl
	push	rsi
	mov	rsi,[symbol_data]
	lodsd
	mov	rcx,rax
	mov	edx,[case_insensitive_hash]
	mov	rbx,[alm_namespace]
	mov	[name_kind],NAME_CASEINSENSITIVE
	and	[name_token],0
	and	[symbol_required],0
	and	[symbol_expected],0
	call	scan_namespace
	pop	rsi
	retn
    identify_calm_location:
	mov	[symbol_class],SYMCLASS_CALM_LOCATION
	push	rsi
	mov	rsi,[symbol_data]
	lodsd
	mov	rcx,rax
	mov	edx,[case_sensitive_hash]
	mov	rbx,[current_context.base_namespace]
	and	[name_kind],0
	and	[name_token],0
	or	[symbol_required],1
	or	[symbol_expected],1
	call	scan_namespace
	pop	rsi
	retn

alm_jyes:
	lea	r10,[calm_jyes]
	mov	[value],r10
	jmp	assemble_alm_jump
alm_jno:
	lea	r10,[calm_jno]
	mov	[value],r10
	jmp	assemble_alm_jump
alm_jump:
	lea	r10,[calm_jump]
	mov	[value],r10
    assemble_alm_jump:
	test	[assembly_mode],AMODE_CALM_DEFINITION
	jz	unexpected_instruction
	call	move_to_next_symbol
	jc	missing_argument
	call	get_alm_identifier
	jc	invalid_argument
	call	identify_calm_location
	jc	invalid_argument
	mov	rdx,[rbx+SymbolTree_Leaf.definition]
	test	rdx,rdx
	jz	alm_unresolved_jump
	mov	eax,[rdx+ValueDefinition.pass]
	cmp	eax,[current_pass]
	jne	alm_unresolved_jump
	mov	rbx,[rdx+ValueDefinition.value]
    emit_calm_jump:
	mov	rdi,[calm_code_cursor]
	lea	rdx,[calm_code_buffer]
	mov	ecx,12+8
	call	reserve_workspace
	mov	eax,[calm_line_number]
	stosd
	mov	rax,[value]
	stosq
	mov	rax,rbx
	stosq
	mov	[calm_code_cursor],rdi
	jmp	instruction_assembled
    alm_unresolved_jump:
	push	rsi
	lea	rdx,[calm_auxiliary_buffer]
	mov	rdi,[calm_auxiliary_cursor]
	mov	rsi,[source_context]
	mov	ecx,[rsi+SourceContext.number_of_entries]
	imul	ecx,sizeof.SourceEntry
	add	rcx,sizeof.SourceContext
	add	rcx,sizeof.UnresolvedJump
	call	reserve_workspace
	mov	[calm_auxiliary_cursor],rdi
	mov	rax,[calm_code_cursor]
	add	rax,12
	sub	rax,[calm_code_buffer.memory_start]
	mov	[rdi+UnresolvedJump.offset],eax
	add	rdi,sizeof.UnresolvedJump
	call	clone_source_context
	mov	rcx,rdi
	mov	rdi,[calm_auxiliary_cursor]
	mov	[calm_auxiliary_cursor],rcx
	sub	rcx,rdi
	mov	[rdi+UnresolvedJump.entry_length],ecx
	pop	rsi
	jmp	emit_calm_jump

alm_end:
	test	[assembly_mode],AMODE_CALM_DEFINITION
	jz	unexpected_unconditional_alm_instruction
	call	move_to_next_symbol
	jc	finish_calm_definition
	call	get_alm_identifier
	jc	invalid_argument
	mov	dl,SYMCLASS_STRUCTURE
	call	identify_alm_symbol
	jc	invalid_argument
	mov	rdx,[rbx+SymbolTree_Leaf.definition]
	cmp	[rdx+ValueDefinition.type],VALTYPE_NATIVE_COMMAND
	jne	invalid_argument
	lea	r10,[alm_end]
	cmp	[rdx+ValueDefinition.value],r10
	jne	invalid_argument
    finish_calm_definition:
	mov	dl,DBLOCK_CALMINSTRUCTION
	call	find_directive_block
	jc	unexpected_unconditional_alm_instruction
	call	close_directive_block
	and	[assembly_mode],not AMODE_CALM_DEFINITION
	test	[assembly_mode],AMODE_DEFINITION
	jnz	add_line_to_macro
	cmp	[calm_definition_active],0
	je	instruction_assembled
	push	rsi
	mov	rsi,[calm_auxiliary_buffer.memory_start]
    resolve_calm_jumps:
	cmp	rsi,[calm_auxiliary_cursor]
	je	calm_jumps_resolved
	mov	eax,[rsi+UnresolvedJump.offset]
	add	rax,[calm_code_buffer.memory_start]
	mov	rbx,[rax]
	mov	rdx,[rbx+SymbolTree_Leaf.definition]
	test	rdx,rdx
	jz	unresolvable_calm_jump
	mov	ecx,[rdx+ValueDefinition.pass]
	cmp	ecx,[current_pass]
	jne	unresolvable_calm_jump
	mov	rbx,[rdx+ValueDefinition.value]
	mov	[rax],rbx
    resolve_next_calm_jump:
	mov	r10d,[rsi+UnresolvedJump.entry_length]
	add	rsi,r10
	jmp	resolve_calm_jumps
    unresolvable_calm_jump:
	mov	rdx,[calm_code_cursor]
	sub	rdx,[calm_code_buffer.memory_start]
	mov	[rax],rdx
	add	rsi,sizeof.UnresolvedJump
	lea	rdx,[_undefined_jump_target]
	call	register_delayed_error
	sub	rsi,sizeof.UnresolvedJump
	jmp	resolve_next_calm_jump
    calm_jumps_resolved:
	mov	rbx,[current_context.base_namespace]
	mov	rdx,[rbx+SymbolTree_Root.parent_branch]
	mov	rax,[rdx+SymbolTree_Foliage.root]
	mov	[current_context.base_namespace],rax
	mov	rdi,[calm_code_cursor]
	lea	rdx,[calm_code_buffer]
	mov	rcx,[calm_literals_cursor]
	mov	rsi,[calm_literals_buffer.memory_start]
	sub	rcx,rsi
	add	rcx,12
	call	reserve_workspace
	mov	eax,[calm_line_number]
	stosd
	lea	rax,[calm_end]
	stosq
	mov	rbx,[calm_code_buffer.memory_start]
	mov	rax,rdi
	sub	rax,rbx
	mov	[rbx+CompiledMacroHeader.literals_offset],eax
	mov	rcx,[calm_literals_cursor]
	sub	rcx,rsi
	rep	movsb
	mov	rbx,[macro_leaf]
	test	rbx,rbx
	jz	calm_definition_done
	call	create_value_definition
	test	rdx,rdx
	jz	calm_definition_done
	mov	rsi,[calm_code_buffer.memory_start]
	mov	rcx,rdi
	sub	rcx,rsi
	mov	[value_type],VALTYPE_CALM
	call	assign_value
	mov	al,[macro_flags]
	or	[rdx+ValueDefinition.flags],al
    calm_definition_done:
	pop	rsi
	jmp	instruction_assembled
    unexpected_unconditional_alm_instruction:
	test	[assembly_mode],AMODE_SKIP
	jnz	assembly_line
	test	[assembly_mode],AMODE_DEFINITION
	jnz	add_line_to_macro
	jmp	unexpected_instruction

alm_local:
	test	[assembly_mode],AMODE_CALM_DEFINITION
	jz	unexpected_instruction
	call	move_to_next_symbol
	jc	missing_argument
	or	[symbol_definition],1
	mov	dl,SYMCLASS_EXPRESSION
	mov	rbx,[current_context.base_namespace]
	call	identify_symbol_in_namespace
	jc	invalid_argument
	test	rbx,rbx
	jz	invalid_argument
	call	update_value_definition
	test	rdx,rdx
	jz	alm_next_local
	push	rsi
	mov	[value_type],VALTYPE_RESERVED
	xor	ecx,ecx
	call	assign_value
	pop	rsi
    alm_next_local:
	call	move_to_next_symbol
	jc	instruction_assembled
	cmp	al,','
	jne	invalid_argument
	inc	rsi
	jmp	alm_local

alm_assemble:
	lea	r10,[calm_assemble]
	mov	[value],r10
	jmp	assemble_alm_operation_on_variable
alm_stringify:
	lea	r10,[calm_stringify]
	mov	[value],r10
    assemble_alm_operation_on_variable:
	test	[assembly_mode],AMODE_CALM_DEFINITION
	jz	unexpected_instruction
	and	[symbol_definition],0
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	invalid_identifier
	test	rbx,rbx
	jz	invalid_identifier
	mov	rdi,[calm_code_cursor]
	lea	rdx,[calm_code_buffer]
	mov	ecx,12+8
	call	reserve_workspace
	mov	eax,[calm_line_number]
	stosd
	mov	rax,[value]
	stosq
	mov	rax,rbx
	stosq
	mov	[calm_code_cursor],rdi
	jmp	instruction_assembled

alm_arrange:
	test	[assembly_mode],AMODE_CALM_DEFINITION
	jz	unexpected_instruction
	and	[symbol_definition],0
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	invalid_identifier
	test	rbx,rbx
	jz	invalid_identifier
	call	move_to_next_symbol
	jc	missing_argument
	cmp	al,','
	jne	instruction_assembled
	inc	rsi
	call	move_to_next_symbol
	mov	rdi,[calm_code_cursor]
	lea	rdx,[calm_code_buffer]
	mov	ecx,12+8+8
	call	reserve_workspace
	mov	eax,[calm_line_number]
	stosd
	lea	rax,[calm_arrange]
	stosq
	mov	rax,rbx
	stosq
	lea	rdx,[calm_literals_buffer]
	mov	rbx,[calm_literals_cursor]
	mov	rax,rbx
	sub	rax,[rdx+Workspace.memory_start]
	stosd
	mov	[calm_code_cursor],rdi
	mov	rdi,rbx
	mov	rcx,[line_end]
	sub	rcx,rsi
	shl	rcx,2
	call	reserve_workspace
	mov	[breakpoint_token],0
	mov	[wildcard_modifier],0
	and	[brackets],0
	call	parse_pattern
	mov	[calm_literals_cursor],rdi
	mov	rax,rdi
	mov	rdi,[calm_code_cursor]
	sub	rax,[calm_literals_buffer.memory_start]
	stosd
	mov	[calm_code_cursor],rdi
	jmp	instruction_assembled
    parse_pattern:
    ; in:
    ;  rsi - first token of the pattern in the preprocessed line
    ;  rdi - buffer with enough space to hold four times the length of the preprocessed text left in line
    ;  [breakpoint_token] = initial byte of symbol that should end the pattern
    ;  [wildcard_modifier] = character chosen to modify wildcards
    ;  [brackets] = pair of characters disallowed in pattern
    ; out:
    ;  rsi - after the processed portion of line (might be at [line_end])
    ;  rdi - in the buffer after the stored pattern
	cmp	rsi,[line_end]
	je	pattern_parsed
	lodsb
    token_available:
	cmp	al,[breakpoint_token]
	je	pattern_breakpoint
    token_in_pattern:
	cmp	al,'='
	je	parse_pattern_literal
	cmp	al,1Ah
	je	parse_reference_in_pattern
	cmp	al,40h
	je	ignore_context_in_pattern
	cmp	al,20h
	je	whitespace_in_pattern
	stosb
    literal_token_in_pattern:
	mov	edx,[brackets]
	cmp	al,dl
	je	error_in_parsed_pattern
	cmp	al,dh
	je	error_in_parsed_pattern
	cmp	al,22h
	je	copy_pattern_data
	cmp	al,27h
	je	copy_pattern_data
	cmp	al,30h
	jne	parse_pattern
	lodsd
	mov	rcx,rax
	stosd
	rep	movsb
	jmp	parse_pattern
    whitespace_in_pattern:
	cmp	rsi,[line_end]
	je	pattern_parsed
	lodsb
	cmp	al,20h
	je	whitespace_in_pattern
	cmp	al,[breakpoint_token]
	je	pattern_breakpoint
	cmp	al,40h
	jne	store_whitespace_in_pattern
	call	pass_context
	jmp	whitespace_in_pattern
    store_whitespace_in_pattern:
	mov	byte [rdi],20h
	inc	rdi
	jmp	token_in_pattern
    pattern_breakpoint:
	dec	rsi
    pattern_parsed:
	retn
    pass_context:
	mov	rax,rsi
	add	rsi,sizeof.RecognitionContext
	cmp	qword [rax],0
	je	zero_context
	mov	[embedded_context],rax
	retn
    zero_context:
	and	[embedded_context],0
	retn
    copy_pattern_data:
	movsq
	jmp	parse_pattern
    ignore_context_in_pattern:
	call	pass_context
	jmp	parse_pattern
    ignore_context_in_pattern_literal:
	call	pass_context
    parse_pattern_literal:
	cmp	rsi,[line_end]
	je	error_in_parsed_pattern
	lodsb
	cmp	al,40h
	je	ignore_context_in_pattern_literal
	cmp	al,20h
	je	parse_hard_space_in_pattern
	stosb
	cmp	al,1Ah
	jne	literal_token_in_pattern
	movsq
	jmp	parsed_name_in_pattern
    parse_hard_space_in_pattern:
	mov	al,0A0h
	stosb
	jmp	parse_pattern
    parse_reference_in_pattern:
	dec	rsi
	call	detect_numeric_symbol
	jc	numeric_name_in_pattern
	inc	rsi
	mov	[name_token],rsi
	lodsq
	mov	dx,SYMCLASS_EXPRESSION
	mov	[name_volatile],0
	push	rsi rdi
	mov	rsi,rax
	lodsd
	mov	rcx,rax
	xor	ebx,ebx
	mov	rax,[embedded_context]
	test	rax,rax
	jz	use_current_namespace_in_pattern
	mov	rax,[rax+RecognitionContext.base_namespace]
	jmp	namespace_in_pattern_ok
      use_current_namespace_in_pattern:
	mov	rax,[current_context.base_namespace]
      namespace_in_pattern_ok:
	mov	[recognition_context.base_namespace],rax
	call	recognize_symbol
	pop	rdi rsi
	mov	al,1Bh
	stosb
	mov	rax,[name_token]
	mov	rax,[rax]
	stosq
	mov	rax,rbx
	stosq
	xor	eax,eax
	stosq
    parsed_name_in_pattern:
	cmp	rsi,[line_end]
	je	pattern_parsed
	lodsb
	cmp	al,40h
	je	ignore_context_after_name_in_pattern
	cmp	al,[wildcard_modifier]
	je	wildcard_modifier_in_pattern
	cmp	al,'?'
	jne	token_available
	mov	al,0BFh
	stosb
	jmp	parse_pattern
    wildcard_modifier_in_pattern:
	cmp	rsi,[line_end]
	je	error_in_parsed_pattern
	mov	al,[rsi]
	cmp	al,40h
	je	ignore_context_before_modifier_in_pattern
	cmp	al,1Ah
	jne	error_in_parsed_pattern
	add	rsi,1+8
	mov	[symbol_class],SYMCLASS_EXPRESSION
	push	rsi rdi
	mov	rsi,[rsi-8]
	lodsd
	mov	rcx,rax
	mov	edx,[rsi+rcx+4]
	mov	rbx,[alm_namespace]
	mov	[name_kind],NAME_CASEINSENSITIVE
	and	[name_token],0
	and	[symbol_required],0
	and	[symbol_expected],0
	call	scan_namespace
	pop	rdi rsi
	jc	error_in_parsed_pattern
	mov	rdx,[rbx+SymbolTree_Leaf.definition]
	cmp	[rdx+ValueDefinition.type],VALTYPE_NATIVE_MATCHER
	jne	error_in_parsed_pattern
	mov	rax,[rdx+ValueDefinition.value]
	mov	r11,[rdi-8]
	mov	[rdi-8],rax
	mov	rax,r11
	test	rax,rax
	jz	parse_pattern
    error_in_parsed_pattern:
	lea	rdx,[_invalid_argument]
	call	register_error
	jmp	parse_pattern
    ignore_context_after_name_in_pattern:
	call	pass_context
	jmp	parsed_name_in_pattern
    ignore_context_before_modifier_in_pattern:
	inc	rsi
	call	pass_context
	jmp	wildcard_modifier_in_pattern
    numeric_name_in_pattern:
	movsb
	movsq
	jmp	parsed_name_in_pattern

alm_match:
	test	[assembly_mode],AMODE_CALM_DEFINITION
	jz	unexpected_instruction
	call	move_to_next_symbol
	jc	missing_argument
	mov	rbx,rsi
	push	[embedded_context]
	mov	[wildcard_modifier],0
	and	[brackets],0
	mov	dl,2
    scan_arguments_to_match:
	mov	dh,al
	call	skip_token
	call	move_to_next_symbol
	jc	arguments_to_match_scanned
	cmp	dh,','
	je	scan_next_argument_to_match
	cmp	dl,2
	jne	scan_arguments_to_match
	cmp	dh,'='
	jne	scan_arguments_to_match
	call	skip_token
	call	move_to_next_symbol
	jnc	scan_arguments_to_match
	jmp	arguments_to_match_scanned
    scan_next_argument_to_match:
	dec	dl
	jnz	scan_arguments_to_match
	mov	dl,al
	lea	rdi,[rsi+1]
	call	skip_token
	cmp	rsi,rdi
	jne	third_argument_malformed
	call	move_to_next_symbol
	jc	wildcard_modifier_chosen
	mov	byte [brackets],dl
	mov	byte [brackets+1],al
	lea	rdi,[rsi+1]
	call	skip_token
	cmp	rsi,rdi
	jne	third_argument_malformed
	call	move_to_next_symbol
	jc	arguments_to_match_scanned
    third_argument_malformed:
	lea	rdx,[_invalid_argument]
	call	register_error
	jmp	arguments_to_match_scanned
    wildcard_modifier_chosen:
	mov	[wildcard_modifier],dl
    arguments_to_match_scanned:
	pop	[embedded_context]
	mov	rsi,rbx
	lea	rdx,[calm_literals_buffer]
	mov	rdi,[calm_literals_cursor]
	mov	rcx,[line_end]
	sub	rcx,rsi
	shl	rcx,2
	call	reserve_workspace
	mov	[calm_literals_cursor],rdi
	mov	[breakpoint_token],','
	call	parse_pattern
	mov	r11,[calm_literals_cursor]
	mov	[calm_literals_cursor],rdi
	mov	rdi,r11
	mov	[pattern_start],rdi
	cmp	rsi,[line_end]
	je	missing_argument
	lodsb
	cmp	al,','
	jne	invalid_argument
	and	[symbol_definition],0
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	invalid_identifier
	test	rbx,rbx
	jz	invalid_identifier
	mov	rdi,[calm_code_cursor]
	lea	rdx,[calm_code_buffer]
	mov	ecx,12+8+12
	call	reserve_workspace
	mov	eax,[calm_line_number]
	stosd
	lea	rax,[calm_match]
	stosq
	mov	rax,rbx
	stosq
	mov	rbx,[calm_literals_buffer.memory_start]
	mov	rax,[pattern_start]
	sub	rax,rbx
	stosd
	mov	rax,[calm_literals_cursor]
	sub	rax,rbx
	stosd
	mov	eax,[brackets]
	stosd
	mov	[calm_code_cursor],rdi
	call	move_to_next_symbol
	jc	assembly_line
	cmp	al,','
	jne	invalid_argument
	jmp	assembly_line

alm_compute:
	test	[assembly_mode],AMODE_CALM_DEFINITION
	jz	unexpected_instruction
	and	[symbol_definition],0
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	invalid_identifier
	test	rbx,rbx
	jz	invalid_identifier
	call	move_to_next_symbol
	jc	missing_argument
	cmp	al,','
	jne	instruction_assembled
	inc	rsi
	call	move_to_next_symbol
	mov	rdi,[calm_code_cursor]
	lea	rdx,[calm_code_buffer]
	mov	ecx,12+8+4
	call	reserve_workspace
	mov	eax,[calm_line_number]
	stosd
	lea	rax,[calm_compute]
	stosq
	mov	rax,rbx
	stosq
	call	compile_expression
	jnc	instruction_assembled
	sub	[calm_code_cursor],12+8+4
	jmp	instruction_assembled
    compile_expression:
	xor	eax,eax
	stosd
	mov	[calm_code_cursor],rdi
	mov	rdi,[expression_workspace.memory_start]
	and	[leave_opening_parentheses],0
	or	[use_raw_values],1
	call	parse_expression
	and	[use_raw_values],0
	push	rsi
	mov	rsi,[expression_workspace.memory_start]
	mov	rcx,rdi
	sub	rcx,rsi
	add	rcx,4
	mov	rdi,[calm_code_cursor]
	lea	rdx,[calm_code_buffer]
	call	reserve_workspace
	mov	[calm_code_cursor],rdi
	call	convert_parsed_expression
	pop	rsi
	jc	no_computable_expression
	mov	rcx,rdi
	mov	rdi,[calm_code_cursor]
	mov	[calm_code_cursor],rcx
	sub	rcx,rdi
	mov	[rdi-4],ecx
      ; clc
	retn
      no_computable_expression:
	retn
    convert_parsed_expression:
	xor	ebx,ebx
	xor	ecx,ecx
	xor	dl,dl
	mov	[subexpression_end],rsi
      scan_reducible_subexpression:
	mov	eax,[rsi+rbx]
	test	rax,rax
	jz	end_subexpression
	cmp	al,EXPR_OPERATOR
	je	scan_operator
	cmp	al,EXPR_SYMBOL_VALUE
	je	scan_parsed_symbol
	cmp	al,EXPR_NUMBER
	je	scan_parsed_value
	cmp	al,EXPR_STRING
	je	scan_parsed_value
	cmp	al,EXPR_FLOAT
	je	scan_parsed_value
	jmp	end_subexpression
      scan_parsed_value:
	add	rbx,12
	inc	rcx
	jmp	scan_reducible_subexpression
      scan_parsed_symbol:
	mov	rax,[rsi+rbx+4]
	test	rax,rax
	jz	end_subexpression
	test	[rax+SymbolTree_Leaf.flags],SYM_CONSTANT
	jz	end_subexpression
	mov	rax,[rsi+rbx+12]
	test	rax,rax
	jz	end_subexpression
	cmp	[rax+ValueDefinition.type],VALTYPE_SYMBOLIC
	je	end_subexpression
	add	rbx,20
	inc	rcx
	jmp	scan_reducible_subexpression
      scan_operator:
	test	eax,EXPRF_OPERATOR_UNARY
	setz	al
	movzx	eax,al
	cmp	rcx,rax
	jbe	end_subexpression
	sub	rcx,rax
	add	rbx,12
	or	dl,1
	jmp	scan_reducible_subexpression
      end_subexpression:
	add	rbx,rsi
	mov	[subexpression_end],rbx
	test	dl,dl
	jz	convert_irreducible_expression
	cmp	ecx,1
	jne	convert_irreducible_expression
	push	rdi
	xor	r11d,r11d
	mov	eax,[rbx]
	mov	[rbx],r11d
	push	rax
	mov	rdi,[calculation_workspace.memory_start]
	call	calculate_parsed_expression
	mov	rsi,[subexpression_end]
	pop	r10
	mov	dword [rsi],r10d
	call	pop_terms
	mov	rbx,rdi
	pop	rdi
	jc	convert_irreducible_expression
	cmp	[rbx+sizeof.ExpressionTerm+ExpressionTerm.attributes],0
	jne	embed_numeric_value
	mov	eax,[rbx+ExpressionTerm.attributes]
	mov	rbx,[rbx+ExpressionTerm.value]
	jmp	copy_expression_literal
      embed_numeric_value:
	push	rdi
	mov	rdi,rbx
	call	convert_terms_to_numeric_value
	pop	rdi
	mov	rbx,rsi
	mov	rsi,[subexpression_end]
	mov	eax,EXPR_POLYNOMIAL + EXPRF_CALM_LITERAL
	jmp	parsed_value_length_ok
      convert_irreducible_expression:
	lodsd
	test	rax,rax
	jz	parsed_expression_converted
	cmp	al,EXPR_SYMBOL_VALUE
	je	copy_parsed_symbol
	cmp	al,EXPR_OPERATOR
	je	copy_parsed_operator
	cmp	al,EXPR_NUMBER
	je	copy_parsed_value
	cmp	al,EXPR_STRING
	je	copy_parsed_value
	cmp	al,EXPR_FLOAT
	je	copy_parsed_value
	cmp	al,EXPR_MISSING_PARENTHESIS
	je	expression_missing_parenthesis
	jmp	invalid_expression
      copy_parsed_value:
	mov	rbx,[rsi]
	add	rsi,8
      copy_expression_literal:
	or	eax,EXPRF_CALM_LITERAL
	test	eax,EXPRF_VALUE_IN_WORKSPACE
	jnz	parsed_value_in_workspace
	test	rbx,rbx
	jnz	parsed_value_pointer_ok
	jmp	invalid_expression
      parsed_value_in_workspace:
	add	rbx,[value_workspace.memory_start]
	and	eax,not EXPRF_VALUE_IN_WORKSPACE
      parsed_value_pointer_ok:
	cmp	al,EXPR_FLOAT
	je	parsed_float_to_copy
	mov	ecx,[rbx]
	add	rcx,4
	jmp	parsed_value_length_ok
      parsed_float_to_copy:
	mov	ecx,sizeof.FloatData
      parsed_value_length_ok:
	stosd
	mov	rdx,[calm_literals_cursor]
	mov	rax,rdx
	sub	rax,[calm_literals_buffer.memory_start]
	stosq
	push	rdi
	push	rcx
	mov	rdi,rdx
	lea	rdx,[calm_literals_buffer]
	call	reserve_workspace
	pop	rcx
	xchg	rsi,rbx
	rep	movsb
	mov	[calm_literals_cursor],rdi
	mov	rsi,rbx
	pop	rdi
      parsed_item_converted:
	cmp	rsi,[subexpression_end]
	jbe	convert_irreducible_expression
	jmp	convert_parsed_expression
      copy_parsed_symbol:
	mov	al,EXPR_SYMBOL
	stosd
	lodsq
	test	rax,rax
	jz	invalid_expression
	stosq
	add	rsi,8
	jmp	parsed_item_converted
      copy_parsed_operator:
	stosd
	movsq
	jmp	parsed_item_converted
      parsed_expression_converted:
	stosd
	clc
	retn

alm_check:
	test	[assembly_mode],AMODE_CALM_DEFINITION
	jz	unexpected_instruction
	mov	rdi,[calm_code_cursor]
	lea	rdx,[calm_code_buffer]
	mov	rax,rdi
	sub	rax,[rdx+Workspace.memory_start]
	mov	[calm_rollback_offset],eax
	mov	ecx,12
	call	reserve_workspace
	mov	eax,[calm_line_number]
	stosd
	lea	rax,[calm_check]
	stosq
	mov	[calm_code_cursor],rdi
	or	[use_raw_values],1
	mov	rbx,[condition_stack_base]
	and	dword [rbx],0
	add	rbx,4
	mov	[condition_stack],rbx
    parse_alm_condition:
	call	peek_at_component
	jc	calm_condition_parsed
	cmp	al,'~'
	jne	parse_alm_logical_value
	and	[current_component],0
	mov	ecx,BOOL_NEG
	call	push_to_condition_stack
	jmp	parse_alm_condition
    alm_logical_value_empty:
	test	rcx,rcx
	jz	calm_condition_parsed
	call	push_to_condition_stack
	jmp	parse_alm_condition
    parse_alm_logical_value:
	call	parse_logical_value
	jc	alm_logical_value_empty
	jrcxz	convert_logical_value
	call	push_to_condition_stack
    convert_logical_value:
	mov	[calm_source_pointer],rsi
	mov	rsi,[expression_workspace.memory_start]
	mov	rcx,rdi
	sub	rcx,rsi
	add	rcx,12
	add	rcx,[condition_stack]
	sub	rcx,[condition_stack_base]
	mov	rdi,[calm_code_cursor]
	lea	rdx,[calm_code_buffer]
	call	reserve_workspace
	xor	eax,eax
	stosd
	mov	[calm_code_cursor],rdi
	mov	rax,[comparator]
	stosq
	mov	rax,[expression_end]
      convert_argument_sequences:
	push	rax
	call	convert_parsed_expression
	pop	rax
	jc	condition_malformed
	cmp	rsi,rax
	jb	convert_argument_sequences
	mov	rcx,rdi
	mov	rdi,[calm_code_cursor]
	mov	[calm_code_cursor],rcx
	sub	rcx,rdi
	mov	[rdi-4],ecx
	mov	rsi,[calm_source_pointer]
    parse_alm_logical_operator:
	call	get_component
	jc	calm_condition_parsed
	cmp	al,')'
	je	close_subconditions
	cmp	al,'|'
	je	parse_or
	cmp	al,'&'
	jne	condition_malformed
    parse_and:
	mov	ecx,BOOL_AND
	jmp	prepare_stack_for_logical_operator
    parse_or:
	mov	ecx,BOOL_OR
      prepare_stack_for_logical_operator:
	mov	rbx,[condition_stack]
	sub	rbx,4
	cmp	dword [rbx],0
	jge	push_logical_operator
	mov	[condition_stack],rbx
	mov	rdi,[calm_code_cursor]
	mov	eax,[rbx]
	stosd
	mov	[calm_code_cursor],rdi
	jmp	prepare_stack_for_logical_operator
      push_logical_operator:
	call	push_to_condition_stack
	jmp	parse_alm_condition
    close_subconditions:
	mov	rbx,[condition_stack]
	sub	rbx,4
	cmp	dword [rbx],0
	jl	store_logical_operator
	je	condition_malformed
	dec	dword [rbx]
	jnz	parse_alm_logical_operator
	mov	[condition_stack],rbx
	jmp	parse_alm_logical_operator
      store_logical_operator:
	mov	rdi,[calm_code_cursor]
	mov	eax,[rbx]
	mov	[condition_stack],rbx
	stosd
	mov	[calm_code_cursor],rdi
	jmp	close_subconditions
    push_to_condition_stack:
	mov	rbx,[condition_stack]
	mov	[rbx],ecx
	add	rbx,4
	cmp	[condition_stack_end],rbx
	je	grow_condition_stack
	mov	[condition_stack],rbx
	retn
      grow_condition_stack:
	mov	rax,[condition_stack_base]
	sub	rbx,rax
	lea	rcx,[rbx+4]
	call	grow_stack
	mov	[condition_stack_base],rax
	add	rbx,rax
	mov	[condition_stack],rbx
	add	rcx,rax
	mov	[condition_stack_end],rcx
	retn
    calm_condition_parsed:
	mov	rdi,[calm_code_cursor]
	mov	rbx,[condition_stack]
	mov	rcx,rbx
	sub	rcx,[condition_stack_base]
	lea	rdx,[calm_code_buffer]
	call	reserve_workspace
    finish_calm_condition:
	sub	rbx,4
	mov	eax,[rbx]
	cmp	eax,0
	jg	condition_malformed
	stosd
	jne	finish_calm_condition
	mov	[calm_code_cursor],rdi
	and	[use_raw_values],0
	jmp	instruction_assembled
    condition_malformed:
	and	[use_raw_values],0
	lea	rdx,[_invalid_expression]
    alm_abort:
	call	register_error
	mov	eax,[calm_rollback_offset]
	add	rax,[calm_code_buffer.memory_start]
	mov	[calm_code_cursor],rax
	jmp	assembly_line

alm_publish:
	test	[assembly_mode],AMODE_CALM_DEFINITION
	jz	unexpected_instruction
	lea	r10,[calm_publish_variable]
	mov	[value],r10
	call	move_to_next_symbol
	jc	missing_argument
	cmp	al,':'
	jne	get_identifier_variable
	inc	rsi
	lea	r10,[calm_publish_stack]
	mov	[value],r10
    get_identifier_variable:
	and	[symbol_definition],0
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	invalid_identifier
	test	rbx,rbx
	jz	invalid_identifier
	mov	[label_leaf],rbx
	call	move_to_next_symbol
	jc	missing_argument
	cmp	al,':'
	jne	get_value_variable
	lea	rax,[calm_publish_constant]
	mov	r11,[value]
	mov	[value],rax
	mov	rax,r11
	lea	r10,[calm_publish_variable]
	cmp	rax,r10
	jne	invalid_argument
	inc	rsi
	call	move_to_next_symbol
	jc	missing_argument
    get_value_variable:
	cmp	al,','
	jne	missing_argument
	inc	rsi
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	invalid_identifier
	test	rbx,rbx
	jz	invalid_identifier
	mov	rdi,[calm_code_cursor]
	lea	rdx,[calm_code_buffer]
	mov	ecx,12+8+8
	call	reserve_workspace
	mov	eax,[calm_line_number]
	stosd
	mov	rax,[value]
	stosq
	mov	rax,[label_leaf]
	stosq
	mov	rax,rbx
	stosq
	mov	[calm_code_cursor],rdi
	jmp	instruction_assembled

alm_transform:
	test	[assembly_mode],AMODE_CALM_DEFINITION
	jz	unexpected_instruction
	call	move_to_next_symbol
	jc	missing_argument
	and	[symbol_definition],0
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	invalid_identifier
	test	rbx,rbx
	jz	invalid_identifier
	mov	[label_leaf],rbx
	xor	ebx,ebx
	call	move_to_next_symbol
	jc	alm_transform_arguments_ready
	cmp	al,','
	jne	alm_transform_arguments_ready
	inc	rsi
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	invalid_identifier
	test	rdx,rdx
	jz	invalid_identifier
	call	get_symbol_namespace
    alm_transform_arguments_ready:
	mov	rdi,[calm_code_cursor]
	lea	rdx,[calm_code_buffer]
	mov	ecx,12+8+8
	call	reserve_workspace
	mov	eax,[calm_line_number]
	stosd
	lea	rax,[calm_transform]
	stosq
	mov	rax,[label_leaf]
	stosq
	mov	rax,rbx
	stosq
	mov	[calm_code_cursor],rdi
	jmp	instruction_assembled

alm_take_any:
	lea	r10,[calm_take_any]
	mov	[value],r10
	jmp	alm_take
alm_take_symbolic:
	lea	r10,[calm_take_symbolic]
	mov	[value],r10
    alm_take:
	test	[assembly_mode],AMODE_CALM_DEFINITION
	jz	unexpected_instruction
	call	move_to_next_symbol
	jc	missing_argument
	xor	ebx,ebx
	and	[symbol_definition],0
	cmp	al,','
	je	alm_take_destination_ready
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	invalid_identifier
	test	rbx,rbx
	jz	invalid_identifier
	call	move_to_next_symbol
	jc	missing_argument
	cmp	al,','
	jne	missing_argument
    alm_take_destination_ready:
	mov	[label_leaf],rbx
	inc	rsi
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	invalid_identifier
	test	rbx,rbx
	jz	invalid_identifier
	mov	rdi,[calm_code_cursor]
	lea	rdx,[calm_code_buffer]
	mov	ecx,12+8+8
	call	reserve_workspace
	mov	eax,[calm_line_number]
	stosd
	mov	rax,[value]
	stosq
	mov	rax,[label_leaf]
	stosq
	mov	rax,rbx
	stosq
	mov	[calm_code_cursor],rdi
	jmp	instruction_assembled

alm_err:
	lea	r10,[calm_err]
	mov	[value],r10
	jmp	assemble_alm_operation_on_expression
alm_display:
	lea	r10,[calm_display]
	mov	[value],r10
    assemble_alm_operation_on_expression:
	test	[assembly_mode],AMODE_CALM_DEFINITION
	jz	unexpected_instruction
	mov	rdi,[calm_code_cursor]
	lea	rdx,[calm_code_buffer]
	mov	ecx,12+4
	call	reserve_workspace
	mov	eax,[calm_line_number]
	stosd
	mov	rax,[value]
	stosq
	call	compile_expression
	jmp	instruction_assembled

alm_emit:
	test	[assembly_mode],AMODE_CALM_DEFINITION
	jz	unexpected_instruction
	mov	rdi,[calm_code_cursor]
	lea	rdx,[calm_code_buffer]
	mov	ecx,12+4
	call	reserve_workspace
	mov	eax,[calm_line_number]
	stosd
	lea	rax,[calm_emit]
	stosq
	call	compile_expression
	mov	rdi,[calm_code_cursor]
	call	peek_at_component
	jc	alm_emit_uninitialized
	cmp	al,','
	jne	alm_emit_uninitialized
	and	[current_component],0
	call	compile_expression
	jmp	instruction_assembled
	alm_emit_uninitialized:
	xor	eax,eax
	stosd
	mov	[calm_code_cursor],rdi
	jmp	instruction_assembled
alm_load:
	test	[assembly_mode],AMODE_CALM_DEFINITION
	jz	unexpected_instruction
	and	[symbol_definition],0
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	invalid_identifier
	test	rbx,rbx
	jz	invalid_identifier
	mov	rdi,[calm_code_cursor]
	lea	rdx,[calm_code_buffer]
	mov	rax,rdi
	sub	rax,[rdx+Workspace.memory_start]
	mov	[calm_rollback_offset],eax
	mov	ecx,12+8+4
	call	reserve_workspace
	mov	eax,[calm_line_number]
	stosd
	lea	rax,[calm_load]
	stosq
	mov	rax,rbx
	stosq
	call	move_to_next_symbol
	jc	alm_missing_argument
	cmp	al,','
	jne	alm_malformed_argument
	inc	rsi
	call	move_to_next_symbol
	call	compile_expression
	push	rcx
	call	get_component
	pop	rcx
	jc	alm_missing_argument
	cmp	al,':'
	je	alm_load_offset
	cmp	al,','
	jne	alm_malformed_argument
	mov	edi,[calm_rollback_offset]
	add	rdi,[calm_code_buffer.memory_start]
	lea	r10,[calm_load_from_output]
	mov	qword [rdi+4],r10
	jmp	alm_load_length
    alm_load_offset:
	mov	rdi,[calm_code_cursor]
	call	compile_expression
	call	get_component
	jc	alm_missing_argument
	cmp	al,','
	jne	alm_malformed_argument
    alm_load_length:
	mov	rdi,[calm_code_cursor]
	call	compile_expression
	jmp	instruction_assembled
    alm_missing_argument:
	lea	rdx,[_missing_argument]
	jmp	alm_abort
    alm_malformed_argument:
	lea	rdx,[_invalid_argument]
	jmp	alm_abort

alm_store:
	test	[assembly_mode],AMODE_CALM_DEFINITION
	jz	unexpected_instruction
	mov	rdi,[calm_code_cursor]
	lea	rdx,[calm_code_buffer]
	mov	rax,rdi
	sub	rax,[rdx+Workspace.memory_start]
	mov	[calm_rollback_offset],eax
	mov	ecx,12+4
	call	reserve_workspace
	mov	eax,[calm_line_number]
	stosd
	lea	rax,[calm_store]
	stosq
	call	compile_expression
	call	get_component
	jc	alm_missing_argument
	cmp	al,':'
	je	alm_store_offset
	cmp	al,','
	jne	alm_malformed_argument
	mov	edi,[calm_rollback_offset]
	add	rdi,[calm_code_buffer.memory_start]
	lea	r10,[calm_store_in_output]
	mov	qword [rdi+4],r10
	jmp	alm_store_length
    alm_store_offset:
	mov	rdi,[calm_code_cursor]
	call	compile_expression
	call	get_component
	jc	alm_missing_argument
	cmp	al,','
	jne	alm_malformed_argument
    alm_store_length:
	mov	rdi,[calm_code_cursor]
	call	compile_expression
	call	get_component
	jc	alm_missing_argument
	cmp	al,','
	jne	alm_malformed_argument
	mov	rdi,[calm_code_cursor]
	call	compile_expression
	jmp	instruction_assembled

alm_call:
	test	[assembly_mode],AMODE_CALM_DEFINITION
	jz	unexpected_instruction
	and	[symbol_definition],0
	mov	rdx,[embedded_context]
	mov	[line_context],rdx
	test	rdx,rdx
	jnz	alm_call_context_adjust
	lea	rdx,[current_context]
      alm_call_context_adjust:
	mov	rbx,[rdx+RecognitionContext.base_namespace]
	test	[rbx+SymbolTree_Root.flags],NAMESPACE_CALM
	jz	alm_call_context_ready
	mov	rax,[rbx+SymbolTree_Root.parent_branch]
	test	rax,rax
	jz	alm_call_context_ready
	mov	rbx,[rax+SymbolTree_Foliage.root]
	lea	rax,[alm_adjusted_context]
	mov	[rax+RecognitionContext.base_namespace],rbx
	mov	rcx,[rdx+RecognitionContext.base_label]
	mov	[rax+RecognitionContext.base_label],rcx
	mov	[embedded_context],rax
      alm_call_context_ready:
	mov	dl,SYMCLASS_INSTRUCTION
	call	identify_symbol
	jc	invalid_identifier
	test	rbx,rbx
	jz	invalid_identifier
	cmp	[rbx+SymbolTree_Leaf.class],SYMCLASS_INSTRUCTION
	je	alm_call_instruction_ok
	mov	rbx,rdx
	mov	[symbol_class],SYMCLASS_INSTRUCTION
	or	[symbol_required],1
	or	[symbol_expected],1
	call	scan_symbol_branch
	jc	invalid_identifier
	mov	rdi,rbx
     mark_instruction_fallbacks:
	mov	rdx,[rdi+SymbolTree_Leaf.fallback_neighbour]
	test	rdx,rdx
	jz	instruction_fallback_neighbour_ok
	or	[rdx+SymbolTree_Leaf.extra_flags],SYMX_INSTRUCTION_PREDICTED
       instruction_fallback_neighbour_ok:
	mov	rdi,[rdi+SymbolTree_Leaf.fallback_parent]
	test	rdi,rdi
	jz	alm_call_instruction_ok
	or	[rdi+SymbolTree_Leaf.extra_flags],SYMX_INSTRUCTION_PREDICTED
	jmp	mark_instruction_fallbacks
     alm_call_instruction_ok:
	mov	rdi,[calm_code_cursor]
	lea	rdx,[calm_code_buffer]
	mov	ecx,12+8+8
	call	reserve_workspace
	mov	eax,[calm_line_number]
	stosd
	lea	rax,[calm_call]
	stosq
	mov	rax,rbx
	stosq
	lea	rax,[alm_adjusted_context]
	cmp	[embedded_context],rax
	jne	alm_call_argument
	mov	rax,[line_context]
	mov	[embedded_context],rax
     alm_call_argument:
	call	move_to_next_symbol
	jc	alm_call_arguments_ready
	cmp	al,','
	jne	alm_call_invalid_argument
	inc	rsi
	lea	rdx,[calm_code_buffer]
	mov	ecx,16
	call	reserve_workspace
	call	move_to_next_symbol
	jc	alm_call_empty_argument
	cmp	al,','
	je	alm_call_empty_argument
	push	rdi
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	pop	rdi
	jc	alm_call_invalid_argument
	test	rbx,rbx
	jz	alm_call_invalid_argument
	mov	rax,rbx
	stosq
	jmp	alm_call_argument
      alm_call_empty_argument:
	or	rax,-1
	stosq
	jmp	alm_call_argument
     alm_call_invalid_argument:
	lea	rdx,[_invalid_argument]
	call	register_error
     alm_call_arguments_ready:
	xor	eax,eax
	stosq
	mov	[calm_code_cursor],rdi
	jmp	instruction_assembled

alm_exit:
	test	[assembly_mode],AMODE_CALM_DEFINITION
	jz	unexpected_instruction
	mov	rdi,[calm_code_cursor]
	lea	rdx,[calm_code_buffer]
	mov	ecx,12
	call	reserve_workspace
	mov	eax,[calm_line_number]
	stosd
	lea	rax,[calm_end]
	stosq
	mov	[calm_code_cursor],rdi
	jmp	instruction_assembled

launch_calm:
	mov	eax,[current_pass]
	mov	[rbx+SymbolTree_Leaf.last_use_pass],eax
	mov	rax,[rbx+SymbolTree_Leaf.branch]
	mov	[instruction_branch],rax
	mov	[calm_value],rdx
	mov	[calm_source_pointer],rsi
	mov	rsi,[rdx+ValueDefinition.value]
	mov	eax,[rsi+CompiledMacroHeader.literals_offset]
	add	rax,rsi
	mov	[calm_literals],rax
	mov	[breakpoint_token],0
	mov	rbx,[rsi+CompiledMacroHeader.label_argument_leaf]
	test	rbx,rbx
	jz	calm_label_argument_ok
	test	[assembly_mode],AMODE_DEFINITION
	setnz	al
	or	al,[rsi+CompiledMacroHeader.label_argument_contextless]
	mov	[contextless_processing],al
	call	update_value_definition
	test	rdx,rdx
	jz	calm_label_argument_ok
	push	rsi
	push	rdx
	push	[line_end]
	push	[embedded_context]
	mov	rax,[line_context]
	mov	[embedded_context],rax
	mov	rsi,[line_start]
	mov	rcx,[label_instruction_start]
	mov	[line_end],rcx
	sub	rcx,rsi
	add	rcx,1+sizeof.RecognitionContext
	lea	rdx,[assembly_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	call	reserve_workspace
	xor	edx,edx
	mov	[breakpoint_token],dl
	call	extract_piece_of_line
	pop	[embedded_context]
	pop	[line_end]
	pop	rdx
	mov	[value_type],VALTYPE_SYMBOLIC
	mov	rsi,[assembly_workspace.memory_start]
	mov	rcx,rdi
	sub	rcx,rsi
	call	assign_value
	pop	rsi
    calm_label_argument_ok:
	add	rsi,sizeof.CompiledMacroHeader
	mov	rax,[rsi]
	inc	rax
	cmp	rax,1
	jbe	calm_arguments_defined
    get_calm_argument:
	lea	rdx,[assembly_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	mov	rcx,[line_end]
	sub	rcx,[calm_source_pointer]
	add	rcx,1+sizeof.RecognitionContext
	call	reserve_workspace
	test	[assembly_mode],AMODE_DEFINITION
	setnz	al
	or	al,[rsi+CompiledMacroArgument.contextless]
	mov	[contextless_processing],al
	mov	rax,[rsi+sizeof.CompiledMacroArgument]
	mov	r11,[calm_source_pointer]
	mov	[calm_source_pointer],rsi
	mov	rsi,r11
	inc	rax
	jz	get_calm_greedy_argument
	call	extract_argument_value
	jmp	calm_argument_value_cut
    get_calm_greedy_argument:
	xor	edx,edx
	call	extract_piece_of_line
    calm_argument_value_cut:
	mov	r11,[calm_source_pointer]
	mov	[calm_source_pointer],rsi
	mov	rsi,r11
	mov	rbx,[rsi+CompiledMacroArgument.symbol_leaf]
	call	update_value_definition
	test	rdx,rdx
	jz	calm_argument_ok
	mov	rcx,rdi
	sub	rcx,[assembly_workspace.memory_start]
	test	rcx,rcx
	jnz	calm_argument_value_ready
	or	ecx,[rsi+CompiledMacroArgument.default_value_length]
	jz	calm_argument_value_ready
	cmp	ecx,-1
	je	missing_argument
	push	rsi
	mov	esi,[rsi+CompiledMacroArgument.default_value_offset]
	add	rsi,[calm_literals]
	jmp	calm_assign_argument_value
    calm_argument_value_ready:
	push	rsi
	mov	rsi,[assembly_workspace.memory_start]
    calm_assign_argument_value:
	mov	[value_type],VALTYPE_SYMBOLIC
	call	assign_value
	pop	rsi
    calm_argument_ok:
	add	rsi,sizeof.CompiledMacroArgument
	mov	rax,[rsi]
	inc	rax
	cmp	rax,1
	jbe	calm_arguments_defined
	mov	r11,[calm_source_pointer]
	mov	[calm_source_pointer],rsi
	mov	rsi,r11
	call	move_to_next_symbol
	jc	calm_next_argument
	cmp	al,','
	jne	invalid_argument
	inc	rsi
    calm_next_argument:
	mov	r11,[calm_source_pointer]
	mov	[calm_source_pointer],rsi
	mov	rsi,r11
	jmp	get_calm_argument
    calm_arguments_defined:
	add	rsi,8
	xor	ecx,ecx
	mov	rax,[line_start]
	cmp	rax,[preprocessing_workspace.memory_end]
	jae	calm_preprocessed_source_store
	sub	rax,[preprocessing_workspace.memory_start]
	jb	calm_preprocessed_source_store
	mov	[calm_preprocessed_source_offset],eax
	mov	rcx,[line_end]
	cmp	[number_of_line_embeddings],0
	je	calm_preprocessed_source_ok
	mov	rcx,[line_embeddings]
	mov	rcx,[rcx+LineEmbedding.previous_end]
    calm_preprocessed_source_ok:
	sub	rcx,[line_start]
    calm_preprocessed_source_store:
	mov	[calm_preprocessed_source],rcx
	and	[calm_instruction_number],0
	call	create_source_entry
	jc	calm_exceeded_stack_limit
	mov	rdx,[calm_value]
	mov	[rbx+SourceEntry.type],SOURCE_CALM
	mov	[rbx+SourceEntry.text],rdx
	sub	rsi,[rdx+ValueDefinition.value]
	mov	[rbx+SourceEntry.offset],esi
	or	[rdx+ValueDefinition.flags],VAL_IN_USE
	inc	[rdx+ValueDefinition.reference_count]
	mov	rax,[parameter_namespace]
	mov	[rbx+SourceEntry.local_namespace],rax
	mov	rsi,[calm_source_pointer]
	mov	rcx,[instruction_branch]
	test	rcx,rcx
	jz	instruction_assembled
	mov	[rbx+SourceEntry.name],rcx
	or	[rbx+SourceEntry.name_length],-1
	jmp	instruction_assembled
    calm_exceeded_stack_limit:
	lea	rdx,[_stack_limit_exceeded]
	call	register_error
	jmp	assembly_line

calm_virtual_machine:
	mov	al,[rbx+SourceEntry.saved_result]
	mov	[calm_result],al
	mov	rdx,[rbx+SourceEntry.text]
	mov	[calm_value],rdx
	mov	rsi,[rdx+ValueDefinition.value]
	mov	eax,[rsi+CompiledMacroHeader.literals_offset]
	add	rax,rsi
	mov	[calm_literals],rax
	mov	r10d,[rbx+SourceEntry.offset]
	add	rsi,r10
    calm_execution_unit:
	lodsd
	mov	[calm_instruction_number],eax
	lodsq
	jmp	rax

calm_end:
	mov	rbx,[source_context]
	mov	ecx,[rbx+SourceContext.number_of_entries]
	dec	rcx
       ; jz	 internal_error
	mov	[rbx+SourceContext.number_of_entries],ecx
	imul	ecx,sizeof.SourceEntry
	mov	rdx,[rbx+sizeof.SourceContext+rcx+SourceEntry.text]
	and	[rdx+ValueDefinition.flags],not VAL_IN_USE
	dec	[rdx+ValueDefinition.reference_count]
	jmp	assembly_line

calm_arrange:
	lodsq
	mov	[label_leaf],rax
	lodsd
	mov	rcx,rax
	lodsd
	push	rsi
	mov	rsi,[calm_literals]
	add	rax,rsi
	add	rsi,rcx
	mov	[pattern_end],rax
	mov	rdi,[assembly_workspace.memory_start]
    arrange_by_pattern:
	lea	rdx,[assembly_workspace]
	mov	rcx,[pattern_end]
	sub	rcx,rsi
	call	reserve_workspace
    arrange_token:
	cmp	rsi,[pattern_end]
	je	assign_arranged_value
	lodsb
	cmp	al,1Bh
	je	arrange_by_reference
	cmp	al,0A0h
	je	downgrade_hard_space
	cmp	al,0BFh
	je	restore_question_mark
	stosb
	cmp	al,1Ah
	je	copy_arranged_token_data
	cmp	al,22h
	je	copy_arranged_token_data
	cmp	al,27h
	je	copy_arranged_token_data
	cmp	al,30h
	jne	arrange_token
	lodsd
	stosd
	mov	rcx,rax
	rep	movsb
	jmp	arrange_token
    copy_arranged_token_data:
	movsq
	jmp	arrange_token
    downgrade_hard_space:
	mov	al,20h
	stosb
	jmp	arrange_token
    restore_question_mark:
	mov	al,'?'
	stosb
	jmp	arrange_token
    arrange_by_reference:
	mov	rbx,[rsi+8]
	call	use_available_value
	jc	arrange_missing_value
	mov	al,[rdx+ValueDefinition.type]
	cmp	al,VALTYPE_NUMERIC
	je	arrange_numeric_value
	cmp	al,VALTYPE_PLAIN
	je	arrange_plain_value
	cmp	al,VALTYPE_SYMBOLIC
	jne	arrange_unsupported_value
	mov	ecx,[rdx+ValueDefinition.value_length]
	jrcxz	arrange_empty_value
	add	rcx,1+sizeof.RecognitionContext
	mov	rbx,rdx
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	mov	rdx,rbx
	mov	rbx,rsi
	mov	rsi,[rdx+ValueDefinition.value]
	mov	ecx,[rdx+ValueDefinition.value_length]
	rep	movsb
	lea	rsi,[rbx+24]
	cmp	rsi,[pattern_end]
	je	assign_arranged_value
	mov	al,40h
	stosb
	xor	eax,eax
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	rep	stosd
	jmp	arrange_by_pattern
    arrange_numeric_value:
	mov	rax,[rdx+ValueDefinition.value]
	mov	ecx,[rax]
	cmp	qword [rax+4+rcx],0
	jne	arrange_unsupported_value
	test	byte [rax+4+rcx-1],80h
	jnz	arrange_unsupported_value
	mov	rbx,rsi
	mov	rsi,rax
	lea	rdx,[assembly_workspace]
	add	rcx,1+4
	call	reserve_workspace
	mov	al,30h
	stosb
	lodsd
	stosd
	mov	rcx,rax
	rep	movsb
	lea	rsi,[rbx+24]
	jmp	arrange_by_pattern
    arrange_empty_value:
	add	rsi,24
	jmp	arrange_token
    arrange_plain_value:
	mov	rdx,[rdx+ValueDefinition.value]
	mov	al,30h
	stosb
	mov	rbx,rdi
	xor	eax,eax
	stosd
	mov	rax,rdx
    store_plain_bytes:
	inc	dword [rbx]
	stosb
	shr	eax,8
	jnz	store_plain_bytes
	test	byte [rdi-1],80h
	jnz	store_plain_bytes
	add	rsi,24
	jmp	arrange_by_pattern
    arrange_unsupported_value:
	lea	rdx,[_invalid_symbol_value]
	jmp	arrange_failed_reference
    arrange_missing_value:
	lea	rdx,[_undefined_symbol]
    arrange_failed_reference:
	call	register_error
	mov	al,1Ah
	stosb
	movsq
	lodsq
	add	rsi,8
	mov	rax,[rax+SymbolTree_Leaf.branch]
	cmp	[rax+SymbolTree_Foliage.name_kind],NAME_CASEINSENSITIVE
	jne	arrange_token
	mov	al,'?'
	stosb
	jmp	arrange_token
    assign_arranged_value:
	mov	rbx,[label_leaf]
	call	update_value_definition
	test	rdx,rdx
	jz	arranged_value_assigned
	mov	[value_type],VALTYPE_SYMBOLIC
	mov	rcx,rdi
	mov	rsi,[assembly_workspace.memory_start]
	sub	rcx,rsi
	call	assign_value
    arranged_value_assigned:
	pop	rsi
	jmp	calm_execution_unit

calm_match:
	and	[calm_result],0
	lodsq
	mov	rbx,rax
	lodsd
	mov	rcx,rax
	lodsd
	mov	rdi,[calm_literals]
	add	rax,rdi
	add	rdi,rcx
	mov	[pattern_end],rax
	lodsd
	mov	[brackets],eax
	call	use_available_value
	jc	calm_undefined_symbol
	mov	al,[rdx+ValueDefinition.type]
	cmp	al,VALTYPE_RESERVED
	je	calm_undefined_symbol
	cmp	al,VALTYPE_SYMBOLIC
	jne	calm_invalid_value
	push	rsi
	call	clear_line_embeddings
	mov	[value],rdx
	inc	[rdx+ValueDefinition.reference_count]
	mov	rsi,[rdx+ValueDefinition.value]
	mov	ecx,[rdx+ValueDefinition.value_length]
	add	rcx,rsi
	mov	[line_end],rcx
	mov	rbx,[expression_workspace.memory_start]
	and	[stored_position],0
    calm_match_with_pattern:
	cmp	rdi,[pattern_end]
	je	calm_end_of_pattern
	mov	ah,[rdi]
	cmp	ah,1Bh
	jne	calm_exact_match
    calm_wildcard_match:
	add	rdi,1+24
	cmp	rdi,[pattern_end]
	je	calm_required_wildcard_match
	cmp	byte [rdi],0BFh
	je	calm_optional_wildcard_match
    calm_required_wildcard_match:
	cmp	rsi,[line_end]
	je	calm_match_done
	call	calm_consume_whitespace
	jz	calm_match_done
	call	initialize_calm_wildcard
	mov	al,[rsi]
	mov	rcx,[rbx-sizeof.MatchedExcerpt+MatchedExcerpt.matcher]
	jrcxz	calm_standard_matcher
	call	rcx
	jc	calm_retract_match
	jmp	calm_wildcard_matched
    calm_standard_matcher:
	call	calm_consume_token
	jc	calm_match_done
	jmp	calm_wildcard_matched
    calm_optional_wildcard_match:
	call	initialize_calm_wildcard
	inc	rdi
	jmp	calm_wildcard_matched
    initialize_calm_wildcard:
	xchg	rdi,rbx
	lea	rdx,[expression_workspace]
	mov	ecx,sizeof.MatchedExcerpt
	call	reserve_workspace
	xchg	rdi,rbx
	mov	rax,[rdi-16]
	mov	rdx,[rdi-8]
	mov	rcx,[embedded_context]
	mov	[rbx+MatchedExcerpt.symbol_leaf],rax
	mov	[rbx+MatchedExcerpt.recognition_context],rcx
	mov	[rbx+MatchedExcerpt.matcher],rdx
	mov	[rbx+MatchedExcerpt.data_start],rsi
	add	rbx,sizeof.MatchedExcerpt
	test	rdx,rdx
	jnz	update_stored_position
	and	[stored_position],0
	retn
    update_stored_position:
	cmp	[stored_position],0
	jne	calm_match_position_stored
	mov	[stored_position],rsi
	mov	rcx,[embedded_context]
	mov	[stored_context],rcx
	mov	[stored_pattern],rdi
      calm_match_position_stored:
	retn
    calm_exact_match:
	cmp	rsi,[line_end]
	je	calm_end_of_text
	mov	al,[rsi]
	cmp	al,40h
	jne	found_token_to_match
	inc	rsi
	mov	rcx,[rsi+RecognitionContext.base_namespace]
	jrcxz	calm_update_match_context
	mov	rcx,rsi
      calm_update_match_context:
	mov	[embedded_context],rcx
	add	rsi,sizeof.RecognitionContext
	jmp	calm_exact_match
      found_token_to_match:
	call	update_stored_position
	cmp	al,20h
	je	calm_match_whitespace
	cmp	ah,20h
	je	calm_skip_pattern_whitespace
	cmpsb
	jne	calm_token_mismatch
	cmp	ah,1Ah
	je	calm_match_name_tokens
	cmp	ah,22h
	je	calm_match_string_tokens
	cmp	ah,27h
	je	calm_match_string_tokens
	cmp	ah,30h
	jne	calm_match_with_pattern
	mov	rcx,rsi
	mov	rdx,rdi
	lodsd
	add	rsi,rax
	mov	eax,[rdi]
	lea	rdi,[rdi+4+rax]
	cmp	byte [rdi],0BFh
	jne	calm_compare_token_contents
	inc	rdi
	jmp	calm_compare_token_contents
      calm_match_string_tokens:
	lodsq
	mov	rcx,rax
	mov	rdx,[rdi]
	add	rdi,8
      calm_compare_token_contents:
	cmp	rcx,rdx
	je	calm_match_with_pattern
	push	rsi rdi
	mov	rsi,rcx
	mov	rdi,rdx
	mov	ecx,[rsi]
	add	rcx,4
	repe	cmpsb
	pop	rdi rsi
	jne	calm_retract_match
	jmp	calm_match_with_pattern
      calm_match_name_tokens:
	lodsq
	mov	rcx,rax
	mov	rdx,[rdi]
	add	rdi,8
	cmp	byte [rdi],0BFh
	je	calm_case_insensitive_match
	cmp	rcx,rdx
	je	calm_match_with_pattern
	push	rsi rdi
	mov	rsi,rcx
	mov	rdi,rdx
	lodsd
	scasd
	jne	calm_name_mismatch
	mov	rcx,rax
	mov	eax,[rsi+rcx]
	cmp	eax,[rdi+rcx]
	jne	calm_name_mismatch
	repe	cmpsb
	jne	calm_name_mismatch
	pop	rdi rsi
	jmp	calm_match_with_pattern
      calm_name_mismatch:
	pop	rdi rsi
	jmp	calm_retract_match
      calm_case_insensitive_match:
	inc	rdi
	cmp	rcx,rdx
	je	calm_match_with_pattern
	push	rsi rdi
	mov	rsi,rcx
	mov	rdi,rdx
	lodsd
	scasd
	jne	calm_name_mismatch
	mov	rcx,rax
	mov	eax,[rsi+rcx+4]
	cmp	eax,[rdi+rcx+4]
	jne	calm_name_mismatch
	xor	eax,eax
      calm_compare_case_insensitively:
	lodsb
	mov	dl,[rbp+rax]
	mov	al,[rdi]
	inc	rdi
	cmp	dl,[rbp+rax]
	jne	name_mismatch
	loop	calm_compare_case_insensitively
	pop	rdi rsi
	jmp	calm_match_with_pattern
      calm_match_converted_number:
	call	convert_number_to_match
	jmp	calm_compare_token_contents
      calm_match_with_converted_number:
	xchg	rsi,rdi
	call	convert_number_to_match
	xchg	rsi,rdi
	jmp	calm_compare_token_contents
      calm_match_whitespace:
	cmp	ah,20h
	je	calm_optional_whitespace
	cmp	ah,0A0h
	je	calm_required_whitespace
	cmp	[stored_pattern],rdi
	jne	calm_retract_match
	call	calm_consume_whitespace
	jz	calm_match_done
	and	[stored_position],0
	jmp	calm_match_with_pattern
      calm_optional_whitespace:
	inc	rdi
	cmp	rdi,[pattern_end]
	je	calm_whitespace_matched
	cmp	byte [rdi],0A0h
	jne	calm_whitespace_matched
      calm_required_whitespace:
	inc	rdi
	cmp	rdi,[pattern_end]
	je	calm_whitespace_matched
	cmp	byte [rdi],20h
	jne	calm_whitespace_matched
	inc	rdi
      calm_whitespace_matched:
	call	calm_consume_whitespace
	jz	calm_end_of_text
	jmp	calm_match_with_pattern
      calm_skip_pattern_whitespace:
	inc	rdi
	jmp	calm_match_with_pattern
      calm_token_mismatch:
	cmp	ax,1A30h
	je	calm_match_converted_number
	cmp	ax,301Ah
	je	calm_match_with_converted_number
    calm_retract_match:
	xor	r11d,r11d
	mov	rsi,[stored_position]
	mov	[stored_position],r11
	mov	rcx,[stored_context]
	mov	[embedded_context],rcx
	mov	rdi,[stored_pattern]
	call	calm_consume_whitespace
	jz	calm_match_done
    calm_expand_wildcard_match:
	cmp	rbx,[expression_workspace.memory_start]
	je	calm_match_done
	cmp	[rbx-sizeof.MatchedExcerpt+MatchedExcerpt.matcher],0
	je	calm_wildcard_to_expand_ready
	sub	rbx,sizeof.MatchedExcerpt
	jmp	calm_expand_wildcard_match
      calm_wildcard_to_expand_ready:
	xor	ecx,ecx
	call	calm_consume_token
	jc	calm_match_done
    calm_wildcard_matched:
	mov	[rbx-sizeof.MatchedExcerpt+MatchedExcerpt.data_end],rsi
	jmp	calm_match_with_pattern
    calm_consume_whitespace:
	mov	al,[rsi]
	cmp	al,40h
	je	calm_consume_context_token
	cmp	al,20h
	jne	calm_whitespace_consumed
	inc	rsi
	cmp	rsi,[line_end]
	jne	calm_consume_whitespace
      calm_whitespace_consumed:
	retn
      calm_consume_context_token:
	inc	rsi
	mov	rcx,[rsi+RecognitionContext.base_namespace]
	jrcxz	calm_update_match_context_in_whitespace
	mov	rcx,rsi
      calm_update_match_context_in_whitespace:
	mov	[embedded_context],rcx
	add	rsi,sizeof.RecognitionContext
	cmp	rsi,[line_end]
	jne	calm_consume_whitespace
	retn
    calm_consume_token:
	mov	edx,[brackets]
	inc	rsi
      consume_token_content:
	cmp	al,dh
	je	consume_closing
	cmp	al,dl
	je	consume_opening
	cmp	al,1Ah
	je	consume_token_with_data
	cmp	al,22h
	je	consume_token_with_data
	cmp	al,27h
	je	consume_token_with_data
	cmp	al,30h
	je	consume_internal_token
	cmp	al,40h
	je	consume_context_token
	test	rcx,rcx
	jnz	consume_more
	retn
      consume_token_with_data:
	add	rsi,8
	test	rcx,rcx
	jnz	consume_more
	retn
      consume_internal_token:
	lodsd
	add	rsi,rax
	test	rcx,rcx
	jnz	consume_more
	retn
      consume_context_token:
	add	rsi,sizeof.RecognitionContext
	test	rcx,rcx
	jnz	consume_more
	retn
      consume_closing:
	sub	ecx,1
	jg	consume_more
	retn
      consume_opening:
	inc	rcx
      consume_more:
	cmp	rsi,[line_end]
	je	consume_unsatisfied
	lodsb
	jmp	consume_token_content
      consume_unsatisfied:
	stc
	retn
    calm_end_of_pattern:
	cmp	rsi,[line_end]
	je	calm_match_found
	lodsb
	cmp	al,20h
	je	calm_end_of_pattern
	cmp	al,40h
	jne	calm_another_token_to_match
	add	rsi,sizeof.RecognitionContext
	jmp	calm_end_of_pattern
      calm_another_token_to_match:
	dec	rsi
	cmp	[stored_position],0
	je	calm_expand_wildcard_match
	jmp	calm_retract_match
    calm_end_of_text:
	cmp	rdi,[pattern_end]
	je	calm_match_found
	mov	ah,[rdi]
	cmp	ah,1Bh
	je	calm_wildcard_match
	cmp	ah,20h
	jne	calm_match_done
	inc	rdi
	jmp	calm_end_of_text
    calm_match_found:
	or	[calm_result],1
	mov	rsi,rbx
	mov	[value_type],VALTYPE_SYMBOLIC
      calm_assign_matched_values:
	cmp	rsi,[expression_workspace.memory_start]
	je	calm_match_done
	sub	rsi,sizeof.MatchedExcerpt
	mov	rbx,[rsi+MatchedExcerpt.symbol_leaf]
	call	update_value_definition
	test	rdx,rdx
	jz	calm_assign_matched_values
	push	rsi
	mov	rax,[rsi+MatchedExcerpt.recognition_context]
	mov	rcx,[rsi+MatchedExcerpt.data_end]
	mov	rsi,[rsi+MatchedExcerpt.data_start]
	sub	rcx,rsi
	jz	calm_matched_value_ready
	test	rax,rax
	jz	calm_matched_value_ready
	push	rsi rcx rdx
	mov	rsi,rax
	lea	rdx,[assembly_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	add	rcx,1+sizeof.RecognitionContext
	call	reserve_workspace
	mov	al,40h
	stosb
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	rep	movsd
	pop	rdx rcx rsi
	rep	movsb
	mov	rcx,rdi
	mov	rsi,[assembly_workspace.memory_start]
	sub	rcx,rsi
      calm_matched_value_ready:
	call	assign_value
	pop	rsi
	jmp	calm_assign_matched_values
    calm_match_done:
	mov	rdx,[value]
	dec	[rdx+ValueDefinition.reference_count]
	pop	rsi
	jmp	calm_execution_unit

; specialized matcher
; in:
;  rsi - beginning of preprocessed token sequence to match
;  al = same as [rsi], the first byte of the token sequence
;  rbx - immediately after the related MatchedExcerpt in expression workspace
; out:
;  cf cleared when match found
;  rsi - end of the matched token sequence (in the same line segment, no embeddings)
;  [embedded_context] updated if there were context switch tokens in the matched sequence
; preserves: rbx, rdi
; notes:
;  MatchedExcerpt is updated by the caller, the matcher does not need to modify it;
;  at a given position, a specialized matcher gets only one attempt to match the text,
;  therefore it must be defined to consume a maximum sequence that meets the condition;
;  for the same reason it cannot be combined with other modifiers of wildcard behavior
match_quoted_string:
	cmp	al,22h
	je	quoted_string_matched
	cmp	al,27h
	je	quoted_string_matched
	stc
	retn
    quoted_string_matched:
	add	rsi,1+8
	retn
match_valid_identifier:
	mov	dl,SYMCLASS_EXPRESSION
	or	[symbol_definition],1
	push	rbx rdi
	call	identify_symbol
	jc	identifier_matching_done
	test	rbx,rbx
	jnz	identifier_matching_done
    identifier_matching_failed:
	stc
    identifier_matching_done:
	pop	rdi rbx
	retn
match_area_label:
	mov	cl,VALTYPE_AREA
	jmp	match_symbol_type
match_symbolic_variable:
	mov	cl,VALTYPE_SYMBOLIC
    match_symbol_type:
	mov	dl,SYMCLASS_EXPRESSION
	mov	[symbol_definition],0
	push	rbx rdi
	push	rcx
	call	identify_symbol
	pop	rcx
	jc	identifier_matching_done
	test	rbx,rbx
	jz	identifier_matching_failed
	call	get_available_value
	jc	identifier_matching_done
	cmp	cl,[rdx+ValueDefinition.type]
	je	identifier_matching_done
	stc
	jmp	identifier_matching_done
match_labeled_instruction:
	mov	dl,SYMCLASS_STRUCTURE
	jmp	match_defined_symbol
match_instruction:
	mov	dl,SYMCLASS_INSTRUCTION
    match_defined_symbol:
	mov	[symbol_definition],0
	push	rbx rdi
	push	rdx
	call	identify_symbol
	pop	rdx
	jc	identifier_matching_done
	test	rbx,rbx
	jz	identifier_matching_failed
	cmp	dl,[rbx+SymbolTree_Leaf.class]
	jne	identifier_matching_failed
	call	get_available_value
	jmp	identifier_matching_done
match_prior_symbolic_variable:
	mov	dl,SYMCLASS_EXPRESSION
	mov	[symbol_definition],0
	push	rbx rdi
	call	identify_symbol
	jc	identifier_matching_done
	test	rbx,rbx
	jz	identifier_matching_failed
	mov	rdx,[rbx+SymbolTree_Leaf.definition]
	test	rdx,rdx
	jz	identifier_matching_failed
	test	[rdx+ValueDefinition.flags],VAL_INTERNAL
	jnz	match_prior_value
	mov	ecx,[current_pass]
	cmp	[rdx+ValueDefinition.pass],ecx
	jne	identifier_matching_failed
    match_prior_value:
	cmp	[rdx+ValueDefinition.type],VALTYPE_SYMBOLIC
	je	identifier_matching_done
	jmp	identifier_matching_failed
match_prior_labeled_instruction:
	mov	dl,SYMCLASS_STRUCTURE
	jmp	match_prior_symbol
match_prior_instruction:
	mov	dl,SYMCLASS_INSTRUCTION
    match_prior_symbol:
	mov	[symbol_definition],0
	push	rbx rdi
	push	rdx
	call	identify_symbol
	pop	rdx
	jc	identifier_matching_done
	test	rbx,rbx
	jz	identifier_matching_failed
	cmp	dl,[rbx+SymbolTree_Leaf.class]
	jne	identifier_matching_failed
	mov	rdx,[rbx+SymbolTree_Leaf.definition]
	test	rdx,rdx
	jz	identifier_matching_failed
	test	[rdx+ValueDefinition.flags],VAL_INTERNAL
	jnz	identifier_matching_done
	mov	ecx,[current_pass]
	cmp	[rdx+ValueDefinition.pass],ecx
	je	identifier_matching_done
	jmp	identifier_matching_failed
match_number:
	cmp	al,'#'
	jne	get_number_to_match
	xor	ecx,ecx
	call	check_concatenation
	jnc	match_number
    get_number_to_match:
	cmp	al,30h
	je	assess_number
	cmp	al,1Ah
	jne	no_number_matched
	call	detect_numeric_symbol
	jnc	no_number_matched
    assess_number:
	push	rbx rdi
	call	get_literal
	pop	rdi rbx
	test	rdx,rdx
	jnz	number_matched
    no_number_matched:
	stc
    number_matched:
	retn
match_expression:
	push	rbx rdi
	xor	eax,eax
	mov	[number_of_enclosings],eax
	mov	[value_position],rax
    match_expression_operator:
	mov	[operation_argument_expected],1
    continue_expression_matching:
	mov	rax,rsi
	cmp	[number_of_line_embeddings],0
	je	keep_expression_position
	call	warp_to_next_symbol
	mov	rax,rsi
	cmp	[number_of_line_embeddings],0
	je	keep_expression_position
	xor	eax,eax
    keep_expression_position:
	mov	[previous_symbol_end],rax
	mov	rax,[embedded_context]
	mov	[matched_context],rax
	call	get_component
	jc	stop_expression_matching
	cmp	al,'('
	je	match_subexpression_start
	cmp	al,')'
	je	match_subexpression_end
	cmp	al,30h
	je	match_operation_argument
	cmp	al,22h
	je	match_operation_argument
	cmp	al,2Eh
	je	match_operation_argument
	cmp	al,1Ah
	je	match_expression_symbol
	movzx	eax,al
	shl	eax,3
	add	rax,[operator_table]
	mov	rdx,[rax]
	test	rdx,rdx
	jz	stop_expression_matching
	mov	rcx,rdx
    select_operator_to_match:
	cmp	[rcx+ValueDefinition.type],VALTYPE_NATIVE_COMMAND
	jne	match_non_operator
	test	[rcx+ValueDefinition.attribute],OPERATOR_UNARY
	setnz	al
	xor	al,[operation_argument_expected]
	jz	match_expression_operator
	mov	rcx,[rcx+ValueDefinition.previous]
	test	rcx,rcx
	jnz	select_operator_to_match
    stop_expression_matching:
	cmp	[number_of_line_embeddings],0
	je	verify_expression_match
	mov	rsi,[line_end]
	call	warp_to_next_symbol
	jmp	stop_expression_matching
    match_expression_symbol:
	test	rdx,rdx
	jz	match_operation_argument
	mov	rcx,rdx
	jmp	select_operator_to_match
    match_non_operator:
	cmp	[rdx+ValueDefinition.type],VALTYPE_NATIVE_COMPARATOR
	je	stop_expression_matching
    match_operation_argument:
	xor	r11d,r11d
	mov	al,[operation_argument_expected]
	mov	[operation_argument_expected],r11b
	test	al,al
	jz	stop_expression_matching
	jmp	continue_expression_matching
    match_subexpression_start:
	cmp	[operation_argument_expected],0
	je	stop_expression_matching
	inc	[number_of_enclosings]
	jmp	match_expression_operator
    match_subexpression_end:
	cmp	[operation_argument_expected],0
	jne	stop_expression_matching
	cmp	[number_of_enclosings],0
	je	stop_expression_matching
	dec	[number_of_enclosings]
	jmp	continue_expression_matching
    verify_expression_match:
	cmp	[operation_argument_expected],0
	jne	no_expression_match
	cmp	[number_of_enclosings],0
	jne	no_expression_match
	mov	rax,[previous_symbol_end]
	test	rax,rax
	jz	no_expression_match
	mov	rsi,rax
	mov	rax,[matched_context]
	mov	[embedded_context],rax
	pop	rdi rbx
	retn
    no_expression_match:
	pop	rdi rbx
	stc
	retn

calm_compute:
	lodsq
	mov	[label_leaf],rax
	lodsd
	add	rax,rsi
	push	rax
	mov	rdi,[calculation_workspace.memory_start]
	and	[value_position],0
	call	calculate_parsed_expression
	call	pop_terms
	jc	calm_compute_done
	mov	al,byte [rdi+ExpressionTerm.attributes]
	cmp	al,EXPR_STRING
	je	calm_computed_string
	cmp	al,EXPR_FLOAT
	je	calm_computed_float
	call	convert_terms_to_numeric_value
	mov	[value_type],VALTYPE_NUMERIC
    calm_computed_value_ready:
	mov	rdi,rcx
	mov	rbx,[label_leaf]
	call	update_value_definition
	test	rdx,rdx
	jz	calm_compute_done
	mov	rcx,rdi
	call	assign_value
    calm_compute_done:
	pop	rsi
	jmp	calm_execution_unit
    calm_computed_string:
	call	get_term_value
	mov	rsi,rdx
	mov	ecx,[rsi]
	add	rcx,4
	mov	[value_type],VALTYPE_STRING
	jmp	calm_computed_value_ready
    calm_computed_float:
	call	get_term_value
	mov	rsi,rdx
	mov	ecx,sizeof.FloatData
	mov	[value_type],VALTYPE_FLOAT
	jmp	calm_computed_value_ready

calm_check:
	lodsd
	test	eax,eax
	jz	calm_execution_unit
	js	calm_check
    calm_evaluate_logical_value:
	call	evaluate_stored_logical_value
	mov	[calm_result],al
	mov	r10d,[rsi-4]
	add	rsi,r10
    find_next_logical_value:
	lodsd
	test	eax,eax
	jz	calm_execution_unit
	jns	next_logical_value_found
	cmp	eax,BOOL_NEG
	jne	find_next_logical_value
	xor	[calm_result],1
	jmp	find_next_logical_value
    next_logical_value_found:
	mov	rbx,rsi
	xor	ecx,ecx
    skip_next_logical_value:
	inc	rcx
	add	rsi,rax
    skip_logical_operator:
	lodsd
	assert	BOOL_NEG = -1
	cmp	eax,BOOL_NEG
	jg	skip_next_logical_value
	je	skip_logical_operator
	dec	rcx
	jnz	skip_logical_operator
	cmp	eax,BOOL_AND
	je	calm_and
    calm_or:
	cmp	[calm_result],0
	jne	find_next_logical_value
	mov	rsi,rbx
	jmp	calm_evaluate_logical_value
    calm_and:
	cmp	[calm_result],0
	je	find_next_logical_value
	mov	rsi,rbx
	jmp	calm_evaluate_logical_value

calm_jyes:
	cmp	[calm_result],0
	jne	calm_jump
	add	rsi,8
	jmp	calm_execution_unit
calm_jno:
	cmp	[calm_result],0
	je	calm_jump
	add	rsi,8
	jmp	calm_execution_unit
calm_jump:
	lodsq
	mov	rdx,[calm_value]
	add	rax,[rdx+ValueDefinition.value]
	mov	rsi,rax
	jmp	calm_execution_unit

calm_assemble:
	lodsq
	mov	rbx,rax
	mov	eax,[current_pass]
	mov	[rbx+SymbolTree_Leaf.last_use_pass],eax
	mov	rax,[rbx+SymbolTree_Leaf.branch]
	mov	[instruction_branch],rax
	call	use_available_value
	jc	calm_undefined_symbol
	mov	al,[rdx+ValueDefinition.type]
	cmp	al,VALTYPE_SYMBOLIC
	jne	calm_invalid_value
	call	create_source_entry
	jc	calm_assemble_exceeded_stack_limit
	mov	[rbx+SourceEntry.type],SOURCE_MACRO
	or	[rbx+SourceEntry.flags],SRCF_PREPROCESSED
	mov	[rbx+SourceEntry.text],rdx
	or	[rdx+ValueDefinition.flags],VAL_IN_USE
	inc	[rdx+ValueDefinition.reference_count]
	mov	eax,[calm_instruction_number]
	mov	[rbx-sizeof.SourceEntry+SourceEntry.line_number],eax
	mov	rdx,[rbx-sizeof.SourceEntry+SourceEntry.text]
	mov	rcx,[rdx+ValueDefinition.value]
	sub	rsi,rcx
	mov	[rbx-sizeof.SourceEntry+SourceEntry.offset],esi
	mov	rax,[rbx-sizeof.SourceEntry+SourceEntry.local_namespace]
	mov	[rbx+SourceEntry.local_namespace],rax
	mov	al,[calm_result]
	mov	[rbx-sizeof.SourceEntry+SourceEntry.saved_result],al
	mov	rcx,[instruction_branch]
	test	rcx,rcx
	jz	assembly_line
	mov	[rbx+SourceEntry.name],rcx
	or	[rbx+SourceEntry.name_length],-1
	jmp	assembly_line
    calm_undefined_symbol:
	lea	rdx,[_undefined_symbol]
	jmp	calm_execution_error
    calm_invalid_value:
	lea	rdx,[_invalid_symbol_value]
	jmp	calm_execution_error
    calm_assemble_exceeded_stack_limit:
	lea	rdx,[_stack_limit_exceeded]
    calm_execution_error:
	call	register_error
	jmp	calm_execution_unit

calm_transform:
	mov	[calm_result],0
	lodsq
	mov	[label_leaf],rax
	mov	rbx,rax
	lodsq
	mov	[transforming_namespace],rax
	call	get_available_value
	jc	calm_undefined_symbol
	cmp	[rdx+ValueDefinition.type],VALTYPE_SYMBOLIC
	jne	calm_invalid_value
	push	rsi
	call	clear_line_embeddings
	mov	rsi,[rdx+ValueDefinition.value]
	mov	[line_start],rsi
	xor	eax,eax
	mov	[embedded_context],rax
	mov	[line_context],rax
	mov	ecx,[rdx+ValueDefinition.value_length]
	add	rcx,rsi
	mov	[line_end],rcx
	mov	rdi,[assembly_workspace.memory_start]
	mov	[hidden_context],0
    transform_symbolic_value:
	and	[symbol_definition],0
	mov	dl,SYMCLASS_EXPRESSION
	push	rdi
	mov	rax,[embedded_context]
	mov	[line_context],rax
	mov	rbx,[transforming_namespace]
	test	rbx,rbx
	jz	transform_identify
	call	identify_symbol_in_namespace
	jmp	transform_identification_done
    transform_identify:
	call	identify_symbol
    transform_identification_done:
	jc	symbolic_value_transformed
	test	rdi,rdi
	jnz	ready_to_transform
	call	skip_literal
	xor	ebx,ebx
    ready_to_transform:
	pop	rdi
	test	rbx,rbx
	jz	untransformed_literal
	mov	[further_whitespace],ecx
	call	get_available_value
	jc	untransformed_literal
	cmp	[rdx+ValueDefinition.type],VALTYPE_SYMBOLIC
	jne	untransformed_literal
	mov	eax,[current_pass]
	mov	[rbx+SymbolTree_Leaf.last_use_pass],eax
	mov	[calm_result],1
	mov	[line_start],rsi
	mov	rsi,[rdx+ValueDefinition.value]
	mov	ecx,[rdx+ValueDefinition.value_length]
	mov	rbx,rcx
	mov	r10d,[further_whitespace]
	add	rcx,r10
	add	rcx,1+sizeof.RecognitionContext
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	test	rbx,rbx
	jz	symbol_transformed
	mov	al,[hidden_context]
	mov	[hidden_context],1
	test	al,al
	jnz	reset_hidden_context
	cmp	[line_context],0
	je	copy_transformed_value
    reset_hidden_context:
	xor	edx,edx
	call	reset_transformed_context
    copy_transformed_value:
	mov	rcx,rbx
	rep	movsb
    symbol_transformed:
	mov	ecx,[further_whitespace]
	mov	al,20h
	rep	stosb
	mov	rsi,[line_start]
	jmp	transform_symbolic_value
    untransformed_literal:
	mov	rcx,rsi
	mov	rsi,[line_start]
	mov	[line_start],rcx
	sub	rcx,rsi
	mov	rbx,rcx
	add	rcx,1+sizeof.RecognitionContext
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	xor	r11d,r11d
	mov	al,[hidden_context]
	mov	[hidden_context],r11b
	test	al,al
	jz	copy_untransformed_literal
	mov	rdx,[line_context]
	call	reset_transformed_context
    copy_untransformed_literal:
	mov	rcx,rbx
	rep	movsb
	jmp	transform_symbolic_value
    reset_transformed_context:
	mov	al,40h
	cmp	[rsi],al
	je	transformed_context_ok
	stosb
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	test	rdx,rdx
	jz	clear_transformed_context
	xchg	rsi,rdx
	rep	movsd
	mov	rsi,rdx
      transformed_context_ok:
	retn
      clear_transformed_context:
	xor	eax,eax
	rep	stosd
	retn
    symbolic_value_transformed:
	pop	rdi
	cmp	[calm_result],0
	je	calm_transform_done
	mov	rbx,[label_leaf]
	call	update_value_definition
	test	rdx,rdx
	jz	calm_transform_done
	mov	rsi,[assembly_workspace.memory_start]
	mov	rcx,rdi
	sub	rcx,rsi
	mov	[value_type],VALTYPE_SYMBOLIC
	call	assign_value
    calm_transform_done:
	pop	rsi
	jmp	calm_execution_unit

calm_stringify:
	lodsq
	mov	[label_leaf],rax
	mov	rbx,rax
	call	get_available_value
	jc	calm_undefined_symbol
	mov	al,[rdx+ValueDefinition.type]
	cmp	al,VALTYPE_SYMBOLIC
	jne	calm_invalid_value
	mov	rax,[rdx+ValueDefinition.value]
	mov	[symbol_value_start],rax
	mov	ecx,[rdx+ValueDefinition.value_length]
	add	rcx,rax
	mov	[symbol_value_end],rcx
	push	rsi
	call	convert_symbolic_value_to_string
	mov	rdi,rcx
	mov	rbx,[label_leaf]
	call	update_value_definition
	test	rdx,rdx
	jz	calm_stringify_done
	mov	rcx,rdi
	mov	[value_type],VALTYPE_STRING
	call	assign_value
    calm_stringify_done:
	pop	rsi
	jmp	calm_execution_unit

calm_publish_constant:
	lea	rdi,[create_constant_value_definition]
	jmp	calm_publish
calm_publish_stack:
	lea	rdi,[create_value_definition]
	jmp	calm_publish
calm_publish_variable:
	lea	rdi,[update_value_definition]
    calm_publish:
	lodsq
	mov	rbx,rax
	lodsq
	mov	[label_leaf],rax
	call	use_available_value
	jc	calm_undefined_symbol
	mov	al,[rdx+ValueDefinition.type]
	cmp	al,VALTYPE_SYMBOLIC
	jne	calm_invalid_value
	push	rsi rdi
	call	clear_line_embeddings
	mov	rsi,[rdx+ValueDefinition.value]
	mov	[line_start],rsi
	mov	ecx,[rdx+ValueDefinition.value_length]
	add	rcx,rsi
	mov	[line_end],rcx
	or	[symbol_definition],1
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	mov	rax,rsi
	pop	rdi rsi
	jc	calm_invalid_identifier
	test	rbx,rbx
	jz	calm_invalid_identifier
	cmp	rax,[line_end]
	jne	calm_invalid_identifier
	mov	r11,[label_leaf]
	mov	[label_leaf],rbx
	mov	rbx,r11
	call	use_available_value
	jc	calm_undefined_symbol
	mov	al,[rdx+ValueDefinition.type]
	cmp	al,VALTYPE_SYMBOLIC
	jb	calm_invalid_value
	cmp	al,VALTYPE_PLAIN
	je	calm_value_type_ok
	cmp	al,VALTYPE_AREA
	ja	calm_invalid_value
    calm_value_type_ok:
	mov	[value_type],al
	mov	[value],rdx
	mov	rbx,[label_leaf]
	call	rdi
	test	rdx,rdx
	jz	calm_execution_unit
	push	rsi
	mov	rax,[value]
	mov	rsi,[rax+ValueDefinition.value]
	mov	ecx,[rax+ValueDefinition.value_length]
	call	assign_value
	pop	rsi
	jmp	calm_execution_unit
    calm_invalid_identifier:
	lea	rdx,[_invalid_identifier]
	call	register_error
	jmp	calm_execution_unit

calm_take_any:
	lodsq
	mov	rdi,rax
	lodsq
	mov	rbx,rax
    calm_take_ready:
	xor	edx,edx
	call	remove_value_definition
	setnc	[calm_result]
	jmp	calm_execution_unit
calm_take_symbolic:
	lodsq
	mov	rdi,rax
	lodsq
	mov	rbx,rax
	mov	rax,[rbx+SymbolTree_Leaf.definition]
	test	rax,rax
	jz	calm_take_ready
	cmp	[rax+ValueDefinition.type],VALTYPE_SYMBOLIC
	je	calm_take_ready
	mov	[calm_result],0
	jmp	calm_execution_unit

calm_display:
	call	compute_calm_constant
	jc	calm_execution_unit
	cmp	al,EXPR_STRING
	je	calm_display_string
	cmp	al,EXPR_NUMBER
	je	calm_display_character
    calm_invalid_argument:
	lea	rdx,[_invalid_argument]
	call	register_error
	jmp	calm_execution_unit
    calm_display_string:
	call	display_string_data
	jmp	calm_execution_unit
    calm_display_character:
	call	display_single_byte_data
	jmp	calm_execution_unit

calm_err:
	call	compute_calm_constant
	jc	calm_execution_unit
	cmp	al,EXPR_STRING
	jne	calm_invalid_argument
	call	register_volatile_error
	test	rdx,rdx
	jz	calm_execution_unit
	or	[rdx+Error.flags],ERR_CUSTOM
	jmp	calm_execution_unit

calm_emit:
	call	compute_calm_constant
	jc	calm_invalid_data_unit
	cmp	al,EXPR_NUMBER
	jne	calm_invalid_data_unit
	lea	rdi,[data_unit_length]
	mov	ecx,4
	call	fit_value
	jc	calm_invalid_data_unit
	jns	calm_emit_data
    calm_invalid_data_unit:
	lea	rdx,[_invalid_argument]
	call	register_error
	mov	[data_unit_length],1
    calm_emit_data:
	lodsd
	test	rax,rax
	jz	calm_reserve_data
	add	rax,rsi
	push	rax
	mov	rdi,[calculation_workspace.memory_start]
	and	[value_position],0
	call	calculate_parsed_expression
	pop	rsi
	call	pop_terms
	jc	calm_execution_unit
	push	rdi
	mov	ecx,[data_unit_length]
	call	initialize_output
	mov	r11,[rsp]
	mov	[rsp],rdi
	mov	rdi,r11
	call	get_calculated_constant_value
	pop	rdi
	cmp	al,EXPR_FLOAT
	je	calm_emit_float
	cmp	al,EXPR_STRING
	je	calm_emit_string
	cmp	al,EXPR_NUMBER
	jne	calm_emit_invalid
	mov	ecx,[data_unit_length]
	call	fit_value
	jnc	calm_execution_unit
    calm_emit_does_not_fit:
	call	clear_data_unit
    calm_emit_out_of_range:
	lea	rdx,[_value_out_of_range]
	call	register_error
	jmp	calm_execution_unit
    calm_emit_invalid:
	call	clear_data_unit
	jmp	calm_invalid_argument
    calm_emit_string:
	mov	eax,[data_unit_length]
	mov	ecx,[rdx]
	sub	rax,rcx
	jc	calm_emit_does_not_fit
	xchg	rsi,rdx
	add	rsi,4
	rep	movsb
	mov	rcx,rax
	xor	al,al
	rep	stosb
	mov	rsi,rdx
	jmp	calm_execution_unit
    calm_emit_float:
	push	rsi
	mov	rsi,rdx
	mov	ecx,[data_unit_length]
	call	fit_float
	pop	rsi
	jmp	calm_execution_unit
    calm_reserve_data:
	mov	ecx,[data_unit_length]
	call	uninitialized_output
	jmp	calm_execution_unit
    compute_calm_constant:
	lodsd
	test	rax,rax
	jz	calm_constant_invalid
	add	rax,rsi
	push	rax
	mov	rdi,[calculation_workspace.memory_start]
	and	[value_position],0
	call	calculate_parsed_expression
	pop	rsi
	call	pop_terms
	jc	calm_constant_invalid
	call	get_calculated_constant_value
	clc
	retn
      calm_constant_invalid:
	stc
	retn

calm_load:
	lodsq
	mov	[label_leaf],rax
	lodsd
	add	rax,rsi
	push	rax
	mov	rdi,rsi
	and	[value_position],0
	call	get_area_value
	pop	rsi
	jc	calm_load_area_invalid
	mov	[data_area_symbol],rbx
	mov	[data_area],rdx
	call	compute_calm_constant
	jc	calm_load_offset_invalid
	cmp	al,EXPR_NUMBER
	jne	calm_load_offset_invalid
	lea	rdi,[data_offset]
	mov	ecx,4
	call	fit_value
	jc	calm_load_offset_invalid
	js	calm_load_offset_invalid
	call	compute_calm_constant
	jc	calm_load_length_invalid
	cmp	al,EXPR_NUMBER
	jne	calm_load_length_invalid
	lea	rdi,[value_length]
	mov	ecx,4
	call	fit_value
	jc	calm_load_length_invalid
	js	calm_load_length_invalid
	mov	rbx,[label_leaf]
	call	update_value_definition
	test	rdx,rdx
	jz	calm_execution_unit
	mov	ecx,[value_length]
	add	rcx,4
	mov	[value_type],VALTYPE_STRING
	push	rdx rsi
	xor	esi,esi
	call	assign_value
	mov	rdi,[rdx+ValueDefinition.value]
	mov	eax,[value_length]
	mov	rcx,rax
	stosd
	mov	rdx,[data_area]
	call	load_from_area
	pop	rsi rdx
	jnc	calm_execution_unit
	mov	[rdx+ValueDefinition.value_length],4
	mov	rdi,[rdx+ValueDefinition.value]
	and	dword [rdi],0
	jmp	calm_execution_unit
    calm_load_area_invalid:
	lodsd
	add	rsi,rax
    calm_load_offset_invalid:
	lodsd
	add	rsi,rax
    calm_load_length_invalid:
	jmp	calm_invalid_argument
calm_load_from_output:
	lodsq
	mov	[label_leaf],rax
	call	compute_calm_constant
	jc	calm_load_offset_invalid
	cmp	al,EXPR_NUMBER
	jne	calm_load_offset_invalid
	lea	rdi,[file_offset]
	mov	ecx,8
	call	fit_value
	jc	calm_load_offset_invalid
	js	calm_load_offset_invalid
	call	compute_calm_constant
	jc	calm_load_length_invalid
	cmp	al,EXPR_NUMBER
	jne	calm_load_length_invalid
	lea	rdi,[value_length]
	mov	ecx,4
	call	fit_value
	jc	calm_load_length_invalid
	js	calm_load_length_invalid
	mov	rbx,[label_leaf]
	call	update_value_definition
	test	rdx,rdx
	jz	calm_execution_unit
	mov	ecx,[value_length]
	add	rcx,4
	mov	[value_type],VALTYPE_STRING
	push	rsi
	xor	esi,esi
	call	assign_value
	mov	rdi,[rdx+ValueDefinition.value]
	mov	eax,[value_length]
	mov	rcx,rax
	stosd
	push	rdx
	call	read_from_output
	pop	rdx rsi
	mov	ecx,[value_length]
	test	rcx,rcx
	jz	calm_execution_unit
	sub	[rdx+ValueDefinition.value_length],ecx
	mov	rdi,[rdx+ValueDefinition.value]
	sub	[rdi],ecx
    calm_address_out_of_range:
	lea	rdx,[_address_out_of_range]
	call	register_error
	jmp	calm_execution_unit

calm_store:
	lodsd
	add	rax,rsi
	push	rax
	mov	rdi,rsi
	and	[value_position],0
	call	get_area_value
	pop	rsi
	jc	calm_store_area_invalid
	mov	[data_area_symbol],rbx
	mov	[data_area],rdx
	call	compute_calm_constant
	jc	calm_store_offset_invalid
	cmp	al,EXPR_NUMBER
	jne	calm_store_offset_invalid
	lea	rdi,[data_offset]
	mov	ecx,4
	call	fit_value
	jc	calm_store_offset_invalid
	js	calm_store_offset_invalid
	call	compute_calm_constant
	jc	calm_store_length_invalid
	cmp	al,EXPR_NUMBER
	jne	calm_store_length_invalid
	lea	rdi,[value_length]
	mov	ecx,4
	call	fit_value
	jc	calm_store_length_invalid
	js	calm_store_length_invalid
	call	prepare_area_to_write
	jc	calm_store_not_possible
	push	rdi
	call	compute_calm_constant
	pop	rdi
	jc	calm_store_value_invalid
	mov	ecx,[value_length]
	cmp	al,EXPR_STRING
	je	calm_store_string
	cmp	al,EXPR_NUMBER
	jne	calm_store_value_invalid
	call	fit_value
	jc	calm_emit_out_of_range
	jmp	calm_execution_unit
    calm_store_string:
	mov	rax,rcx
	mov	ecx,[rdx]
	sub	rax,rcx
	jc	calm_emit_out_of_range
	push	rsi
	lea	rsi,[rdx+4]
	rep	movsb
	xchg	rcx,rax
	rep	stosb
	pop	rsi
	jmp	calm_execution_unit
    calm_store_area_invalid:
	lodsd
	add	rsi,rax
    calm_store_offset_invalid:
	lodsd
	add	rsi,rax
    calm_store_length_invalid:
	lodsd
	add	rsi,rax
    calm_store_value_invalid:
	jmp	calm_invalid_argument
    calm_store_not_possible:
	lodsd
	add	rsi,rax
	jmp	calm_execution_unit
calm_store_in_output:
	call	compute_calm_constant
	jc	calm_store_offset_invalid
	cmp	al,EXPR_NUMBER
	jne	calm_store_offset_invalid
	lea	rdi,[file_offset]
	mov	ecx,8
	call	fit_value
	jc	calm_store_offset_invalid
	js	calm_store_offset_invalid
	call	compute_calm_constant
	jc	calm_store_length_invalid
	cmp	al,EXPR_NUMBER
	jne	calm_store_length_invalid
	lea	rdi,[value_length]
	mov	ecx,4
	call	fit_value
	jc	calm_store_length_invalid
	js	calm_store_length_invalid
	call	compute_calm_constant
	mov	ecx,[value_length]
	cmp	al,EXPR_STRING
	je	try_exact_store
	cmp	al,EXPR_NUMBER
	jne	calm_store_value_invalid
    try_exact_store:
	cmp	ecx,[rdx]
	jne	indirect_store
	push	rsi
	lea	rsi,[rdx+4]
	jmp	calm_rewrite_output
    indirect_store:
	push	rax rcx rdx
	lea	rdx,[assembly_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	call	reserve_workspace
	pop	rdx rcx rax
	cmp	al,EXPR_STRING
	je	calm_store_string_in_output
	call	fit_value
	jc	calm_emit_out_of_range
	push	rsi
    calm_store_finish:
	mov	rsi,[assembly_workspace.memory_start]
    calm_rewrite_output:
	call	rewrite_output
	pop	rsi
	cmp	[value_length],0
	jne	calm_address_out_of_range
	jmp	calm_execution_unit
    calm_store_string_in_output:
	mov	rax,rcx
	mov	ecx,[rdx]
	sub	rax,rcx
	jc	calm_emit_out_of_range
	push	rsi
	lea	rsi,[rdx+4]
	rep	movsb
	xchg	rcx,rax
	rep	stosb
	jmp	calm_store_finish

calm_call:
	lodsq
	mov	rbx,rax
	mov	eax,[current_pass]
	mov	[rbx+SymbolTree_Leaf.last_use_pass],eax
	mov	rax,[rbx+SymbolTree_Leaf.branch]
	mov	[instruction_branch],rax
	call	use_available_value
	jc	calm_call_undefined
	mov	al,[rdx+ValueDefinition.type]
	cmp	al,VALTYPE_CALM
	jne	calm_call_invalid
	call	create_source_entry
	jc	calm_call_exceeded_stack_limit
	xor	r11d,r11d
	mov	eax,[calm_instruction_number]
	mov	[calm_instruction_number],r11d
	mov	[rbx-sizeof.SourceEntry+SourceEntry.line_number],eax
	mov	rax,[parameter_namespace]
	mov	[rbx+SourceEntry.local_namespace],rax
	mov	rcx,[instruction_branch]
	test	rcx,rcx
	jz	called_name_ok
	mov	[rbx+SourceEntry.name],rcx
	or	[rbx+SourceEntry.name_length],-1
     called_name_ok:
	mov	[rbx+SourceEntry.type],SOURCE_CALM
	mov	[rbx+SourceEntry.text],rdx
	or	[rdx+ValueDefinition.flags],VAL_IN_USE
	inc	[rdx+ValueDefinition.reference_count]
	mov	rdi,rsi
	mov	rsi,[rdx+ValueDefinition.value]
	mov	eax,[rsi+CompiledMacroHeader.literals_offset]
	add	rax,rsi
	mov	[calm_value],rdx
	mov	[calm_literals],rax
	add	rsi,sizeof.CompiledMacroHeader
	push	rbx
     process_call_arguments:
	mov	rax,[rsi]
	inc	rax
	cmp	rax,1
	jbe	call_arguments_ready
	mov	rbx,[rdi]
	test	rbx,rbx
	jz	omitted_call_argument
	add	rdi,8
	cmp	rbx,-1
	je	omitted_call_argument
	call	use_available_value
	jc	missing_argument_value
	cmp	[rdx+ValueDefinition.type],VALTYPE_NATIVE_COMMAND
	jae	unassignable_value
	push	rdx
	mov	rbx,[rsi+CompiledMacroArgument.symbol_leaf]
	call	update_value_definition
	pop	rax
	push	rsi rdi
	mov	rsi,[rax+ValueDefinition.value]
	mov	ecx,[rax+ValueDefinition.value_length]
	mov	al,[rax+ValueDefinition.type]
	cmp	al,VALTYPE_ELEMENT
	je	assign_element
	cmp	al,VALTYPE_AREA
	je	assign_element
      assign_call_argument:
	test	rdx,rdx
	jz	call_argument_assigned
	mov	[value_type],al
	call	assign_value
      call_argument_assigned:
	pop	rdi rsi
      next_call_argument:
	add	rsi,sizeof.CompiledMacroArgument
	jmp	process_call_arguments
      missing_argument_value:
	lea	rdx,[_undefined_symbol]
	call	register_error
	jmp	next_call_argument
      unassignable_value:
	lea	rdx,[_invalid_symbol_value]
	call	register_error
	jmp	next_call_argument
      omitted_call_argument:
	mov	rbx,[rsi+CompiledMacroArgument.symbol_leaf]
	call	update_value_definition
	push	rsi rdi
	mov	ecx,[rsi+CompiledMacroArgument.default_value_length]
	mov	esi,[rsi+CompiledMacroArgument.default_value_offset]
	add	rsi,[calm_literals]
	mov	al,VALTYPE_SYMBOLIC
	cmp	ecx,-1
	jne	assign_call_argument
	inc	rcx
	push	rdx
	lea	rdx,[_invalid_argument]
	call	register_error
	pop	rdx
	jmp	assign_call_argument
     assign_element:
	mov	rcx,[rdi-8]
	mov	rdi,[assembly_workspace.memory_start]
	mov	rsi,rdi
	xor	eax,eax
	stosd
	mov	rax,rcx
	stosq
	xor	eax,eax
	inc	rax
	stosd
	stosb
	dec	rax
	stosq
	mov	ecx,25
	mov	al,VALTYPE_NUMERIC
	jmp	assign_call_argument
     call_arguments_ready:
	add	rsi,8
	mov	rax,[rdi]
	add	rdi,8
	test	rax,rax
	jz	call_arguments_ok
	lea	rdx,[_invalid_argument]
	call	register_error
       skip_excess_arguments:
	mov	rax,[rdi]
	add	rdi,8
	test	rax,rax
	jnz	skip_excess_arguments
     call_arguments_ok:
	pop	rbx
	mov	rax,[rbx-sizeof.SourceEntry+SourceEntry.text]
	mov	rcx,[rax+ValueDefinition.value]
	sub	rdi,rcx
	mov	[rbx-sizeof.SourceEntry+SourceEntry.offset],edi
	mov	al,[calm_result]
	mov	[rbx-sizeof.SourceEntry+SourceEntry.saved_result],al
	jmp	calm_execution_unit
     calm_call_undefined:
	lea	rdx,[_undefined_symbol]
	jmp	calm_call_error
     calm_call_invalid:
	lea	rdx,[_invalid_symbol_value]
	jmp	calm_call_error
     calm_call_exceeded_stack_limit:
	lea	rdx,[_stack_limit_exceeded]
     calm_call_error:
	call	register_error
       skip_call_arguments:
	lodsq
	test	rax,rax
	jnz	skip_call_arguments
	jmp	calm_execution_unit
