struct DirectiveBlock
	type db ?			; DBLOCK_#
	subtype db ?			; CTRL_# for DBLOCK_CONTROL
	flags db ?			; CTRLF_# for DBLOCK_CONTROL
	reserved db ?
	reserved2 dw ?
	prior_assembly_mode db ?
	prior_special_parameters db ?
	prior_counter_position dd ?
	parameter_namespace dq ?
	parameter dq ?			; pointer to first BlockParameter
	length_of_data dd ?
ends

struct BlockParameter
	symbol dq ?			; pointer to SymbolTree_Leaf
	definition dq ?		; pointer to ValueDefinition
	next dq ?			; pointer to another BlockParameter
ends

struct NamespaceData
	prior_namespace dq ?
	prior_label dq ?
ends

struct VirtualBlockData
	outer_area dq ?
	shift_tracking db ?
ends

struct ConditionalRepeatData
	condition_length dd ?
ends

struct RepeatData
	limit_length dd ?
	index_position dd ?
ends

struct MacroData
	nesting_counter dd ?
ends

struct SymbolSubstitution
	symbol_start dq ?
	symbol_end dq ?
	value_start dq ?
	value_end dq ?
	leftover_context dq ?
ends

struct MatchedParameter
	pattern dq ?
	assembly_position dq ?
ends

DBLOCK_CLOSED = 0
DBLOCK_NAMESPACE = 1
DBLOCK_CONTROL = 2
DBLOCK_MACRO = 3
DBLOCK_VIRTUAL = 4
DBLOCK_CALMINSTRUCTION = 5
DBLOCK_POSTPONED = 8
DBLOCK_SUSPENDED = 9

CTRL_IF = 0
CTRL_WHILE = 2
CTRL_REPEAT = 3
CTRL_IRP = 4
CTRL_IRPV = 5
CTRL_MATCH = 6
CTRL_RMATCH = 7
CTRL_POSTPONE = 9

CTRLF_INACTIVE = 1
CTRLF_BREAKABLE = 2
CTRLF_HAS_REPEAT_DATA = 4
CTRLF_HAS_WRITABLE_INDEX = 8
CTRLF_ALLOWS_ELSE = 16
CTRLF_SUSPENDED = 32

add_directive_block:
; in:
;  dl = DBLOCK_#
;  rcx = length of additional data
; out: rdi - new DirectiveBlock
; note: area for additional data is placed below the DirectiveBlock structure
; preserves: rbx, rdx, rsi
	; Include the rounded payload and the entire source snapshot.
	; Use the live stack offset, excluding unused capacity.
	add	rcx,3
	jc	out_of_memory
	and	rcx,-4
	push	rsi rcx
	mov	rsi,[source_context]
	mov	eax,[rsi+SourceContext.number_of_entries]
	imul	rax,sizeof.SourceEntry
	add	rax,sizeof.SourceContext + sizeof.DirectiveBlock
	add	rcx,rax
	jc	out_of_memory
	mov	rdi,[directives_stack]
	add	rcx,rdi
	jc	out_of_memory
	cmp	rcx,[directives_stack_end]
	jbe	directives_stack_ready
	mov	rax,[directives_stack_base]
	sub	rcx,rax
	push	rdx
	call	grow_stack
	pop	rdx
	add	rcx,rax
	mov	[directives_stack_end],rcx
	mov	rdi,rax
	mov	rax,[directives_stack_base]
	mov	[directives_stack_base],rdi
	sub	rdi,rax
	add	rdi,[directives_stack]
	mov	[directives_stack],rdi
    directives_stack_ready:
	push	rdx
	call	clone_source_context
	pop	rdx rcx
	add	rdi,rcx
	mov	rax,rdi
	sub	rax,[directives_stack]
	mov	[rdi+DirectiveBlock.length_of_data],eax
	mov	[rdi+DirectiveBlock.type],dl
	mov	al,[assembly_mode]
	mov	[rdi+DirectiveBlock.prior_assembly_mode],al
	mov	rcx,[parameter_namespace]
	mov	[rdi+DirectiveBlock.parameter_namespace],rcx
	mov	al,[rcx+SymbolTree_Root.parameters]
	mov	[rdi+DirectiveBlock.prior_special_parameters],al
	xor	eax,eax
	mov	[rdi+DirectiveBlock.subtype],al
	mov	[rdi+DirectiveBlock.flags],al
	mov	[rdi+DirectiveBlock.parameter],rax
	mov	rax,[current_counter]
	sub	rax,[counters_stack_base]
	mov	[rdi+DirectiveBlock.prior_counter_position],eax
	lea	rax,[rdi+sizeof.DirectiveBlock]
	mov	[directives_stack],rax
	pop	rsi
	retn

find_directive_block:
; in:
;  dl = DBLOCK_#
; out:
;  cf set when no such block found
;  when cf = 0
;   rdi - DirectiveBlock of the latest block of this type
; preserves: rbx, rdx, rsi
	mov	rdi,[directives_stack]
    scan_directive_blocks:
	cmp	rdi,[directives_stack_base]
	je	directive_block_not_found
	sub	rdi,sizeof.DirectiveBlock
	cmp	dl,[rdi+DirectiveBlock.type]
	je	directive_block_found
    find_next_directive_block:
    ; in:
    ;  dl = DBLOCK_#
    ;  rdi - DirectiveBlock
    ; out:
    ;  cf set when no such block found
    ;  when cf = 0
    ;	rdi - DirectiveBlock of the next latest block of this type
    ; preserves: rbx, rdx, rsi
	mov	ecx,[rdi+DirectiveBlock.length_of_data]
	sub	rdi,rcx
	jmp	scan_directive_blocks
    directive_block_found:
	clc
	retn
    directive_block_not_found:
	stc
	retn

close_control_directive_block:
; in: rdi - DirectiveBlock
; preserves: rsi
	mov	al,[rdi+DirectiveBlock.prior_assembly_mode]
	mov	[assembly_mode],al
	mov	eax,[rdi+DirectiveBlock.prior_counter_position]
	add	rax,[counters_stack_base]
	mov	[current_counter],rax
	mov	rcx,[rdi+DirectiveBlock.parameter_namespace]
	mov	al,[rdi+DirectiveBlock.prior_special_parameters]
	mov	[rcx+SymbolTree_Root.parameters],al
    close_directive_block:
    ; in: rdi - DirectiveBlock
    ; preserves: rsi
	mov	[rdi+DirectiveBlock.type],DBLOCK_CLOSED
	mov	rax,rdi
	mov	ecx,[rax+DirectiveBlock.length_of_data]
	sub	rax,rcx
	call	release_source_context
	call	remove_block_parameters
	lea	rax,[rdi+sizeof.DirectiveBlock]
	cmp	rax,[directives_stack]
	je	remove_directive_block
	retn
      remove_directive_block:
	sub	rax,sizeof.DirectiveBlock
	mov	ecx,[rax+DirectiveBlock.length_of_data]
	sub	rax,rcx
	cmp	rax,[directives_stack_base]
	je	directives_stack_cleared
	cmp	[rax-sizeof.DirectiveBlock+DirectiveBlock.type],DBLOCK_CLOSED
	je	remove_directive_block
      directives_stack_cleared:
	mov	[directives_stack],rax
	retn

add_block_parameter:
; in:
;  rbx - SymbolTree_Leaf
;  rdi - DirectiveBlock
;  rsi - value
;  ecx = length of value
;  [value_type] = VALTYPE_#
; preserves: rbx, rdi
	push	rcx
	or	[rbx+SymbolTree_Leaf.flags],SYM_VARIABLE
	call	create_value_definition
	pop	rcx
	mov	eax,[current_pass]
	mov	[rdx+ValueDefinition.pass],eax
	mov	[rdx+ValueDefinition.value_length],ecx
	add	rcx,sizeof.BlockParameter
	push	rdi
	mov	rdi,[rdx+ValueDefinition.value]
	cmp	ecx,[rdx+ValueDefinition.block_length]
	jbe	write_parameter_value
	push	rdx
	push	rcx
	cmp	[rdx+ValueDefinition.block_length],0
	je	allocate_memory_for_parameter
	xor	r11d,r11d
	mov	rax,[rdx+ValueDefinition.value]
	mov	[rdx+ValueDefinition.value],r11
	call	mfree
    allocate_memory_for_parameter:
	pop	rcx
	call	malloc
	pop	rdx
	mov	[rdx+ValueDefinition.value],rax
	mov	[rdx+ValueDefinition.block_length],ecx
	mov	rdi,rax
    write_parameter_value:
	mov	al,[value_type]
	mov	[rdx+ValueDefinition.type],al
	mov	ecx,[rdx+ValueDefinition.value_length]
	rep	movsb
	mov	rcx,rdi
	pop	rdi
	mov	[rcx+BlockParameter.symbol],rbx
	mov	[rcx+BlockParameter.definition],rdx
	inc	[rdx+ValueDefinition.reference_count]
	mov	rax,[rdi+DirectiveBlock.parameter]
	mov	[rdi+DirectiveBlock.parameter],rcx
	mov	[rcx+BlockParameter.next],rax
	retn

remove_block_parameters:
; in: rdi - DirectiveBlock
; preserves: rsi, rdi
	mov	rax,[rdi+DirectiveBlock.parameter]
	test	rax,rax
	jz	no_block_parameters
	push	rsi rdi
	mov	rsi,rax
    remove_block_parameter:
	mov	rbx,[rsi+BlockParameter.symbol]
	mov	rdx,[rsi+BlockParameter.definition]
	dec	[rdx+ValueDefinition.reference_count]
	xor	edi,edi
	call	remove_value_definition
	mov	rsi,[rsi+BlockParameter.next]
	test	rsi,rsi
	jnz	remove_block_parameter
	pop	rdi rsi
    no_block_parameters:
	retn

identify_parameter_symbol:
; in:
;  rsi = pointer into preprocessed line or current embedded value
; out:
;  same as from identify_symbol_in_namespace
	or	[symbol_definition],1
	mov	rbx,[parameter_namespace]
	mov	dl,SYMCLASS_PARAMETER
	call	identify_symbol_in_namespace
	jc	parameter_symbol_identified
	cmp	rdi,[parameter_namespace]
	je	parameter_symbol_identified
	xor	ebx,ebx
      parameter_symbol_identified:
	retn

cut_argument_value:
; in:
;  rsi = pointer into preprocessed line or current embedded value
;  rdi - LineExcerpt to be filled with information about cut piece of line
;  [breakpoint_token] = initial byte of symbol that - if encountered - should immediately end the value
; out:
;  rsi = pointer advanced past the cut piece
;  al = initial byte of symbol at pointer, zero when no more symbols there
; preserves: rbx, rdi
	call	move_to_next_symbol
	jc	cut_plain_value
	cmp	byte [rsi],'<'
	je	cut_enclosed_value
      cut_plain_value:
	mov	dl,','
	xor	dh,dh
	call	cut_piece_of_line
	retn
      cut_enclosed_value:
	inc	rsi
	mov	dl,'>'
	mov	dh,'<'
	call	cut_piece_of_line
	cmp	al,'>'
	jne	missing_enclosing
	inc	rsi
	call	move_to_next_symbol
	jnc	parameter_value_cut
	xor	al,al
      parameter_value_cut:
	retn
      missing_enclosing:
	lea	rdx,[_missing_closing_chevron]
	call	register_error
	retn

extract_argument_value:
; in:
;  rsi = pointer into preprocessed line (not an embedded value)
;  rdi - buffer for token sequence, must be large enough to hold all the remaining tokens in line and an additional context token
;  [breakpoint_token] = initial byte of symbol that - if encountered - should immediately end the value
;  [contextless_processing] = zero to have current context added to the extracted value
; out:
;  rsi = pointer advanced past the processed piece
;  rdi - end of the extracted sequence of tokens in provided buffer
;  al = initial byte of symbol at pointer, zero when no more symbols there
; preserves: rbx
; note:
;  when AMODE_DEFINITION is active, current context is not added to the extracted value
	call	move_to_next_symbol
	jc	extract_plain_value
	cmp	byte [rsi],'<'
	je	extract_enclosed_value
      extract_plain_value:
	mov	dl,','
	xor	dh,dh
	call	extract_piece_of_line
	retn
      extract_enclosed_value:
	inc	rsi
	mov	dl,'>'
	mov	dh,'<'
	call	extract_piece_of_line
	cmp	al,'>'
	jne	missing_enclosing
	inc	rsi
	call	move_to_next_symbol
	jnc	parameter_value_extracted
	xor	al,al
      parameter_value_extracted:
	retn

get_macro_definition_symbol:
; in:
;  rsi = pointer into preprocessed line or current embedded value
;  al = initial byte of symbol at rsi
;  dl = SYMCLASS_#
; out:
;  rbx - SymbolTree_Leaf
;  rsi = pointer advanced past the processed declaration
;  [macro_leaf] - SymbolTree_Leaf
;  [macro_flags] = VAL_#
	mov	[macro_flags],VAL_NONRECURSIVE
	cmp	al,'!'
	je	unconditional_interceptor
	or	[symbol_definition],1
	call	identify_symbol
	jc	invalid_macro_symbol
	test	rbx,rbx
	jz	invalid_macro_symbol
    macro_symbol_identified:
	call	move_to_next_symbol
	jc	macro_symbol_ok
	cmp	al,':'
	je	recursive_macro
	test	rcx,rcx
	jnz	macro_symbol_ok
	cmp	al,'!'
	je	unconditional_macro
	jmp	macro_symbol_ok
    unconditional_interceptor:
	mov	rbx,[interceptor_symbol]
	cmp	dl,SYMCLASS_STRUCTURE
	jne	unconditional_macro
	mov	rbx,[label_interceptor_symbol]
    unconditional_macro:
	or	[macro_flags],VAL_UNCONDITIONAL
	inc	rsi
	call	move_to_next_symbol
	jc	macro_symbol_ok
	cmp	al,':'
	jne	macro_symbol_ok
    recursive_macro:
	inc	rsi
	call	move_to_next_symbol
	and	[macro_flags],not VAL_NONRECURSIVE
	or	[rbx+SymbolTree_Leaf.flags],SYM_CONSTANT
	jmp	macro_symbol_ok
    macro_symbol_ok:
	mov	[macro_leaf],rbx
	mov	rdx,[rbx+SymbolTree_Leaf.definition]
	test	rdx,rdx
	jz	create_placeholder_value
	test	[rdx+ValueDefinition.flags],VAL_INTERNAL
	jnz	macro_already_defined
	mov	eax,[current_pass]
	mov	r10d,[rdx+ValueDefinition.pass]
	sub	rax,r10
	jz	macro_already_defined
	cmp	eax,1
	je	macro_symbol_ready
    create_placeholder_value:
    ; for VAL_UNCONDITIONAL macros this helps to detect when a macro tries to call itself,
    ; for regular ones this section interferes with operation of SYM_PREDICTED to sometimes prevent excess passes,
    ; when SYM_PREDICTED is needed to behave reliably for an instruction, its symbol
    ; should be marked with SYMX_INSTRUCTION_PREDICTED to skip this section
	test	[rbx+SymbolTree_Leaf.extra_flags],SYMX_INSTRUCTION_PREDICTED
	jnz	macro_symbol_ready
	call	create_value_definition
	test	rdx,rdx
	jz	macro_symbol_ready
	mov	eax,[current_pass]
	dec	rax
	mov	[rdx+ValueDefinition.pass],eax
	mov	[rdx+ValueDefinition.type],VALTYPE_RESERVED
	mov	al,[macro_flags]
	mov	[rdx+ValueDefinition.flags],al
	test	al,VAL_UNCONDITIONAL
	jnz	macro_symbol_ready
	or	[rdx+ValueDefinition.flags],VAL_IN_USE
	test	[rbx+SymbolTree_Leaf.flags],SYM_PREDICTED
	jz	macro_symbol_ready
	mov	rdi,rbx
	mov	ecx,[current_pass]
      check_macro_usage:
	cmp	ecx,[rdi+SymbolTree_Leaf.last_use_pass]
	je	macro_possibly_used_earlier
	mov	rdx,[rdi+SymbolTree_Leaf.fallback_neighbour]
	test	rdx,rdx
	jz	look_up_parent_namespace_macro
	cmp	ecx,[rdx+SymbolTree_Leaf.last_use_pass]
	je	macro_possibly_used_earlier
      look_up_parent_namespace_macro:
	mov	rdi,[rdi+SymbolTree_Leaf.fallback_parent]
	test	rdi,rdi
	jnz	check_macro_usage
	and	[rbx+SymbolTree_Leaf.flags],not SYM_PREDICTED
	jmp	macro_symbol_ready
      macro_possibly_used_earlier:
	test	al,VAL_NONRECURSIVE
	jnz	macro_symbol_ready
	or	[next_pass_needed],-1
    macro_symbol_ready:
	clc
	retn
    macro_already_defined:
	test	[rbx+SymbolTree_Leaf.flags],SYM_CONSTANT
	jz	macro_symbol_ready
	lea	rdx,[_conflicting_definition]
	call	register_error
    invalid_macro_symbol:
	stc
	retn

; instruction handler
; in:
;  rsi = pointer into preprocessed line
;  ecx = number of whitespace tokens between previous symbol and current position
;  rdx - ValueDefinition of instruction
;  rbx - SymbolTree_Leaf of instruction
;  rdi - SymbolTree_Root of instruction
;  when [SymbolTree_Leaf.class] = SYMCLASS_STRUCTURE:
;   [label_leaf] - SymbolTree_Leaf of structure label
;   [label_branch] - SymbolTree_Foliage of structure label
;   [label_independent] = zero when identifier of structure label is relative to current label
; out:
;  when done, handler should jump to instruction_assembled with rsi containing a pointer moved past the processed part of line,
;  or jump directly to assembly_line when the rest of line should be ignored
; note:
;  when rsi is equal to [line_end], pointer is at the end of line and there is no data available at this address

set_namespace:
	mov	dl,DBLOCK_NAMESPACE
	mov	ecx,sizeof.NamespaceData
	call	add_directive_block
	mov	rdx,[current_context.base_namespace]
	mov	[rdi-sizeof.NamespaceData+NamespaceData.prior_namespace],rdx
	mov	rax,[rdx+SymbolTree_Root.current_label]
	mov	[rdi-sizeof.NamespaceData+NamespaceData.prior_label],rax
	and	[symbol_definition],0
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	missing_argument
	test	rbx,rbx
	jz	invalid_identifier
	call	get_symbol_namespace
	mov	[current_context.base_namespace],rbx
	and	[rbx+SymbolTree_Root.current_label],0
	jmp	instruction_assembled
end_namespace:
	mov	dl,DBLOCK_NAMESPACE
	call	find_directive_block
	jc	unexpected_instruction
	mov	rdx,[rdi-sizeof.NamespaceData+NamespaceData.prior_namespace]
	mov	rax,[rdi-sizeof.NamespaceData+NamespaceData.prior_label]
	mov	[current_context.base_namespace],rdx
	mov	[rdx+SymbolTree_Root.current_label],rax
	call	close_directive_block
	jmp	instruction_assembled

set_base_address:
	mov	rdx,[current_area]
	mov	rbx,[rdx+ValueDefinition.value]
	test	[rbx+AreaHeader.flags],AREA_VIRTUAL
	jnz	unexpected_instruction
	call	get_expression_value
	jc	invalid_argument
	push	rsi
	call	convert_terms_to_numeric_value
    begin_new_output_area:
	call	create_output_area
	inc	[rdx+ValueDefinition.reference_count]
	mov	r11,[current_area]
	mov	[current_area],rdx
	mov	rdx,r11
	dec	[rdx+ValueDefinition.reference_count]
       ; jz	 internal_error
	pop	rsi
	jmp	instruction_assembled
begin_new_section:
	mov	rdx,[current_area]
	mov	rbx,[rdx+ValueDefinition.value]
	test	[rbx+AreaHeader.flags],AREA_VIRTUAL
	jnz	unexpected_instruction
	call	get_expression_value
	jc	invalid_argument
	push	rsi
	call	convert_terms_to_numeric_value
	call	trim_output
	call	create_output_area
	mov	rax,rdx
	inc	[rax+ValueDefinition.reference_count]
	mov	r11,[current_area]
	mov	[current_area],rax
	mov	rax,r11
	dec	[rax+ValueDefinition.reference_count]
       ; jz	 internal_error
	pop	rsi
	jmp	instruction_assembled
restart_output:
	mov	rdx,[current_area]
	mov	rbx,[rdx+ValueDefinition.value]
	test	[rbx+AreaHeader.flags],AREA_VIRTUAL
	jnz	unexpected_instruction
	call	peek_at_component
	jc	restart_output_at_current_address
	call	get_expression_value
	jc	invalid_argument
	push	rsi
	call	convert_terms_to_numeric_value
	jmp	make_new_initial_output_area
    restart_output_at_current_address:
	push	rsi
	call	get_current_address_value
    make_new_initial_output_area:
	and	[initial_output_area_entry],0
	jmp	begin_new_output_area

define_label:
	inc	rsi
	xor	ecx,ecx
	call	move_to_next_symbol
	jc	define_simple_label
	test	rcx,rcx
	jnz	define_simple_label
	cmp	al,'='
	je	define_numeric_constant
	cmp	al,':'
	je	define_area_label
    define_simple_label:
	test	[assembly_mode],AMODE_SKIP
	jnz	assemble_after_label
	test	[assembly_mode],AMODE_DEFINITION
	jnz	add_label_to_macro
	cmp	[interceptor],0
	jne	execute_interceptor
	mov	[argument_start],rsi
	call	get_current_address_value
	mov	rdi,rcx
	mov	rbx,[label_leaf]
	call	create_constant_value_definition
	test	rdx,rdx
	jz	assembly_line
	mov	rcx,rdi
	call	assign_shiftable_value
    label_defined:
	call	update_current_label
	mov	rsi,[argument_start]
    assemble_after_label:
	mov	[line_start],rsi
	mov	rax,[embedded_context]
	mov	[line_context],rax
	mov	rax,[local_namespace]
	test	rax,rax
	jz	update_context_after_label
	cmp	[rax+SymbolTree_Root.current_label],0
	jne	context_after_label_ok
    update_context_after_label:
	mov	rax,[current_context.base_namespace]
	mov	rcx,[rax+SymbolTree_Root.current_label]
	mov	[current_context.base_label],rcx
    context_after_label_ok:
	jmp	assemble_instruction
    define_area_label:
	inc	rsi
	test	[assembly_mode],AMODE_SKIP
	jnz	assemble_after_label
	test	[assembly_mode],AMODE_DEFINITION
	jnz	add_label_to_macro
	cmp	[interceptor],0
	jne	execute_interceptor
	mov	[argument_start],rsi
	mov	rbx,[label_leaf]
	mov	rdx,[current_area]
	call	update_value_link
	jmp	label_defined
    assign_shiftable_value:
	mov	[value_type],VALTYPE_NUMERIC
	mov	rax,[current_area]
	mov	rax,[rax+ValueDefinition.value]
	test	[rax+AreaHeader.flags],AREA_SHIFT_TRACKING_DISABLED
	jnz	assign_value
	or	[shift_tracking],-1
	call	update_predicted_shift
	call	assign_value
	or	[rdx+ValueDefinition.flags],VAL_SHIFTABLE
	retn
    update_current_label:
	mov	rdx,[label_branch]
	cmp	[label_independent],0
	je	current_label_ok
	mov	rdi,[rdx+SymbolTree_Foliage.root]
	test	[rdi+SymbolTree_Root.flags],NAMESPACE_LOCAL
	jnz	current_label_ok
	mov	rdi,[current_context.base_namespace]
	mov	[rdi+SymbolTree_Root.current_label],rdx
      current_label_ok:
	retn

define_numeric_symbol:
	test	[assembly_mode],AMODE_SKIP
	jnz	assembly_line
	test	[assembly_mode],AMODE_DEFINITION
	jnz	add_line_to_macro
	cmp	[interceptor],0
	jne	execute_interceptor
	inc	rsi
	xor	ecx,ecx
	call	move_to_next_symbol
	jc	define_numeric_variable
	test	rcx,rcx
	jnz	define_numeric_variable
	cmp	al,':'
	jne	define_numeric_variable
	inc	rsi
	call	get_expression_value
	jc	missing_argument
	mov	rbx,[label_leaf]
	call	create_value_definition
	jmp	define_numeric_value
define_numeric_constant:
	test	[assembly_mode],AMODE_SKIP
	jnz	assembly_line
	test	[assembly_mode],AMODE_DEFINITION
	jnz	add_line_to_macro
	cmp	[interceptor],0
	jne	execute_interceptor
	inc	rsi
	call	get_expression_value
	jc	missing_argument
	mov	rbx,[label_leaf]
	call	create_constant_value_definition
	jmp	define_numeric_value
define_numeric_variable:
	call	get_expression_value
	jc	missing_argument
	mov	rbx,[label_leaf]
	call	update_value_definition
    define_numeric_value:
	test	rdx,rdx
	jz	assembly_line
	push	rsi
	push	rbx rdx
	mov	eax,[rdi+ExpressionTerm.attributes]
	cmp	al,EXPR_STRING
	je	define_string_variable
	cmp	al,EXPR_FLOAT
	je	define_float_variable
	mov	[value_type],VALTYPE_NUMERIC
	call	convert_terms_to_numeric_value
    assign_numeric_value:
	pop	rdx rbx
	call	assign_value
	pop	rsi
	jmp	instruction_assembled
    define_string_variable:
	mov	[value_type],VALTYPE_STRING
	call	get_term_value
	mov	rsi,rdx
	mov	ecx,[rsi]
	add	rcx,4
	jmp	assign_numeric_value
    define_float_variable:
	mov	[value_type],VALTYPE_FLOAT
	call	get_term_value
	mov	rsi,rdx
	mov	ecx,sizeof.FloatData
	jmp	assign_numeric_value

define_element:
	or	[symbol_definition],1
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	missing_argument
	test	rbx,rbx
	jz	invalid_identifier
	mov	[label_leaf],rbx
	call	move_to_next_symbol
	jc	element_with_no_metadata
	cmp	al,':'
	jne	get_element_metadata
	inc	rsi
    get_element_metadata:
	call	get_expression_value
	jc	invalid_argument
	mov	rbx,[label_leaf]
	call	create_constant_value_definition
	test	rdx,rdx
	jz	assembly_line
	mov	[value_type],VALTYPE_ELEMENT
	push	rsi
	push	rbx rdx
	call	convert_terms_to_numeric_value
	pop	rdx rbx
	call	assign_value
	pop	rsi
	jmp	instruction_assembled
    element_with_no_metadata:
	mov	rbx,[label_leaf]
	call	create_constant_value_definition
	test	rdx,rdx
	jz	assembly_line
	mov	[value_type],VALTYPE_ELEMENT
	push	rsi
	xor	esi,esi
	xor	ecx,ecx
	call	assign_value
	pop	rsi
	jmp	instruction_assembled

redefine_raw_symbolic_variable:
	lea	r10,[update_value_definition]
	mov	[update_function],r10
	jmp	raw_symbolic_variable
define_raw_symbolic_variable:
	lea	r10,[create_value_definition]
	mov	[update_function],r10
   raw_symbolic_variable:
	or	[symbol_definition],1
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	missing_argument
	test	rbx,rbx
	jz	invalid_identifier
	mov	[label_leaf],rbx
	or	[raw_value],1
	jmp	symbolic_variable
redefine_symbolic_variable:
	lea	r10,[update_value_definition]
	mov	[update_function],r10
	and	[raw_value],0
	jmp	symbolic_variable
define_symbolic_variable:
	lea	r10,[create_value_definition]
	mov	[update_function],r10
	and	[raw_value],0
    symbolic_variable:
	mov	rdi,[assembly_workspace.memory_start]
	and	[previous_symbol_end],0
	and	[contextless_processing],0
    expand_symbols:
	cmp	[raw_value],0
	jne	copy_raw_symbols
	and	[symbol_definition],0
	mov	dl,SYMCLASS_EXPRESSION
	push	rdi
	call	identify_symbol
	jc	symbols_expanded
	test	rdi,rdi
	jnz	symbol_ready
	call	skip_literal
	xor	ebx,ebx
    symbol_ready:
	pop	rdi
	test	rbx,rbx
	jz	copy_symbol
	mov	[further_whitespace],ecx
	call	get_available_value
	jc	copy_symbol
	cmp	[rdx+ValueDefinition.type],VALTYPE_SYMBOLIC
	jne	copy_symbol
	and	[previous_symbol_end],0
	mov	eax,[current_pass]
	mov	[rbx+SymbolTree_Leaf.last_use_pass],eax
	cmp	rbx,[label_leaf]
	jne	replace_symbolic_variable
	mov	ecx,[rdx+ValueDefinition.pass]
	cmp	ecx,[current_pass]
	je	replace_symbolic_variable
	lea	rdx,[_symbolic_self_reference]
	call	register_error
	jmp	expand_symbols
    replace_symbolic_variable:
	mov	ecx,[rdx+ValueDefinition.value_length]
	test	rcx,rcx
	jz	expand_symbols
	push	rsi
	mov	rsi,[rdx+ValueDefinition.value]
	push	rcx
	add	rcx,1+sizeof.RecognitionContext
	mov	r10d,[further_whitespace]
	add	rcx,r10
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	mov	al,40h
	cmp	al,[rsi]
	je	copy_symbolic_value
	stosb
	mov	rax,rsi
	lea	rsi,[current_context]
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	rep	movsd
	mov	rsi,rax
    copy_symbolic_value:
	pop	rcx
	rep	movsb
	pop	rsi
	mov	al,20h
	mov	ecx,[further_whitespace]
	rep	stosb
	jmp	expand_symbols
    copy_raw_symbols:
	mov	rax,rsi
	mov	rsi,[line_end]
	cmp	rsi,rax
	je	symbolic_value_ready
	mov	[symbol_start],rax
    copy_symbol:
	mov	rbx,rsi
	mov	rsi,[previous_symbol_end]
	mov	[previous_symbol_end],rbx
	test	rsi,rsi
	jz	copy_symbol_with_recognition_context
	mov	rcx,rbx
	sub	rcx,rsi
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	and	[context_boundary],0
	jmp	copy_symbol_tokens
    copy_symbol_with_recognition_context:
	mov	rcx,rbx
	sub	rcx,[symbol_start]
	add	rcx,1+sizeof.RecognitionContext
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	mov	al,40h
	stosb
	cmp	[raw_value],0
	je	use_recognition_context
	mov	rsi,[embedded_context]
	test	rsi,rsi
	jz	use_current_context
	call	store_recognition_context
	jmp	symbol_context_stored
      use_current_context:
	call	store_current_context
	jmp	symbol_context_stored
      use_recognition_context:
	lea	rsi,[recognition_context]
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	rep	movsd
	mov	[context_boundary],rdi
      symbol_context_stored:
	mov	rsi,[symbol_start]
    copy_symbol_tokens:
	cmp	rsi,rbx
	jae	expand_symbols
	call	store_token
	jmp	copy_symbol_tokens
    symbols_expanded:
	pop	rdi
    symbolic_value_ready:
	mov	rbx,[label_leaf]
	call	[update_function]
	test	rdx,rdx
	jz	assembly_line
	mov	[value_type],VALTYPE_SYMBOLIC
	mov	rsi,[assembly_workspace.memory_start]
	mov	rcx,rdi
	sub	rcx,rsi
	call	assign_value
	jmp	assembly_line
    store_token:
	lodsb
	cmp	al,40h
	je	make_recognition_context_token
	stosb
	cmp	al,1Ah
	je	store_token_with_data
	cmp	al,22h
	je	store_token_with_data
	cmp	al,27h
	je	store_token_with_data
	cmp	al,30h
	je	store_internal_token
	retn
      store_token_with_data:
	movsq
	retn
      store_internal_token:
	lodsd
	stosd
	mov	rcx,rax
	rep	movsb
	retn

restore_variables:
	mov	al,[rdx+ValueDefinition.attribute]
	mov	[chosen_class],al
    restore_symbol_value:
	mov	dl,[chosen_class]
	or	[symbol_definition],1
	call	identify_symbol
	jc	missing_argument
	test	rbx,rbx
	jz	invalid_identifier
    remove_variable_value:
	xor	edx,edx
	xor	edi,edi
	call	remove_value_definition
	call	move_to_next_symbol
	jc	assembly_line
	cmp	al,','
	jne	invalid_argument
	inc	rsi
	jmp	restore_symbol_value
move_variable_values:
	mov	dl,[rdx+ValueDefinition.attribute]
	mov	[chosen_class],dl
	or	[symbol_definition],1
	call	identify_symbol
	jc	missing_argument
	test	rbx,rbx
	jz	invalid_identifier
	mov	[label_leaf],rbx
	call	move_to_next_symbol
	jc	missing_argument
	cmp	al,','
	jne	invalid_argument
	inc	rsi
	mov	dl,[chosen_class]
	call	identify_symbol
	jc	missing_argument
	test	rbx,rbx
	jz	invalid_identifier
	xor	edx,edx
	mov	rdi,[label_leaf]
	call	remove_value_definition
	jmp	instruction_assembled

label_directive:
	or	[symbol_definition],1
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	missing_argument
	test	rbx,rbx
	jz	invalid_identifier
	mov	[label_leaf],rbx
	mov	[label_branch],rdx
	mov	al,[symbol_independent]
	mov	[label_independent],al
	and	[metadata_length],0
	call	peek_at_component
	jc	label_at_current_address
	cmp	al,1Ah
	jne	label_with_size
	test	rdx,rdx
	jz	label_with_size
	cmp	[rdx+ValueDefinition.type],VALTYPE_NATIVE_PREPOSITION
	jne	label_with_size
	cmp	[rdx+ValueDefinition.value],PREPOSITION_AT
	je	label_at_specified_address
    label_with_size:
	cmp	al,':'
	jne	get_label_size
	and	[current_component],0
      get_label_size:
	call	get_expression_value
	jc	invalid_argument
	push	rsi
	lea	rdx,[auxiliary_workspace]
	call	convert_terms_to_numeric_value_in_workspace
	mov	[metadata_length],ecx
	pop	rsi
	call	peek_at_component
	jc	label_at_current_address
	cmp	al,1Ah
	jne	label_at_current_address
	test	rdx,rdx
	jz	invalid_argument
	cmp	[rdx+ValueDefinition.type],VALTYPE_NATIVE_PREPOSITION
	jne	label_at_current_address
	cmp	[rdx+ValueDefinition.value],PREPOSITION_AT
	jne	invalid_argument
    label_at_specified_address:
	and	[current_component],0
	call	get_expression_value
	jc	invalid_argument
	push	rsi
	call	convert_terms_to_numeric_value
	mov	rdi,rcx
	mov	rbx,[label_leaf]
	call	create_constant_value_definition
	test	rdx,rdx
	jz	label_ready
	call	prepare_label_value
	mov	[value_type],VALTYPE_NUMERIC
	call	assign_value
	jmp	label_ready
    label_at_current_address:
	push	rsi
	call	get_current_address_value
	mov	rdi,rcx
	mov	rbx,[label_leaf]
	call	create_constant_value_definition
	test	rdx,rdx
	jz	label_ready
	call	prepare_label_value
	call	assign_shiftable_value
    label_ready:
	pop	rsi
	call	update_current_label
	jmp	instruction_assembled
    prepare_label_value:
	mov	rcx,rdi
	cmp	[metadata_length],0
	je	label_metadata_ok
	add	rdi,rsi
	push	rdx rcx
	mov	ecx,[metadata_length]
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	mov	rsi,[auxiliary_workspace.memory_start]
	mov	ecx,[metadata_length]
	pop	rax
	add	rax,rcx
	rep	movsb
	pop	rdx
	mov	rcx,rax
	mov	rsi,rdi
	sub	rsi,rcx
      label_metadata_ok:
	retn

virtual_block:
	mov	dl,DBLOCK_VIRTUAL
	mov	ecx,sizeof.VirtualBlockData
	call	add_directive_block
	mov	rdx,[current_area]
	mov	[rdi-sizeof.VirtualBlockData+VirtualBlockData.outer_area],rdx
	mov	al,[shift_tracking]
	mov	[rdi-sizeof.VirtualBlockData+VirtualBlockData.shift_tracking],al
	call	peek_at_component
	jc	virtual_at_current_address
	cmp	al,1Ah
	jne	invalid_argument
	test	rdx,rdx
	jz	invalid_argument
	cmp	[rdx+ValueDefinition.type],VALTYPE_NATIVE_PREPOSITION
	jne	continue_virtual_block
	mov	rax,[rdx+ValueDefinition.value]
	cmp	eax,PREPOSITION_AS
	je	virtual_at_current_address
	cmp	eax,PREPOSITION_AT
	jne	invalid_argument
	and	[current_component],0
	call	get_expression_value
	jc	invalid_argument
	push	rsi
	call	convert_terms_to_numeric_value
	jmp	create_virtual_block
    virtual_at_current_address:
	push	rsi
	call	get_current_address_value
    create_virtual_block:
	lea	rbx,[virtual_area]
	call	create_area
	or	[rbx+AreaHeader.flags],AREA_VIRTUAL
	cmp	[shift_tracking],0
	je	virtual_block_ready
	or	[rbx+AreaHeader.flags],AREA_SHIFT_TRACKING_DISABLED
      virtual_block_ready:
	inc	[rdx+ValueDefinition.reference_count]
	or	[rdx+ValueDefinition.flags],VAL_IN_USE
	mov	[current_area],rdx
	pop	rsi
	call	get_component
	jc	instruction_assembled
	cmp	al,1Ah
	jne	invalid_argument
	test	rdx,rdx
	jz	invalid_argument
	cmp	[rdx+ValueDefinition.type],VALTYPE_NATIVE_PREPOSITION
	jne	invalid_argument
	cmp	[rdx+ValueDefinition.value],PREPOSITION_AS
	jne	invalid_argument
	call	get_constant_value
	cmp	al,22h
	jne	invalid_argument
	mov	rbx,[auxiliary_output_areas]
	mov	rdi,rsi
	mov	ecx,[rdx]
	lea	rsi,[rdx+4]
	test	rcx,rcx
	jnz	register_auxiliary_file
	dec	rsi
    register_auxiliary_file:
	mov	rax,[current_area]
	inc	[rax+ValueDefinition.reference_count]
	push	rcx
	call	put_into_map
	pop	rcx
	jmp	validate_extension
    continue_virtual_block:
	and	[leave_opening_parentheses],0
	mov	rdi,[expression_workspace.memory_start]
	call	parse_expression
	mov	rdi,[expression_workspace.memory_start]
	call	get_area_value
	jc	invalid_area
	mov	ecx,[current_pass]
	cmp	[rdx+ValueDefinition.pass],ecx
	jne	invalid_area
	mov	rax,[rdx+ValueDefinition.value]
	test	[rax+AreaHeader.flags],AREA_VIRTUAL
	jz	invalid_area
	test	[rdx+ValueDefinition.flags],VAL_IN_USE
	jnz	invalid_area
	inc	[rdx+ValueDefinition.reference_count]
	or	[rdx+ValueDefinition.flags],VAL_IN_USE
	mov	[current_area],rdx
	jmp	instruction_assembled
    invalid_area:
	lea	rdx,[_invalid_area]
	call	register_error
	jmp	assembly_line

end_virtual_block:
	mov	dl,DBLOCK_VIRTUAL
	call	find_directive_block
	jc	unexpected_instruction
	mov	al,[rdi-sizeof.VirtualBlockData+VirtualBlockData.shift_tracking]
	mov	[shift_tracking],al
	mov	rdx,[rdi-sizeof.VirtualBlockData+VirtualBlockData.outer_area]
	mov	r11,[current_area]
	mov	[current_area],rdx
	mov	rdx,r11
	and	[rdx+ValueDefinition.flags],not VAL_IN_USE
	dec	[rdx+ValueDefinition.reference_count]
	jnz	close_virtual_block
	mov	rax,[retired_definition]
	mov	[retired_definition],rdx
	mov	[rdx+ValueDefinition.previous],rax
    close_virtual_block:
	call	close_directive_block
	jmp	instruction_assembled

include_source:
	call	move_to_next_symbol
	jc	missing_argument
	cmp	al,'!'
	jne	conditional_include
	inc	rsi
	jmp	get_file_name
    conditional_include:
	test	[assembly_mode],AMODE_SKIP
	jnz	assembly_line
	test	[assembly_mode],AMODE_DEFINITION
	jnz	add_line_to_macro
    get_file_name:
	call	get_constant_value
	cmp	al,22h
	jne	invalid_argument
	push	rsi
	mov	[file_name],rdx
	call	prepare_file_path
	mov	rsi,[assembly_workspace.memory_start]
	call	read_source
	test	rax,rax
	jnz	include_read
	mov	rsi,[local_path]
	call	read_source
	test	rax,rax
	jnz	include_read
	mov	rbx,rsi
	mov	rsi,[include_paths]
    try_include_paths:
	lodsb
	test	al,al
	jz	include_not_found
	cmp	al,';'
	je	try_include_paths
	lea	rbx,[rsi-1]
      measure_path:
	lodsb
	test	al,al
	jz	path_measured
	cmp	al,';'
	jne	measure_path
      path_measured:
	dec	rsi
	xchg	rsi,rbx
	mov	rcx,rbx
	sub	rcx,rsi
	mov	rdx,[file_name]
	mov	r10d,[rdx]
	add	rcx,r10
	add	rcx,2
	lea	rdx,[assembly_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	call	reserve_workspace
	mov	rcx,rbx
	sub	rcx,rsi
	rep	movsb
	mov	al,[rsi-1]
	cmp	al,'/'
	je	path_separator_ok
	cmp	al,'\'
	je	path_separator_ok
	mov	al,'/'
	stosb
      path_separator_ok:
	mov	rsi,[file_name]
	lodsd
	mov	rcx,rax
	rep	movsb
	xor	al,al
	stosb
	mov	rsi,[assembly_workspace.memory_start]
	push	rbx
	call	read_source
	mov	rbx,rsi
	pop	rsi
	test	rax,rax
	jz	try_include_paths
	mov	rsi,rbx
    include_read:
	mov	rdx,rax
	call	create_source_entry
	jc	include_stack_limit_exceeded
	mov	[rbx+SourceEntry.type],SOURCE_FILE
	mov	[rbx+SourceEntry.name],rsi
	mov	[rbx+SourceEntry.text],rdx
	mov	rdx,[local_parameter_namespace]
	mov	rax,[rdx+SymbolTree_Root.chain]
	test	rax,rax
	jnz	new_parameter_namespace_ok
	call	create_parameter_namespace
	mov	[rdx+SymbolTree_Root.chain],rax
      new_parameter_namespace_ok:
	and	[rax+SymbolTree_Root.parameters],0
	mov	[rbx+SourceEntry.local_namespace],rax
	pop	rsi
	call	get_component
	jc	instruction_assembled
	cmp	al,','
	jne	extra_characters_on_line
	cmp	[number_of_line_embeddings],0
	jne	invalid_argument
	jmp	assemble_after_label
    include_stack_limit_exceeded:
	pop	rsi
	lea	rdx,[_stack_limit_exceeded]
	call	register_error
	jmp	instruction_assembled
    include_not_found:
	pop	rsi
	lea	rdx,[_source_file_not_found]
	call	register_error
	jmp	instruction_assembled
    prepare_file_path:
	mov	[local_path],rdx
	call	get_file_source_entry
	mov	rsi,[rbx+SourceEntry.name]
	mov	rcx,rsi
      cut_parent_path:
	lodsb
	test	al,al
	jz	parent_path_cut
	cmp	al,'/'
	je	found_path_segment
	cmp	al,'\'
	jne	cut_parent_path
      found_path_segment:
	mov	rcx,rsi
	jmp	cut_parent_path
      parent_path_cut:
	mov	rsi,[rbx+SourceEntry.name]
	sub	rcx,rsi
	mov	rbx,rcx
	mov	r10d,[rdx]
	add	rcx,r10
	inc	rcx
	lea	rdx,[assembly_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	call	reserve_workspace
	mov	rcx,rbx
	rep	movsb
	mov	rdx,[local_path]
	mov	[local_path],rdi
	lea	rsi,[rdx+4]
	mov	ecx,[rdx]
	mov	rbx,rdi
	rep	movsb
	xor	al,al
	stosb
	retn

evaluate_string:
	mov	rdi,[assembly_workspace.memory_start]
	mov	[string_end],rdi
    collect_source_string:
	call	get_constant_value
	cmp	al,30h
	je	collect_source_byte
	cmp	al,22h
	jne	invalid_argument
	mov	rbx,rdx
	mov	rdi,[string_end]
	mov	ecx,[rbx]
	inc	rcx
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	xchg	rsi,rbx
	lodsd
	mov	rcx,rax
	rep	movsb
	mov	rsi,rbx
    source_fragment_collected:
	mov	[string_end],rdi
	call	get_component
	jc	source_string_ready
	cmp	al,','
	jne	invalid_argument
	jmp	collect_source_string
    collect_source_byte:
	mov	rbx,rdx
	mov	rdi,[string_end]
	mov	ecx,2
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	mov	rdx,rbx
	mov	ecx,1
	call	fit_value
	jc	value_out_of_range
	inc	rdi
	jmp	source_fragment_collected
    source_string_ready:
	mov	rdi,[string_end]
	xor	al,al
	stosb
	push	rsi
	mov	rsi,[assembly_workspace.memory_start]
	call	use_source
	mov	rdx,rax
	call	create_source_entry
	jc	include_stack_limit_exceeded
	mov	[rbx+SourceEntry.type],SOURCE_MEMORY
	mov	[rbx+SourceEntry.name],rsi
	mov	[rbx+SourceEntry.text],rdx
	mov	rax,[parameter_namespace]
	mov	[rbx+SourceEntry.local_namespace],rax
	pop	rsi
	jmp	instruction_assembled

assert_condition:
	call	get_condition_value
	test	al,al
	jnz	instruction_assembled
	lea	rdx,[_assertion_failed]
	call	register_error
	jmp	instruction_assembled

conditional_block:
	test	[assembly_mode],AMODE_DEFINITION
	jnz	ignored_directive
	mov	dl,DBLOCK_CONTROL
	xor	ecx,ecx
	call	add_directive_block
	mov	[rdi+DirectiveBlock.subtype],CTRL_IF
	or	[rdi+DirectiveBlock.flags],CTRLF_ALLOWS_ELSE
	test	[assembly_mode],AMODE_SKIP
	jnz	skip_conditional_block
    evaluate_conditional_block:
	call	get_condition_value
	test	al,al
	jnz	instruction_assembled
	or	[assembly_mode],AMODE_SKIP
	jmp	instruction_assembled
    ignored_directive:
	test	[assembly_mode],AMODE_SKIP
	jz	add_line_to_macro
	jmp	assembly_line

else_conditional_block:
	test	[assembly_mode],AMODE_DEFINITION
	jnz	ignored_directive
	mov	dl,DBLOCK_CONTROL
	call	find_directive_block
	jc	unexpected_instruction
	mov	al,[rdi+DirectiveBlock.flags]
	test	al,CTRLF_ALLOWS_ELSE
	jz	unexpected_instruction
	mov	ah,[assembly_mode]
	push	rax
	call	close_control_directive_block
	mov	dl,DBLOCK_CONTROL
	xor	ecx,ecx
	call	add_directive_block
	mov	[rdi+DirectiveBlock.subtype],CTRL_IF
	or	[rdi+DirectiveBlock.flags],CTRLF_ALLOWS_ELSE
	pop	rax
	test	al,CTRLF_INACTIVE
	jnz	skip_conditional_block
	test	ah,AMODE_SKIP
	jnz	evaluate_conditional_block
    skip_conditional_block:
	or	[assembly_mode],AMODE_SKIP
	or	[rdi+DirectiveBlock.flags],CTRLF_INACTIVE
	jmp	assembly_line

end_conditional_block:
	test	[assembly_mode],AMODE_DEFINITION
	jnz	ignored_directive
	mov	dl,DBLOCK_CONTROL
	call	find_directive_block
	jc	unexpected_instruction
	cmp	[rdi+DirectiveBlock.subtype],CTRL_IF
	jne	unexpected_instruction
    end_control_block:
	call	close_control_directive_block
	jmp	instruction_assembled

conditionally_repeated_block:
	test	[assembly_mode],AMODE_DEFINITION
	jnz	ignored_directive
	test	[assembly_mode],AMODE_SKIP
	jnz	inactive_conditionally_repeated_block
	mov	rcx,[line_end]
	sub	rcx,rsi
	add	rcx,sizeof.ConditionalRepeatData
	cmp	[embedded_context],0
	je	condition_length_ok
	add	rcx,1+sizeof.RecognitionContext
      condition_length_ok:
	mov	dl,DBLOCK_CONTROL
	call	add_directive_block
	push	rsi
	mov	rcx,[line_end]
	sub	rcx,rsi
	sub	rdi,sizeof.ConditionalRepeatData
	mov	rdx,rcx
	sub	rdi,rcx
	rep	movsb
	mov	rsi,[embedded_context]
	test	rsi,rsi
	jz	condition_stored
	add	rdx,1+sizeof.RecognitionContext
	mov	rbx,rdi
	sub	rdi,rdx
	mov	al,40h
	stosb
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	rep	movsd
	mov	rdi,rbx
      condition_stored:
	mov	[rdi+ConditionalRepeatData.condition_length],edx
	add	rdi,sizeof.ConditionalRepeatData
	pop	rsi
	mov	[rdi+DirectiveBlock.subtype],CTRL_WHILE
	or	[rdi+DirectiveBlock.flags],CTRLF_BREAKABLE
	call	get_condition_value
	test	al,al
	jz	skip_repeated_block
    start_repeated_block:
	mov	ecx,2
	call	allocate_counter
	mov	rdi,rbx
	mov	al,1
	stosb
	stosb
	mov	[current_counter],rbx
	mov	rcx,[parameter_namespace]
	mov	[rcx+SymbolTree_Root.parameters],SPECPARM_COUNTER
	test	rsi,rsi
	jz	assembly_line
	jmp	instruction_assembled
    inactive_conditionally_repeated_block:
	xor	esi,esi
	mov	dh,CTRL_WHILE
    inactive_breakable_block:
	mov	dl,DBLOCK_CONTROL
	xor	ecx,ecx
	call	add_directive_block
	mov	[rdi+DirectiveBlock.subtype],dh
	or	[rdi+DirectiveBlock.flags],CTRLF_BREAKABLE
    skip_repeated_block:
	or	[assembly_mode],AMODE_SKIP
	mov	ecx,1
	call	allocate_counter
	mov	byte [rbx],0
	mov	[current_counter],rbx
	mov	rcx,[parameter_namespace]
	mov	[rcx+SymbolTree_Root.parameters],0
	test	rsi,rsi
	jz	assembly_line
	jmp	instruction_assembled
    allocate_counter:
	mov	rbx,[current_counter]
	movzx	eax,byte [rbx]
	lea	rbx,[rbx+1+rax]
	add	rcx,rbx
	cmp	rcx,[counters_stack_end]
	jbe	counter_allocated
	mov	rax,[counters_stack_base]
	sub	rcx,rax
	sub	rbx,rax
	call	grow_stack
	add	rcx,rax
	mov	[counters_stack_end],rcx
	mov	[counters_stack_base],rax
	add	rbx,rax
      counter_allocated:
	retn

end_conditionally_repeated_block:
	test	[assembly_mode],AMODE_DEFINITION
	jnz	ignored_directive
	mov	dl,DBLOCK_CONTROL
	call	find_directive_block
	jc	unexpected_instruction
	cmp	[rdi+DirectiveBlock.subtype],CTRL_WHILE
	jne	unexpected_instruction
	test	[assembly_mode],AMODE_SKIP
	jnz	end_control_block
	push	rsi rdi
	push	[line_end]
	push	[source_context]
	lea	rsi,[rdi-sizeof.ConditionalRepeatData]
	mov	[line_end],rsi
	mov	r10d,[rsi+ConditionalRepeatData.condition_length]
	sub	rsi,r10
	mov	r10d,[rdi+DirectiveBlock.length_of_data]
	sub	rdi,r10
	mov	[source_context],rdi
	and	[embedded_context],0
	call	get_condition_value
	pop	[source_context]
	pop	[line_end]
	pop	rdi rsi
	test	al,al
	jz	end_control_block
    repeat_condition_upheld:
	mov	rbx,[current_counter]
	movzx	ecx,byte [rbx]
	inc	rbx
      increase_counter:
	inc	byte [rbx]
	jnz	counter_increased
	inc	rbx
	loop	increase_counter
	cmp	rbx,[counters_stack_end]
	jb	counter_length_grown
	lea	rcx,[rbx+1]
	mov	rax,[counters_stack_base]
	sub	rcx,rax
	sub	rbx,rax
	sub	[current_counter],rax
	call	grow_stack
	add	rcx,rax
	mov	[counters_stack_end],rcx
	mov	[counters_stack_base],rax
	add	[current_counter],rax
	add	rbx,rax
      counter_length_grown:
	mov	byte [rbx],1
	mov	rbx,[current_counter]
	inc	byte [rbx]
      counter_increased:
	push	rsi
	test	[rdi+DirectiveBlock.flags],CTRLF_HAS_REPEAT_DATA
	jz	index_updated
	mov	rsi,[current_counter]
	mov	rax,[counters_stack_base]
	mov	r10d,[rdi-sizeof.RepeatData+RepeatData.index_position]
	add	rax,r10
	cmp	rax,rsi
	je	index_updated
	xchg	rax,rdi
	movzx	ecx,byte [rsi]
	inc	rcx
	rep	movsb
	mov	rdi,rax
      index_updated:
	mov	rax,[source_context]
	mov	rsi,rax
	call	release_source_context
	mov	r10d,[rdi+DirectiveBlock.length_of_data]
	sub	rdi,r10
	xchg	rsi,rdi
	call	clone_source_context
	pop	rsi
	jmp	instruction_assembled

repeated_block:
	test	[assembly_mode],AMODE_DEFINITION
	jnz	ignored_directive
	test	[assembly_mode],AMODE_SKIP
	jnz	inactive_repeated_block
	call	get_numeric_constant_value
	test	rdx,rdx
	jz	invalid_count
	mov	ecx,[rdx]
	add	rdx,4
	test	rcx,rcx
	jz	inactive_repeated_block
	mov	al,[rdx+rcx-1]
	test	al,al
	js	count_out_of_range
	jnz	count_ok
    optimize_counter:
	test	rcx,rcx
	jz	inactive_repeated_block
	dec	rcx
	mov	al,[rdx+rcx-1]
	test	al,al
	jz	optimize_counter
    count_ok:
	push	rsi rcx
	mov	rsi,rdx
	mov	dl,DBLOCK_CONTROL
	add	rcx,sizeof.RepeatData
	call	add_directive_block
	mov	[rdi+DirectiveBlock.subtype],CTRL_REPEAT
	or	[rdi+DirectiveBlock.flags],CTRLF_BREAKABLE + CTRLF_HAS_REPEAT_DATA
	mov	[directive_block],rdi
	pop	rcx
	sub	rdi,sizeof.RepeatData
	mov	[rdi+RepeatData.limit_length],ecx
	sub	rdi,rcx
	rep	movsb
	pop	rsi
	mov	ecx,2
	call	allocate_counter
	mov	rax,rbx
	sub	rax,[counters_stack_base]
	mov	[rdi+RepeatData.index_position],eax
	mov	rdi,rbx
	mov	al,1
	stosb
	stosb
	mov	[current_counter],rbx
	mov	rcx,[parameter_namespace]
	mov	[rcx+SymbolTree_Root.parameters],SPECPARM_COUNTER + SPECPARM_LIMIT
    define_named_counters:
	xor	r11d,r11d
	mov	al,[current_component]
	mov	[current_component],r11b
	test	al,al
	jz	get_counter_name
	cmp	al,','
	je	get_counter_name
	cmp	al,1Ah
	jne	invalid_argument
	mov	rsi,[symbol_start]
    get_counter_name:
	call	identify_parameter_symbol
	jc	instruction_assembled
	test	rbx,rbx
	jz	invalid_argument
	mov	[label_leaf],rbx
	call	peek_at_component
	jc	counter_with_default_base
	cmp	al,':'
	jne	counter_with_default_base
	and	[current_component],0
	call	get_numeric_constant_value
	test	rdx,rdx
	jz	invalid_counter_base
	mov	ecx,[rdx]
	test	byte [rdx+4+rcx-1],80h
	jns	counter_base_ok
	lea	rdx,[_value_out_of_range]
	call	register_error
	jmp	counter_with_default_base
    invalid_counter_base:
	lea	rdx,[_invalid_value]
	call	register_error
    counter_with_default_base:
	lea	rdx,[singular_value]
    counter_base_ok:
	push	rsi
	mov	rsi,rdx
	lea	rdx,[assembly_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	mov	ecx,[rsi]
	add	rcx,8
	call	reserve_workspace
	mov	rax,[current_counter]
	sub	rax,[counters_stack_base]
	stosd
	lodsd
	mov	rcx,rax
	stosd
	rep	movsb
	mov	rsi,[assembly_workspace.memory_start]
	mov	rcx,rdi
	sub	rcx,rsi
	mov	[value_type],VALTYPE_NUMERIC_SEQUENCE
	mov	rbx,[label_leaf]
	mov	rdi,[directive_block]
	call	add_block_parameter
	pop	rsi
	jmp	define_named_counters
    invalid_count:
	lea	rdx,[_invalid_value]
	call	register_error
	jmp	inactive_repeated_block
    count_out_of_range:
	lea	rdx,[_value_out_of_range]
	call	register_error
    inactive_repeated_block:
	xor	esi,esi
	mov	dh,CTRL_REPEAT
	jmp	inactive_breakable_block

end_repeated_block:
	mov	dh,CTRL_REPEAT
    close_repeat:
	test	[assembly_mode],AMODE_DEFINITION
	jnz	ignored_directive
	mov	dl,DBLOCK_CONTROL
	call	find_directive_block
	jc	unexpected_instruction
	cmp	dh,[rdi+DirectiveBlock.subtype]
	jne	unexpected_instruction
	test	[assembly_mode],AMODE_SKIP
	jnz	end_control_block
	mov	rdx,[current_counter]
	movzx	ecx,byte [rdx]
	inc	rdx
	lea	rbx,[rdi-sizeof.RepeatData]
	cmp	ecx,[rbx+RepeatData.limit_length]
	jne	repeat_condition_upheld
	sub	rbx,rcx
      compare_counter_with_limit:
	mov	al,[rbx]
	cmp	al,[rdx]
	jne	repeat_condition_upheld
	inc	rbx
	inc	rdx
	loop	compare_counter_with_limit
	jmp	end_control_block

iterator_block:
	test	[assembly_mode],AMODE_DEFINITION
	jnz	ignored_directive
	test	[assembly_mode],AMODE_SKIP
	jnz	inactive_iterator_block
	xor	eax,eax
	mov	[breakpoint_token],al
	mov	[number_of_parameters],eax
	mov	rdi,[expression_workspace.memory_start]
	call	move_to_next_symbol
	jc	invalid_iterator
	cmp	al,'<'
	jne	iterator_parameter_declaration
	inc	rsi
	mov	[breakpoint_token],'>'
      iterator_parameter_declaration:
	push	rdi
	call	identify_parameter_symbol
	pop	rdi
	jc	invalid_iterator
	test	rbx,rbx
	jz	invalid_iterator
	mov	eax,[number_of_parameters]
	shl	eax,3
	add	rax,[assembly_stack_base]
	lea	rcx,[rax+8]
	cmp	rcx,[assembly_stack_end]
	jbe	store_parameter_leaf
	mov	rax,[assembly_stack_base]
	sub	rcx,rax
	call	grow_stack
	mov	[assembly_stack_base],rax
	add	rcx,rax
	mov	[assembly_stack_end],rcx
	mov	ecx,[number_of_parameters]
	shl	rcx,3
	add	rax,rcx
      store_parameter_leaf:
	mov	[rax],rbx
	lea	rdx,[expression_workspace]
	mov	ecx,sizeof.LineExcerpt
	call	reserve_workspace
	mov	[rdi+LineExcerpt.data_start],rsi
	mov	[rdi+LineExcerpt.data_end],rsi
	inc	[number_of_parameters]
	call	move_to_next_symbol
	jc	invalid_iterator
	cmp	al,':'
	je	parameter_with_default_value
	cmp	al,'='
	je	parameter_with_default_value
	cmp	al,'*'
	jne	parameter_declaration_done
	and	[rdi+LineExcerpt.data_start],0
	inc	rsi
	call	move_to_next_symbol
	jc	invalid_iterator
	jmp	parameter_declaration_done
      parameter_with_default_value:
	inc	rsi
	call	cut_argument_value
      parameter_declaration_done:
	add	rdi,sizeof.LineExcerpt
	mov	ah,[breakpoint_token]
	test	ah,ah
	jz	iterator_parameters_declared
	inc	rsi
	cmp	al,','
	je	iterator_parameter_declaration
	cmp	al,ah
	jne	invalid_iterator
	call	move_to_next_symbol
	jc	invalid_iterator
      iterator_parameters_declared:
	cmp	al,','
	jne	invalid_iterator
	mov	ebx,[number_of_parameters]
	mov	[number_of_values],ebx
	and	[number_of_iterations],0
      collect_iterator_values:
	inc	rsi
	call	move_to_next_symbol
	jc	initialize_iterator
	lea	rdx,[expression_workspace]
	mov	ecx,sizeof.LineExcerpt
	call	reserve_workspace
	call	cut_argument_value
	add	rdi,sizeof.LineExcerpt
	inc	[number_of_values]
	cmp	ebx,[number_of_parameters]
	jne	iterator_value_collected
	inc	[number_of_iterations]
	xor	ebx,ebx
      iterator_value_collected:
	inc	rbx
	cmp	al,','
	je	collect_iterator_values
      initialize_iterator:
	cmp	[number_of_iterations],0
	je	inactive_iterator_block
	mov	dl,DBLOCK_CONTROL
	mov	ecx,5+sizeof.RepeatData
	call	add_directive_block
	mov	[rdi+DirectiveBlock.subtype],CTRL_IRP
	or	[rdi+DirectiveBlock.flags],CTRLF_BREAKABLE + CTRLF_HAS_REPEAT_DATA + CTRLF_HAS_WRITABLE_INDEX
	mov	[directive_block],rdi
	bsr	ecx,[number_of_iterations]
	shr	ecx,3
	inc	rcx
	push	rsi
	sub	rdi,sizeof.RepeatData
	mov	[rdi+RepeatData.limit_length],ecx
	sub	rdi,rcx
	lea	rsi,[number_of_iterations]
	rep	movsb
	mov	ecx,[rdi+RepeatData.limit_length]
	add	rcx,3
	call	allocate_counter
	mov	rax,rbx
	sub	rax,[counters_stack_base]
	mov	[rdi+RepeatData.index_position],eax
	mov	ecx,[rdi+RepeatData.limit_length]
	mov	rdi,rbx
	mov	al,1
	stosb
	stosb
	lea	rdi,[rdi+rcx-1]
	mov	[current_counter],rdi
	stosb
	stosb
	mov	rcx,[parameter_namespace]
	mov	[rcx+SymbolTree_Root.parameters],SPECPARM_COUNTER + SPECPARM_LIMIT
	xor	eax,eax
      create_iterator_sequences:
	mov	[parameter_index],eax
	lea	rdx,[assembly_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	mov	ecx,[number_of_iterations]
	add	rcx,2
	shl	rcx,2
	call	reserve_workspace
	mov	rax,[directive_block]
	mov	eax,[rax-sizeof.RepeatData+RepeatData.index_position]
	stosd
	mov	eax,[number_of_iterations]
	add	rax,2
	shl	eax,2
	stosd
	mov	[sequence_header_length],eax
	mov	rdx,rdi
	mov	rdi,[assembly_workspace.memory_start]
	sub	rdx,rdi
	mov	[sequence_header_cursor],rdx
	add	rdi,rax
	mov	eax,[number_of_parameters]
	mov	r10d,[parameter_index]
	add	rax,r10
	cmp	eax,[number_of_values]
	jae	copy_default_value
      copy_individual_value:
	mov	[value_index],eax
	mov	rbx,rax
	assert	sizeof.LineExcerpt = 1 shl 5
	shl	ebx,5
	add	rbx,[expression_workspace.memory_start]
	mov	rsi,[rbx+LineExcerpt.data_start]
	mov	rcx,[rbx+LineExcerpt.data_end]
	sub	rcx,rsi
	jnz	individual_value_ready
      copy_default_value:
	mov	ebx,[parameter_index]
	assert	sizeof.LineExcerpt = 1 shl 5
	shl	ebx,5
	add	rbx,[expression_workspace.memory_start]
	mov	rsi,[rbx+LineExcerpt.data_start]
	test	rsi,rsi
	jz	missing_required_individual_value
	mov	rcx,[rbx+LineExcerpt.data_end]
	sub	rcx,rsi
      individual_value_ready:
	lea	rdx,[assembly_workspace]
	add	rcx,2*(1+sizeof.RecognitionContext)
	call	reserve_workspace
	mov	rcx,[rbx+LineExcerpt.data_end]
	sub	rcx,rsi
	jz	next_iterator_value
	cmp	[rbx+LineExcerpt.recognition_context],0
	je	copy_iterator_value
	mov	al,40h
	stosb
	mov	rax,rsi
	mov	rdx,rcx
	mov	rsi,[rbx+LineExcerpt.recognition_context]
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	rep	movsd
	mov	rcx,rdx
	mov	rsi,rax
      copy_iterator_value:
	rep	movsb
	mov	rax,[rbx+LineExcerpt.recognition_context]
	or	rax,[rbx+LineExcerpt.leftover_context]
	jz	next_iterator_value
	mov	al,40h
	stosb
	xor	eax,eax
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	rep	stosd
      next_iterator_value:
	mov	rdx,[assembly_workspace.memory_start]
	mov	rcx,rdi
	sub	rcx,rdx
	add	rdx,[sequence_header_cursor]
	mov	[rdx],ecx
	add	[sequence_header_cursor],4
	mov	eax,[value_index]
	mov	r10d,[number_of_parameters]
	add	rax,r10
	cmp	eax,[number_of_values]
	jb	copy_individual_value
	mov	eax,[sequence_header_length]
	sub	rax,[sequence_header_cursor]
	jne	copy_default_value
	mov	rcx,rdi
	mov	rsi,[assembly_workspace.memory_start]
	sub	rcx,rsi
	mov	eax,[parameter_index]
	shl	eax,3
	add	rax,[assembly_stack_base]
	mov	rbx,[rax]
	mov	rdi,[directive_block]
	mov	[value_type],VALTYPE_SYMBOLIC_SEQUENCE
	call	add_block_parameter
	mov	eax,[parameter_index]
	inc	rax
	cmp	eax,[number_of_parameters]
	jb	create_iterator_sequences
	pop	rsi
	jmp	instruction_assembled
    missing_required_individual_value:
	lea	rdx,[_missing_argument]
	call	register_error
	jmp	next_iterator_value
    invalid_iterator:
	lea	rdx,[_invalid_argument]
	call	register_error
    inactive_iterator_block:
	xor	esi,esi
	mov	dh,CTRL_IRP
	jmp	inactive_breakable_block

end_iterator_block:
	mov	dh,CTRL_IRP
	jmp	close_repeat

variable_iterator_block:
	test	[assembly_mode],AMODE_DEFINITION
	jnz	ignored_directive
	test	[assembly_mode],AMODE_SKIP
	jnz	skipped_variable_iterator_block
	call	move_to_next_symbol
	jc	invalid_iterator
	call	identify_parameter_symbol
	jc	invalid_variable_iterator
	test	rbx,rbx
	jz	invalid_variable_iterator
	mov	[label_leaf],rbx
	call	move_to_next_symbol
	jc	invalid_variable_iterator
	cmp	al,','
	jne	invalid_variable_iterator
	inc	rsi
	and	[symbol_definition],0
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	invalid_variable_identifier
	test	rbx,rbx
	jz	invalid_variable_identifier
	mov	eax,[current_pass]
	mov	[rbx+SymbolTree_Leaf.last_use_pass],eax
	mov	rdi,[assembly_stack_base]
	xor	ecx,ecx
	mov	[number_of_values],ecx
	mov	rdx,[rbx+SymbolTree_Leaf.definition]
      collect_variable_values:
	test	rdx,rdx
	jz	variable_values_collected
	mov	eax,[rdx+ValueDefinition.pass]
	cmp	eax,[current_pass]
	jne	variable_values_collected
	cmp	[rdx+ValueDefinition.type],VALTYPE_RESERVED
	je	skip_variable_value
	add	rdi,8
	cmp	rdi,[assembly_stack_end]
	jbe	store_variable_value
	push	rcx rdx
	mov	rax,[assembly_stack_base]
	sub	rdi,rax
	mov	rcx,rdi
	call	grow_stack
	add	rdi,rax
	mov	[assembly_stack_base],rax
	add	rax,rcx
	mov	[assembly_stack_end],rax
	pop	rdx rcx
      store_variable_value:
	mov	[rdi-8],rdx
	inc	[number_of_values]
	mov	r10d,[rdx+ValueDefinition.value_length]
	add	rcx,r10
	add	rcx,1+sizeof.RecognitionContext
      skip_variable_value:
	mov	rdx,[rdx+ValueDefinition.previous]
	jmp	collect_variable_values
      variable_values_collected:
	mov	eax,[number_of_values]
	test	rax,rax
	jz	inactive_variable_iterator_block
	add	rax,2
	shl	eax,2
	add	rcx,rax
	lea	rdx,[assembly_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	call	reserve_workspace
	mov	dl,DBLOCK_CONTROL
	mov	ecx,5+sizeof.RepeatData
	call	add_directive_block
	mov	[rdi+DirectiveBlock.subtype],CTRL_IRPV
	or	[rdi+DirectiveBlock.flags],CTRLF_BREAKABLE + CTRLF_HAS_REPEAT_DATA + CTRLF_HAS_WRITABLE_INDEX
	mov	[directive_block],rdi
	bsr	ecx,[number_of_values]
	shr	ecx,3
	inc	rcx
	push	rsi
	sub	rdi,sizeof.RepeatData
	mov	[rdi+RepeatData.limit_length],ecx
	sub	rdi,rcx
	lea	rsi,[number_of_values]
	rep	movsb
	mov	ecx,[rdi+RepeatData.limit_length]
	add	rcx,3
	call	allocate_counter
	mov	rax,rbx
	sub	rax,[counters_stack_base]
	mov	[rdi+RepeatData.index_position],eax
	mov	ecx,[rdi+RepeatData.limit_length]
	mov	rdi,rbx
	mov	al,1
	stosb
	stosb
	lea	rdi,[rdi+rcx-1]
	mov	[current_counter],rdi
	stosb
	stosb
	mov	rcx,[parameter_namespace]
	mov	[rcx+SymbolTree_Root.parameters],SPECPARM_COUNTER + SPECPARM_LIMIT
	mov	rdi,[assembly_workspace.memory_start]
	mov	ecx,[number_of_values]
	mov	rdx,rcx
	add	rcx,2
	shl	rcx,2
	mov	rbx,rdi
	add	rdi,rcx
	mov	rax,[directive_block]
	mov	eax,[rax-sizeof.RepeatData+RepeatData.index_position]
	mov	[rbx],eax
	add	rbx,4
	mov	[rbx],ecx
      create_value_sequence:
	mov	rax,rdx
	dec	rax
	shl	eax,3
	add	rax,[assembly_stack_base]
	mov	rax,[rax]
	push	rdx
	mov	cl,[rax+ValueDefinition.type]
	cmp	cl,VALTYPE_SYMBOLIC
	je	symbolic_value_in_sequence
	cmp	cl,VALTYPE_NUMERIC
	jne	proxy_value_in_sequence
	mov	rsi,[rax+ValueDefinition.value]
	mov	ecx,[rsi]
	add	rsi,4
	test	byte [rsi+rcx-1],80h
	jnz	proxy_value_in_sequence
	cmp	qword [rsi+rcx],0
	jne	proxy_value_in_sequence
	push	rcx
	add	rcx,1+4
	call	allocate_value_in_sequence
	pop	rcx
	mov	al,30h
	stosb
	mov	rax,rcx
	stosd
	rep	movsb
	jmp	next_value_in_sequence
     allocate_value_in_sequence:
	mov	eax,[rbx]
	add	rax,rcx
	add	rbx,4
	mov	[rbx],eax
	lea	rdx,[assembly_workspace]
	sub	rbx,[rdx+Workspace.memory_start]
	call	reserve_workspace
	add	rbx,[assembly_workspace.memory_start]
	retn
      proxy_value_in_sequence:
	mov	rsi,rax
	mov	ecx,(1+sizeof.RecognitionContext)*2+1
	call	allocate_value_in_sequence
	push	rbx rdi
	push	rsi
	xor	eax,eax
	mov	ecx,[proxy_number]
	inc	[proxy_number]
	mov	dl,SYMCLASS_EXPRESSION
	mov	rbx,[current_context.base_namespace]
	call	get_abstract_symbol
	mov	r11,[rsp]
	mov	[rsp],rdx
	mov	rdx,r11
	call	update_value_link
	pop	rdx
	pop	rdi rbx
	mov	al,40h
	stosb
	mov	rax,[current_context.base_namespace]
	mov	[rdi+RecognitionContext.base_namespace],rax
	mov	[rdi+RecognitionContext.base_label],rdx
	add	rdi,sizeof.RecognitionContext
	mov	al,'.'
	stosb
	jmp	close_symbolic_value_in_sequence
      symbolic_value_in_sequence:
	mov	rsi,[rax+ValueDefinition.value]
	mov	ecx,[rax+ValueDefinition.value_length]
	push	rcx
	add	rcx,1+sizeof.RecognitionContext
	call	allocate_value_in_sequence
	pop	rcx
	rep	movsb
      close_symbolic_value_in_sequence:
	mov	al,40h
	stosb
	xor	eax,eax
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	rep	stosd
      next_value_in_sequence:
	pop	rdx
	dec	rdx
	jnz	create_value_sequence
	mov	rsi,[assembly_workspace.memory_start]
	mov	rcx,rdi
	sub	rcx,rsi
	mov	rbx,[label_leaf]
	mov	rdi,[directive_block]
	mov	[value_type],VALTYPE_SYMBOLIC_SEQUENCE
	call	add_block_parameter
	pop	rsi
	jmp	instruction_assembled
    invalid_variable_identifier:
	lea	rdx,[_invalid_identifier]
	call	register_error
	jmp	inactive_variable_iterator_block
    invalid_variable_iterator:
	lea	rdx,[_invalid_argument]
	call	register_error
    skipped_variable_iterator_block:
	xor	esi,esi
    inactive_variable_iterator_block:
	mov	dh,CTRL_IRPV
	jmp	inactive_breakable_block

end_variable_iterator_block:
	mov	dh,CTRL_IRPV
	jmp	close_repeat

set_iterator_index:
	mov	dl,DBLOCK_CONTROL
	call	find_directive_block
	jc	unexpected_instruction
    find_indexable_block:
	test	[rdi+DirectiveBlock.flags],CTRLF_HAS_WRITABLE_INDEX
	jnz	indexable_block_found
	call	find_next_directive_block
	jc	unexpected_instruction
	jmp	find_indexable_block
    indexable_block_found:
       ; test	 [rdi+DirectiveBlock.flags],CTRLF_HAS_REPEAT_DATA
       ; jnz	 internal_error
	mov	[directive_block],rdi
	call	get_numeric_constant_value
	test	rdx,rdx
	jz	invalid_argument
	mov	ecx,[rdx]
	add	rdx,4
	mov	al,[rdx+rcx-1]
	test	al,al
	js	value_out_of_range
	jnz	index_optimized
    optimize_index:
	test	rcx,rcx
	jz	value_out_of_range
	dec	rcx
	mov	al,[rdx+rcx-1]
	test	al,al
	jz	optimize_index
    index_optimized:
	mov	rdi,[directive_block]
	sub	rdi,sizeof.RepeatData
	mov	ebx,[rdi+RepeatData.limit_length]
	cmp	rcx,rbx
	ja	value_out_of_range
	jb	index_ok
	sub	rdi,rbx
    compare_index_with_limit:
	mov	al,[rdx+rbx-1]
	cmp	al,[rdi+rbx-1]
	ja	value_out_of_range
	jb	index_ok
	dec	rbx
	jnz	compare_index_with_limit
    index_ok:
	xchg	rsi,rdx
	mov	rdi,[directive_block]
	mov	edi,[rdi-sizeof.RepeatData+RepeatData.index_position]
	add	rdi,[counters_stack_base]
	mov	al,cl
	stosb
	rep	movsb
	mov	rsi,rdx
	jmp	instruction_assembled

break_directive:
	mov	dl,DBLOCK_CONTROL
	call	find_directive_block
	jc	unexpected_instruction
    find_block_to_break:
	test	[rdi+DirectiveBlock.flags],CTRLF_BREAKABLE
	jnz	block_to_break_found
	call	find_next_directive_block
	jc	unexpected_instruction
	jmp	find_block_to_break
    block_to_break_found:
	or	[assembly_mode],AMODE_SKIP
	mov	dl,DBLOCK_CONTROL
	call	find_directive_block
    break_blocks:
	or	[rdi+DirectiveBlock.flags],CTRLF_INACTIVE
	test	[rdi+DirectiveBlock.flags],CTRLF_BREAKABLE
	jnz	disable_counter
	or	[rdi+DirectiveBlock.prior_assembly_mode],AMODE_SKIP
	call	find_next_directive_block
	jc	unexpected_instruction
	jmp	break_blocks
    disable_counter:
	mov	rdi,[current_counter]
	xor	al,al
	stosb
	jmp	instruction_assembled

else_directive:
	mov	rdx,[rbx+SymbolTree_Leaf.branch]
	call	get_symbol_namespace
	and	[symbol_definition],0
	mov	dl,SYMCLASS_INSTRUCTION
	call	identify_symbol_in_namespace
	jc	plain_else
	test	rbx,rbx
	jz	invalid_else
	mov	al,[rbx+SymbolTree_Leaf.class]
	cmp	al,SYMCLASS_INSTRUCTION
	jne	invalid_else
	call	get_available_value
	jc	invalid_else
	jmp	prefixed_directive
    invalid_else:
	mov	rsi,[symbol_start]
    plain_else:
	test	[assembly_mode],AMODE_DEFINITION
	jnz	ignored_directive
	mov	dl,DBLOCK_CONTROL
	call	find_directive_block
	jc	unexpected_instruction
	test	[rdi+DirectiveBlock.flags],CTRLF_ALLOWS_ELSE
	jz	unexpected_instruction
	and	[rdi+DirectiveBlock.flags],not CTRLF_ALLOWS_ELSE
	call	remove_block_parameters
	test	[rdi+DirectiveBlock.flags],CTRLF_INACTIVE
	jnz	assembly_line
	xor	[assembly_mode],AMODE_SKIP
	jmp	instruction_assembled

end_directive:
	mov	rdx,[rbx+SymbolTree_Leaf.branch]
	call	get_symbol_namespace
	and	[symbol_definition],0
	mov	dl,SYMCLASS_INSTRUCTION
	call	identify_symbol_in_namespace
	jc	missing_prefixed_directive
	test	rbx,rbx
	jz	invalid_prefixed_directive
	mov	al,[rbx+SymbolTree_Leaf.class]
	cmp	al,SYMCLASS_INSTRUCTION
	jne	invalid_prefixed_directive
	call	get_available_value
	jc	invalid_prefixed_directive
    prefixed_directive:
	test	[rdx+ValueDefinition.flags],VAL_UNCONDITIONAL
	jnz	execute_prefixed_directive
	test	[assembly_mode],AMODE_SKIP
	jnz	assembly_line
	test	[assembly_mode],AMODE_DEFINITION
	jnz	add_line_to_macro
      execute_prefixed_directive:
	mov	al,[rdx+ValueDefinition.type]
	cmp	al,VALTYPE_CALM
	je	launch_calm
	cmp	al,VALTYPE_SYMBOLIC
	je	use_macro
	cmp	al,VALTYPE_NATIVE_COMMAND
	jne	invalid_argument
	jmp	[rdx+ValueDefinition.value]
    missing_prefixed_directive:
	test	[assembly_mode],AMODE_SKIP
	jnz	assembly_line
	test	[assembly_mode],AMODE_DEFINITION
	jnz	add_line_to_macro
	cmp	[interceptor],0
	jne	execute_interceptor
	jmp	missing_argument
    invalid_prefixed_directive:
	test	[assembly_mode],AMODE_SKIP
	jnz	assembly_line
	test	[assembly_mode],AMODE_DEFINITION
	jnz	add_line_to_macro
	cmp	[interceptor],0
	jne	execute_interceptor
	jmp	invalid_argument

raw_match_block:
	mov	bl,CTRL_RMATCH
	jmp	begin_match_block
match_block:
	mov	bl,CTRL_MATCH
    begin_match_block:
	test	[assembly_mode],AMODE_DEFINITION
	jnz	ignored_directive
	cmp	bl,CTRL_RMATCH
	sete	[unprocessed_matching]
	mov	dl,DBLOCK_CONTROL
	xor	ecx,ecx
	call	add_directive_block
	mov	[directive_block],rdi
	mov	[rdi+DirectiveBlock.subtype],bl
	or	[rdi+DirectiveBlock.flags],CTRLF_ALLOWS_ELSE
	test	[assembly_mode],AMODE_SKIP
	jnz	skip_conditional_block
    evaluate_match:
	mov	[pattern_start],rsi
	and	[number_of_parameters],0
    get_match_pattern:
	call	move_to_next_symbol
	jc	invalid_match
      qualify_pattern_element:
	cmp	al,','
	je	match_pattern_ok
	cmp	al,1Ah
	je	count_pattern_parameter
	cmp	al,30h
	je	invalid_match
	cmp	al,'='
	jne	skip_pattern_symbol
	call	skip_token
	xor	ecx,ecx
	call	move_to_next_symbol
	jc	invalid_match
	test	rcx,rcx
	jz	skip_pattern_symbol
	jmp	qualify_pattern_element
      count_pattern_parameter:
	call	detect_numeric_symbol
	jc	invalid_match
	inc	[number_of_parameters]
	add	rsi,1+8
	jmp	get_match_pattern
      skip_pattern_symbol:
	call	skip_token
	jmp	get_match_pattern
    match_pattern_ok:
	mov	[pattern_end],rsi
	inc	rsi
	mov	[argument_start],rsi
	mov	rax,[embedded_context]
	mov	[matched_context],rax
	mov	rdi,[expression_workspace.memory_start]
	mov	ecx,[number_of_parameters]
	assert	sizeof.MatchedParameter = 1 shl 4
	shl	rcx,4
	mov	rbx,rcx
	lea	rdx,[expression_workspace]
	call	reserve_workspace
	add	rdi,rbx
	mov	[substitutions_end],rdi
	cmp	[unprocessed_matching],0
	jne	substitutions_ready
    detect_substitutions:
	mov	rax,[embedded_context]
	mov	[stored_context],rax
	and	[symbol_definition],0
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	substitutions_ready
	test	rdi,rdi
	jnz	check_for_substitution
	call	skip_literal
	xor	ebx,ebx
      check_for_substitution:
	test	rbx,rbx
	jz	detect_substitutions
	call	get_available_value
	jc	detect_substitutions
	cmp	[rdx+ValueDefinition.type],VALTYPE_SYMBOLIC
	jne	detect_substitutions
	mov	eax,[current_pass]
	mov	[rbx+SymbolTree_Leaf.last_use_pass],eax
	mov	rbx,rdx
	mov	rdi,[substitutions_end]
	lea	rdx,[expression_workspace]
	mov	ecx,sizeof.SymbolSubstitution
	call	reserve_workspace
	mov	rax,[rbx+ValueDefinition.value]
	mov	[rdi+SymbolSubstitution.value_start],rax
	mov	r10d,[rbx+ValueDefinition.value_length]
	add	rax,r10
	mov	[rdi+SymbolSubstitution.value_end],rax
	mov	rbx,rsi
	mov	rsi,[symbol_start]
	mov	[rdi+SymbolSubstitution.symbol_start],rsi
      scan_replaced_symbol:
	mov	al,[rsi]
	cmp	al,20h
	je	whitespace_in_replaced_symbol
	cmp	al,40h
	jne	actual_replaced_symbol
	inc	rsi
	mov	[stored_context],rsi
	add	rsi,sizeof.RecognitionContext
	jmp	next_token_in_replaced_symbol
      whitespace_in_replaced_symbol:
	inc	rsi
	jmp	next_token_in_replaced_symbol
      actual_replaced_symbol:
	call	skip_token
	mov	rcx,rsi
	mov	rdx,[stored_context]
      next_token_in_replaced_symbol:
	cmp	rsi,rbx
	jb	scan_replaced_symbol
	mov	[rdi+SymbolSubstitution.symbol_end],rcx
	mov	[rdi+SymbolSubstitution.leftover_context],rdx
	add	rdi,sizeof.SymbolSubstitution
	mov	[substitutions_end],rdi
	jmp	detect_substitutions
    substitutions_ready:
	mov	ebx,[number_of_parameters]
	assert	sizeof.MatchedParameter = 1 shl 4
	shl	ebx,4
	add	rbx,[expression_workspace.memory_start]
	mov	rsi,[argument_start]
	mov	rdi,[pattern_start]
	xor	eax,eax
	mov	[parameter_index],eax
	mov	[stored_position],rax
	mov	[substitution_active],al
    match_with_pattern:
	call	get_pattern_token
	cmp	ah,1Ah
	jne	exact_match
    wildcard_match:
	call	get_matched_token
	jc	no_match
	cmp	al,20h
	jne	wildcard_matched
	inc	rsi
	jmp	wildcard_match
      wildcard_matched:
	xor	eax,eax
	mov	rdx,[expression_workspace.memory_start]
	mov	ecx,[parameter_index]
	jrcxz	prepare_matched_parameter
	dec	rcx
	assert	sizeof.MatchedParameter = 1 shl 4
	shl	rcx,4
	add	rdx,rcx
	push	rdi
	mov	rdi,[assembly_workspace.memory_start]
	add	rdi,[rdx+MatchedParameter.assembly_position]
	push	rdx
	call	close_matched_value
	pop	rdx
	mov	rax,rdi
	sub	rax,[assembly_workspace.memory_start]
	mov	[rdx+MatchedParameter.assembly_position],rax
	pop	rdi
	add	rdx,sizeof.MatchedParameter
      prepare_matched_parameter:
	mov	[rdx+MatchedParameter.pattern],rdi
	inc	[parameter_index]
	mov	rdi,[assembly_workspace.memory_start]
	add	rdi,rax
	xor	eax,eax
	mov	[embedded_context],rax
	mov	[stored_position],rax
	mov	[whitespace_matching],al
	push	rdx
	call	copy_matched_token
	pop	rdx
	sub	rdi,[assembly_workspace.memory_start]
	mov	[rdx+MatchedParameter.assembly_position],rdi
	mov	rdi,[rdx+MatchedParameter.pattern]
	add	rdi,1+8
	call	get_pattern_token
	cmp	ah,1Ah
	je	wildcard_match
	cmp	ah,'?'
	jne	exact_match
	inc	rdi
	jmp	match_with_pattern
    exact_match:
	cmp	[stored_position],0
	jne	match_position_stored
	mov	[stored_position],rsi
	mov	[stored_substitution],rbx
	mov	dl,[substitution_active]
	mov	[stored_substitution_activity],dl
	mov	rcx,[matched_context]
	mov	[stored_context],rcx
	mov	[stored_pattern],rdi
	or	[whitespace_matching],1
      match_position_stored:
	cmp	ah,','
	je	end_of_pattern
	cmp	ah,20h
	je	allow_whitespace
	cmp	ah,'='
	jne	match_tokens
	inc	rdi
	call	get_pattern_token
      match_tokens:
	call	get_matched_token
	jc	no_match
	cmp	al,20h
	je	match_whitespace
	and	[whitespace_matching],0
	cmpsb
	jne	token_mismatch
	cmp	ah,1Ah
	je	match_name_tokens
	cmp	ah,22h
	je	match_string_tokens
	cmp	ah,27h
	je	match_string_tokens
	cmp	ah,30h
	jne	match_with_pattern
	mov	rcx,rsi
	mov	rdx,rdi
	lodsd
	add	rsi,rax
	mov	eax,[rdi]
	lea	rdi,[rdi+4+rax]
	call	get_pattern_token
	cmp	ah,'?'
	jne	compare_token_contents
	inc	rdi
	jmp	compare_token_contents
      match_string_tokens:
	lodsq
	mov	rcx,rax
	mov	rdx,[rdi]
	add	rdi,8
      compare_token_contents:
	cmp	rcx,rdx
	je	match_with_pattern
	push	rsi rdi
	mov	rsi,rcx
	mov	rdi,rdx
	mov	ecx,[rsi]
	add	rcx,4
	repe	cmpsb
	pop	rdi rsi
	jne	retract_match
	jmp	match_with_pattern
      match_name_tokens:
	lodsq
	mov	rcx,rax
	mov	rdx,[rdi]
	add	rdi,8
	call	get_pattern_token
	cmp	ah,'?'
	je	case_insensitive_match
	cmp	rcx,rdx
	je	match_with_pattern
	push	rsi rdi
	mov	rsi,rcx
	mov	rdi,rdx
	lodsd
	scasd
	jne	name_mismatch
	mov	rcx,rax
	mov	eax,[rsi+rcx]
	cmp	eax,[rdi+rcx]
	jne	name_mismatch
	repe	cmpsb
	jne	name_mismatch
	pop	rdi rsi
	jmp	match_with_pattern
      name_mismatch:
	pop	rdi rsi
	jmp	retract_match
      case_insensitive_match:
	inc	rdi
	cmp	rcx,rdx
	je	match_with_pattern
	push	rsi rdi
	mov	rsi,rcx
	mov	rdi,rdx
	lodsd
	scasd
	jne	name_mismatch
	mov	rcx,rax
	mov	eax,[rsi+rcx+4]
	cmp	eax,[rdi+rcx+4]
	jne	name_mismatch
	xor	eax,eax
      compare_case_insensitively:
	lodsb
	mov	dl,[rbp+rax]
	mov	al,[rdi]
	inc	rdi
	cmp	dl,[rbp+rax]
	jne	name_mismatch
	loop	compare_case_insensitively
	pop	rdi rsi
	jmp	match_with_pattern
      match_converted_number:
	call	convert_number_to_match
	jmp	compare_token_contents
      match_with_converted_number:
	xchg	rsi,rdi
	call	convert_number_to_match
	xchg	rsi,rdi
	jmp	compare_token_contents
      convert_number_to_match:
	mov	rdx,rsi
	lodsd
	add	rsi,rax
	push	rbx rsi rdi
	call	convert_number_back
	pop	rdi rsi rbx
	mov	rcx,[rdi]
	add	rdi,8
	retn
      token_mismatch:
	cmp	ax,1A30h
	je	match_converted_number
	cmp	ax,301Ah
	je	match_with_converted_number
    retract_match:
	xor	r11d,r11d
	mov	rsi,[stored_position]
	mov	[stored_position],r11
	test	rsi,rsi
	jz	no_match
	mov	rbx,[stored_substitution]
	mov	dl,[stored_substitution_activity]
	mov	[substitution_active],dl
	mov	rcx,[stored_context]
	mov	[matched_context],rcx
	mov	rdi,[stored_pattern]
	and	[whitespace_matching],0
	mov	edx,[parameter_index]
	sub	rdx,1
	jc	no_match
	assert	sizeof.MatchedParameter = 1 shl 4
	shl	edx,4
	add	rdx,[expression_workspace.memory_start]
	push	rdi
	mov	rdi,[assembly_workspace.memory_start]
	add	rdi,[rdx+MatchedParameter.assembly_position]
	push	rdx
      copy_whitespace:
	call	get_matched_token
	jc	no_match
	cmp	al,20h
	jne	copy_additional_symbol
	call	copy_matched_token
	jmp	copy_whitespace
      copy_additional_symbol:
	call	copy_matched_token
	pop	rdx
	sub	rdi,[assembly_workspace.memory_start]
	mov	[rdx+MatchedParameter.assembly_position],rdi
	pop	rdi
	jmp	match_with_pattern
    match_whitespace:
	cmp	al,ah
	je	required_whitespace
	cmp	[whitespace_matching],0
	je	retract_match
	inc	rsi
	jmp	match_tokens
    required_whitespace:
	inc	rsi
    allow_whitespace:
	inc	rdi
	or	[whitespace_matching],1
	jmp	match_with_pattern
    end_of_pattern:
	call	get_matched_token
	jc	pattern_matched
	cmp	al,20h
	jne	retract_match
	call	skip_token
	jmp	end_of_pattern
    pattern_matched:
	mov	ebx,[parameter_index]
	sub	rbx,1
	jc	matching_done
	assert	sizeof.MatchedParameter = 1 shl 4
	shl	ebx,4
	add	rbx,[expression_workspace.memory_start]
	mov	rdi,[assembly_workspace.memory_start]
	add	rdi,[rbx+MatchedParameter.assembly_position]
	call	close_matched_value
	sub	rdi,[assembly_workspace.memory_start]
	mov	[rbx+MatchedParameter.assembly_position],rdi
    matching_done:
	cmp	[number_of_parameters],0
	je	assembly_line
	mov	[symbol_class],SYMCLASS_PARAMETER
	and	[name_volatile],0
	and	[name_token],0
	or	[symbol_required],1
	or	[symbol_expected],1
	mov	[value_type],VALTYPE_SYMBOLIC
	xor	eax,eax
	mov	[value_index],eax
    define_matched_parameters:
	mov	[parameter_index],eax
	assert	sizeof.MatchedParameter = 1 shl 4
	shl	eax,4
	add	rax,[expression_workspace.memory_start]
	mov	rdi,[rax+MatchedParameter.pattern]
	mov	rsi,[rdi+1]
	lodsd
	mov	rcx,rax
	add	rdi,1+8
	call	get_pattern_token
	mov	edx,[rsi+rcx]
	mov	al,NAME_CASESENSITIVE
	cmp	ah,'?'
	jne	matched_name_kind_ok
	mov	edx,[rsi+rcx+4]
	mov	al,NAME_CASEINSENSITIVE
      matched_name_kind_ok:
	mov	[name_kind],al
	mov	rbx,[parameter_namespace]
	call	scan_namespace
	mov	eax,[parameter_index]
	assert	sizeof.MatchedParameter = 1 shl 4
	shl	eax,4
	add	rax,[expression_workspace.memory_start]
	mov	rcx,[rax+MatchedParameter.assembly_position]
	mov	esi,[value_index]
	mov	[value_index],ecx
	sub	rcx,rsi
	add	rsi,[assembly_workspace.memory_start]
	mov	rdi,[directive_block]
	call	add_block_parameter
	mov	eax,[parameter_index]
	inc	rax
	cmp	eax,[number_of_parameters]
	jb	define_matched_parameters
	jmp	assembly_line
    no_match:
	or	[assembly_mode],AMODE_SKIP
	jmp	assembly_line
    invalid_match:
	lea	rdx,[_invalid_argument]
	call	register_error
	or	[assembly_mode],AMODE_SKIP
	jmp	assembly_line
    get_pattern_token:
	mov	ah,[rdi]
	cmp	ah,40h
	je	skip_pattern_context
	retn
      skip_pattern_context:
	add	rdi,1+sizeof.RecognitionContext
	jmp	get_pattern_token
    get_matched_token:
	cmp	rbx,[substitutions_end]
	je	token_in_line
	cmp	[substitution_active],0
	jne	token_in_substitution
	cmp	rsi,[rbx+SymbolSubstitution.symbol_start]
	je	substitution_encountered
      token_in_line:
	cmp	rsi,[line_end]
	je	no_more_matched_tokens
      check_for_matched_token:
	mov	al,[rsi]
	cmp	al,40h
	je	matched_context_change
	clc
	retn
      no_more_matched_tokens:
	stc
	retn
      matched_context_change:
	inc	rsi
	cmp	[unprocessed_matching],0
	jne	matched_context_change_done
	mov	[matched_context],rsi
      matched_context_change_done:
	add	rsi,sizeof.RecognitionContext
	jmp	get_matched_token
      substitution_encountered:
	mov	rsi,[rbx+SymbolSubstitution.value_start]
	and	[matched_context],0
	or	[substitution_active],1
      token_in_substitution:
	cmp	rsi,[rbx+SymbolSubstitution.value_end]
	jb	check_for_matched_token
	mov	rsi,[rbx+SymbolSubstitution.symbol_end]
	mov	rcx,[rbx+SymbolSubstitution.leftover_context]
	mov	[matched_context],rcx
	add	rbx,sizeof.SymbolSubstitution
	and	[substitution_active],0
	jmp	get_matched_token
    skip_token:
	inc	rsi
	cmp	al,1Ah
	je	skip_token_with_data
	cmp	al,22h
	je	skip_token_with_data
	cmp	al,27h
	je	skip_token_with_data
	cmp	al,30h
	je	skip_internal_token
	cmp	al,40h
	je	skip_context_token
	retn
      skip_token_with_data:
	add	rsi,8
	retn
      skip_internal_token:
	lodsd
	add	rsi,rax
	retn
      skip_context_token:
	add	rsi,sizeof.RecognitionContext
	retn
    copy_matched_token:
	mov	rdx,[matched_context]
	cmp	rdx,[embedded_context]
	je	matched_context_ok
	test	rdx,rdx
	jz	copy_matched_context
	mov	rax,[rdx]
	test	rax,rax
	jnz	copy_matched_context
	mov	[matched_context],rax
	cmp	rax,[embedded_context]
	je	matched_context_ok
	mov	rdx,rax
      copy_matched_context:
	mov	[embedded_context],rdx
	mov	ecx,1+sizeof.RecognitionContext
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	mov	al,40h
	stosb
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	mov	rdx,[matched_context]
	test	rdx,rdx
	jz	clear_matched_context
	xchg	rsi,rdx
	rep	movsd
	mov	rsi,rdx
	jmp	matched_context_ok
      clear_matched_context:
	xor	eax,eax
	rep	stosd
      matched_context_ok:
	mov	ecx,1+8
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	lodsb
	stosb
	cmp	al,1Ah
	je	copy_token_with_data
	cmp	al,22h
	je	copy_token_with_data
	cmp	al,27h
	je	copy_token_with_data
	cmp	al,30h
	je	copy_internal_token
	retn
      copy_token_with_data:
	movsq
	retn
      copy_internal_token:
	mov	ecx,[rsi]
	add	rcx,4
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	lodsd
	stosd
	mov	rcx,rax
	rep	movsb
	retn
    close_matched_value:
	mov	rax,[embedded_context]
	test	rax,rax
	jz	matched_value_closed
	mov	ecx,1+sizeof.RecognitionContext
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	mov	al,40h
	stosb
	xor	eax,eax
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	rep	stosd
      matched_value_closed:
	retn

else_raw_match_block:
	mov	bl,CTRL_RMATCH
	jmp	begin_else_match_block
else_match_block:
	mov	bl,CTRL_MATCH
    begin_else_match_block:
	test	[assembly_mode],AMODE_DEFINITION
	jnz	ignored_directive
	mov	dl,DBLOCK_CONTROL
	call	find_directive_block
	jc	unexpected_instruction
	mov	al,[rdi+DirectiveBlock.flags]
	test	al,CTRLF_ALLOWS_ELSE
	jz	unexpected_instruction
	mov	ah,[assembly_mode]
	push	rax rbx
	call	close_control_directive_block
	mov	dl,DBLOCK_CONTROL
	xor	ecx,ecx
	call	add_directive_block
	mov	[directive_block],rdi
	pop	rbx rax
	cmp	bl,CTRL_RMATCH
	sete	[unprocessed_matching]
	mov	[rdi+DirectiveBlock.subtype],bl
	or	[rdi+DirectiveBlock.flags],CTRLF_ALLOWS_ELSE
	test	al,CTRLF_INACTIVE
	jnz	skip_conditional_block
	test	ah,AMODE_SKIP
	jnz	evaluate_match
	jmp	skip_conditional_block

end_raw_match_block:
	mov	bl,CTRL_RMATCH
	jmp	close_match_block
end_match_block:
	mov	bl,CTRL_MATCH
    close_match_block:
	test	[assembly_mode],AMODE_DEFINITION
	jnz	ignored_directive
	mov	dl,DBLOCK_CONTROL
	call	find_directive_block
	jc	unexpected_instruction
	cmp	[rdi+DirectiveBlock.subtype],bl
	jne	unexpected_instruction
	call	close_control_directive_block
	jmp	instruction_assembled

postponed_block:
	test	[assembly_mode],AMODE_DEFINITION
	jnz	ignored_directive
	mov	dl,DBLOCK_CONTROL
	xor	ecx,ecx
	call	add_directive_block
	mov	[rdi+DirectiveBlock.subtype],CTRL_POSTPONE
	mov	[directive_block],rdi
	or	[assembly_mode],AMODE_SKIP
	call	get_component
	jc	instruction_assembled
	cmp	al,'?'
	jne	invalid_argument
	mov	rdi,[directive_block]
	or	[rdi+DirectiveBlock.flags],CTRLF_SUSPENDED
	jmp	instruction_assembled

end_postponed_block:
	test	[assembly_mode],AMODE_DEFINITION
	jnz	ignored_directive
	mov	dl,DBLOCK_CONTROL
	call	find_directive_block
	jc	end_postponed_execution
	cmp	[rdi+DirectiveBlock.subtype],CTRL_POSTPONE
	jne	unexpected_instruction
	mov	al,[rdi+DirectiveBlock.prior_assembly_mode]
	mov	[assembly_mode],al
	test	al,AMODE_SKIP
	jz	keep_postponed_block
	call	close_directive_block
	jmp	instruction_assembled
    keep_postponed_block:
	test	[rdi+DirectiveBlock.flags],CTRLF_SUSPENDED
	jnz	keep_suspended_block
	mov	[rdi+DirectiveBlock.type],DBLOCK_POSTPONED
	jmp	instruction_assembled
    keep_suspended_block:
	mov	[rdi+DirectiveBlock.type],DBLOCK_SUSPENDED
	jmp	instruction_assembled
    end_postponed_execution:
	test	[assembly_mode],AMODE_POSTPONED
	jz	unexpected_instruction
	mov	rax,[source_context]
	mov	rsi,rax
	call	release_source_context
	and	[rsi+SourceContext.number_of_entries],0
	jmp	pass_done

define_struc:
	mov	bl,SYMCLASS_STRUCTURE
	jmp	begin_macro_definition
define_macro:
	mov	bl,SYMCLASS_INSTRUCTION
    begin_macro_definition:
	test	[assembly_mode],AMODE_DEFINITION
	jnz	nested_macro_definition
	mov	dl,DBLOCK_MACRO
	mov	ecx,sizeof.MacroData
	call	add_directive_block
	mov	[rdi+DirectiveBlock.subtype],bl
	mov	[rdi-sizeof.MacroData+MacroData.nesting_counter],1
	xor	eax,eax
	mov	[macro_end_position],rax
	mov	[macro_definition_active],al
	or	[assembly_mode],AMODE_DEFINITION
	test	[assembly_mode],AMODE_SKIP
	jnz	assembly_line
	xor	ecx,ecx
	call	move_to_next_symbol
	jc	invalid_macro_definition
	cmp	al,'('
	je	macro_with_label_parameter
    read_macro_name:
	mov	dl,bl
	call	get_macro_definition_symbol
	jc	invalid_identifier
	mov	[argument_start],rsi
	mov	rax,[embedded_context]
	mov	[macro_parameters_context],rax
	xor	ecx,ecx
	call	move_to_next_symbol
	jc	macro_parameters_correct
    check_macro_parameters:
	cmp	al,'&'
	jne	macro_parameter_prefix_ok
	inc	rsi
	call	move_to_next_symbol
	jc	invalid_macro_definition
    macro_parameter_prefix_ok:
	cmp	al,'#'
	jne	check_parameter_name
	call	check_concatenation
	jnc	check_macro_parameters
    invalid_macro_definition:
	lea	rdx,[_invalid_argument]
	call	register_error
	jmp	assembly_line
    check_parameter_name:
	cmp	al,'?'
	je	parameter_starting_question_mark
	cmp	al,1Ah
	jne	invalid_macro_definition
	call	detect_numeric_symbol
	jc	invalid_macro_definition
      parameter_name_token:
	inc	rsi
	lodsq
      parameter_name_present:
	xor	ecx,ecx
	call	move_to_next_symbol
	jc	macro_parameters_correct
	cmp	al,'?'
	je	check_parameter_name_modifier
	cmp	al,'#'
	jne	check_parameter_modifiers
	call	check_concatenation
	jnc	check_parameter_name_concatenation
	call	move_to_next_symbol
	jc	macro_parameters_correct
	jmp	check_parameter_modifiers
      parameter_starting_question_mark:
	inc	rsi
      parameter_name_freeform:
	call	move_to_next_symbol
	jc	macro_parameters_correct
	cmp	al,1Ah
	je	parameter_name_token
	cmp	al,'#'
	je	parameter_name_freeform_concatenation
	cmp	al,30h
	jne	invalid_macro_definition
      parameter_number_token:
	inc	rsi
	lodsd
	add	rsi,rax
	jmp	parameter_name_present
      parameter_name_freeform_concatenation:
	call	check_concatenation
	jc	invalid_macro_definition
	jmp	parameter_name_freeform
      check_parameter_name_concatenation:
	cmp	al,1Ah
	je	parameter_name_token
	cmp	al,30h
	je	parameter_number_token
	cmp	al,'?'
	jne	check_parameter_modifiers
      check_parameter_name_modifier:
	inc	rsi
	call	move_to_next_symbol
	jc	macro_parameters_correct
      check_parameter_modifiers:
	cmp	al,':'
	je	check_default_value
	cmp	al,'='
	je	check_default_value
	cmp	al,'*'
	jne	check_next_parameter
	inc	rsi
	call	move_to_next_symbol
	jnc	check_next_parameter
	jmp	macro_parameters_correct
    check_default_value:
	mov	rdi,[expression_workspace.memory_start]
	inc	rsi
	call	move_to_next_symbol
	jc	check_plain_default_value
	cmp	al,'<'
	je	check_enclosed_default_value
      check_plain_default_value:
	mov	dl,','
	xor	dh,dh
	mov	[breakpoint_token],'&'
	call	cut_piece_of_line
	jmp	check_next_parameter
      check_enclosed_default_value:
	inc	rsi
	mov	dl,'>'
	mov	dh,'<'
	mov	[breakpoint_token],0
	call	cut_piece_of_line
	cmp	al,'>'
	jne	invalid_macro_definition
	inc	rsi
	call	move_to_next_symbol
	jc	macro_parameters_correct
    check_next_parameter:
	test	al,al
	jz	macro_parameters_correct
	inc	rsi
	cmp	al,','
	jne	check_final_parameter_modifiers
	call	move_to_next_symbol
	jc	invalid_macro_definition
	jmp	check_macro_parameters
    check_final_parameter_modifiers:
	cmp	al,'&'
	jne	invalid_macro_definition
	call	move_to_next_symbol
	jnc	invalid_macro_definition
    macro_parameters_correct:
	or	[macro_definition_active],1
	cmp	[macro_parameters_context],0
	je	store_macro_header
	xor	esi,esi
	mov	ecx,1+sizeof.RecognitionContext
	call	append_to_macro
	mov	al,40h
	stosb
	mov	rsi,[macro_parameters_context]
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	rep	movsd
      store_macro_header:
	mov	rsi,[argument_start]
	mov	rcx,[line_end]
	sub	rcx,rsi
	call	append_to_macro
	call	add_line_break_to_macro
	jmp	instruction_assembled
    nested_macro_definition:
	mov	dl,DBLOCK_MACRO
	call	find_directive_block
       ; jc	 internal_error
	cmp	bl,[rdi+DirectiveBlock.subtype]
	jne	add_nested_macro_block
	inc	[rdi-sizeof.MacroData+MacroData.nesting_counter]
	jmp	add_line_to_macro
    add_nested_macro_block:
	mov	ecx,sizeof.MacroData
	call	add_directive_block
	mov	[rdi+DirectiveBlock.subtype],bl
	mov	[rdi-sizeof.MacroData+MacroData.nesting_counter],1
	jmp	add_line_to_macro
    macro_with_label_parameter:
	cmp	bl,SYMCLASS_STRUCTURE
	jne	invalid_macro_definition
	mov	[argument_start],rsi
	inc	rsi
	xor	ecx,ecx
	call	move_to_next_symbol
	jc	invalid_macro_definition
	cmp	al,'&'
	jne	check_label_parameter_initial_concatenation
	inc	rsi
	call	move_to_next_symbol
	jc	invalid_macro_definition
    check_label_parameter_initial_concatenation:
	cmp	al,'#'
	jne	check_label_parameter_name
	call	check_concatenation
	jnc	check_label_parameter_initial_concatenation
	jmp	invalid_macro_definition
    check_label_parameter_name:
	cmp	al,1Ah
	jne	invalid_macro_definition
	call	detect_numeric_symbol
	jc	invalid_macro_definition
    label_parameter_name_present:
	inc	rsi
	lodsq
	xor	ecx,ecx
	call	move_to_next_symbol
	jc	invalid_macro_definition
	cmp	al,'?'
	je	check_label_parameter_name_modifier
	cmp	al,'#'
	jne	label_parameter_name_end
	call	check_concatenation
	jnc	check_label_parameter_name_concatenation
	call	move_to_next_symbol
	jc	invalid_macro_definition
	jmp	label_parameter_name_end
    check_label_parameter_name_concatenation:
	cmp	al,1Ah
	je	label_parameter_name_present
	cmp	al,'?'
	jne	label_parameter_name_end
    check_label_parameter_name_modifier:
	inc	rsi
	call	move_to_next_symbol
	jc	invalid_macro_definition
    label_parameter_name_end:
	inc	rsi
	cmp	al,')'
	jne	invalid_macro_definition
	push	rsi
	or	[macro_definition_active],1
	mov	rcx,rsi
	mov	rsi,[argument_start]
	sub	rcx,rsi
	call	append_to_macro
	and	[macro_definition_active],0
	pop	rsi
	xor	ecx,ecx
	call	move_to_next_symbol
	jc	invalid_macro_definition
	jmp	read_macro_name

end_struc:
	mov	bl,SYMCLASS_STRUCTURE
	jmp	close_macro_block
end_macro:
	mov	bl,SYMCLASS_INSTRUCTION
    close_macro_block:
	mov	dl,DBLOCK_MACRO
	call	find_directive_block
	jc	unexpected_instruction
	cmp	bl,[rdi+DirectiveBlock.subtype]
	je	close_macro_definition
	; handle improper nesting, for partial backward-compatibility:
	cmp	bl,SYMCLASS_INSTRUCTION
	jne	add_line_to_macro
	call	close_directive_block
	mov	dl,DBLOCK_MACRO
	call	find_directive_block
	jc	unexpected_instruction
       ; cmp	 [rdi+DirectiveBlock.subtype],SYMCLASS_INSTRUCTION
       ; jne	 internal_error
    close_macro_definition:
	dec	[rdi-sizeof.MacroData+MacroData.nesting_counter]
	jnz	add_line_to_macro
	mov	al,[assembly_mode]
	and	al,not (AMODE_SKIP or AMODE_DEFINITION)
	or	al,[rdi+DirectiveBlock.prior_assembly_mode]
	mov	[assembly_mode],al
	call	close_directive_block
	mov	al,[assembly_mode]
	test	al,AMODE_DEFINITION
	jne	add_line_to_macro
	test	al,AMODE_SKIP
	jnz	assembly_line
	push	rsi
	cmp	[macro_definition_active],0
	je	macro_definition_done
	mov	rbx,[macro_leaf]
	call	create_value_definition
	test	rdx,rdx
	jz	macro_definition_done
	mov	[value],rax
	mov	[value_length],ecx
	mov	rsi,[macro_buffer]
	mov	rcx,[macro_end_position]
	mov	[value_type],VALTYPE_SYMBOLIC
	call	assign_value
	mov	al,[macro_flags]
	or	[rdx+ValueDefinition.flags],al
      macro_definition_done:
	pop	rsi
	jmp	instruction_assembled

escape_directive:
	mov	dl,DBLOCK_MACRO
	call	find_directive_block
	jc	unexpected_instruction
	cmp	[rdi-sizeof.MacroData+MacroData.nesting_counter],1
	ja	add_line_to_macro
	test	[rdi+DirectiveBlock.prior_assembly_mode],AMODE_DEFINITION
	jnz	add_line_to_macro
	cmp	[embedded_context],0
	je	escape_context_ok
	push	rsi
	xor	esi,esi
	mov	ecx,1+sizeof.RecognitionContext
	call	append_to_macro
	mov	al,40h
	stosb
	mov	rsi,[embedded_context]
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	rep	movsd
	pop	rsi
    escape_context_ok:
	mov	rcx,[line_end]
	sub	rcx,rsi
	call	append_to_macro
	call	add_line_break_to_macro
	jmp	assembly_line
add_line_to_macro:
	mov	rsi,[line_start]
	mov	rcx,[line_end]
	sub	rcx,rsi
	call	append_to_macro
	call	add_line_break_to_macro
	jmp	assembly_line
    append_to_macro:
	cmp	[macro_definition_active],0
	je	macro_appended
	mov	rdi,[macro_buffer]
	mov	rax,[macro_end_position]
	add	rdi,rax
	add	rax,rcx
	mov	[macro_end_position],rax
	mov	r10d,[macro_buffer_length]
	cmp	rax,r10
	jbe	macro_block_ready
	push	rcx
	mov	rcx,rax
	mov	rax,[macro_buffer]
	sub	rdi,rax
	call	realloc
	add	rdi,rax
	mov	[macro_buffer],rax
	mov	[macro_buffer_length],ecx
	pop	rcx
      macro_block_ready:
	test	rsi,rsi
	jz	macro_appended
	rep	movsb
     macro_appended:
	retn
add_label_to_macro:
	mov	rcx,rsi
	mov	rsi,[line_start]
	mov	[line_start],rcx
	sub	rcx,rsi
	call	append_to_macro
	mov	rsi,[line_start]
	cmp	rsi,[line_end]
	jne	assemble_instruction
	call	add_line_break_to_macro
	jmp	assemble_instruction
add_line_break_to_macro:
	mov	rax,[macro_buffer]
	mov	rcx,[macro_end_position]
	cmp	ecx,[macro_buffer_length]
	jb	macro_line_break
	add	rcx,100h
	call	realloc
	mov	[macro_buffer],rax
	mov	[macro_buffer_length],ecx
	mov	rcx,[macro_end_position]
      macro_line_break:
	lea	rdi,[rax+rcx]
	xor	al,al
	stosb
	inc	[macro_end_position]
	retn

use_macro:
	and	[label_branch],0
use_struc:
	mov	eax,[current_pass]
	mov	[rbx+SymbolTree_Leaf.last_use_pass],eax
	mov	[instruction_value],rdx
	mov	rax,[rbx+SymbolTree_Leaf.branch]
	mov	[instruction_branch],rax
	xor	ecx,ecx
	call	embed_symbolic_value
    measure_macro_header:
	lodsb
	test	al,al
	jz	macro_header_measured
	cmp	al,1Ah
	je	measure_token_with_data
	cmp	al,22h
	je	measure_token_with_data
	cmp	al,27h
	je	measure_token_with_data
	cmp	al,30h
	je	measure_internal_token
	cmp	al,40h
	jne	measure_macro_header
	add	rsi,sizeof.RecognitionContext
	jmp	measure_macro_header
      measure_token_with_data:
	add	rsi,8
	jmp	measure_macro_header
      measure_internal_token:
	lodsd
	add	rsi,rax
	jmp	measure_macro_header
    macro_header_measured:
	mov	[instruction_body],rsi
	dec	rsi
	mov	[line_end],rsi
	mov	rax,rbx
	mov	rcx,[parameter_namespace]
	call	get_local_anchor
	call	get_local_namespace
	mov	[new_local_namespace],rbx
	mov	rax,[parameter_namespace]
	mov	[rbx+SymbolTree_Root.chain],rax
	mov	rdx,[instruction_value]
    local_namespace_ready:
	mov	rsi,[rdx+ValueDefinition.value]
	or	[symbol_definition],1
	mov	rbx,[new_local_namespace]
	mov	rax,[label_branch]
	mov	[rbx+SymbolTree_Root.current_label],rax
	cmp	[label_independent],0
	je	struc_label_ok
	or	[rbx+SymbolTree_Root.flags],NAMESPACE_LABEL_FORWARDING
      struc_label_ok:
	cmp	byte [rsi],'('
	jne	prepare_macro_parameters
	inc	rsi
	call	move_to_next_symbol
	jc	invalid_argument
	test	[assembly_mode],AMODE_DEFINITION
	setnz	dl
	cmp	al,'&'
	sete	al
	jne	struc_label_prefix_ok
	inc	rsi
      struc_label_prefix_ok:
	or	al,dl
	mov	[contextless_processing],al
	mov	rbx,[new_local_namespace]
	mov	dl,SYMCLASS_PARAMETER
	call	identify_symbol_in_namespace
	jc	invalid_argument
	test	rbx,rbx
	jz	invalid_argument
	cmp	rdi,[new_local_namespace]
	jne	invalid_argument
	push	rsi
	push	[line_end]
	push	[embedded_context]
	mov	rax,[line_context]
	mov	[embedded_context],rax
	mov	rsi,[line_start]
	mov	rcx,[label_instruction_start]
	mov	[line_end],rcx
	sub	rcx,rsi
	add	rcx,(1+sizeof.RecognitionContext)*2
	lea	rdx,[assembly_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	call	reserve_workspace
	xor	edx,edx
	mov	[breakpoint_token],dl
	call	extract_piece_of_line
	call	finish_extracted_parameter
	pop	[embedded_context]
	pop	[line_end]
	or	[rbx+SymbolTree_Leaf.flags],SYM_VARIABLE
	call	update_value_definition
	mov	[value_type],VALTYPE_SYMBOLIC
	mov	rsi,[assembly_workspace.memory_start]
	mov	rcx,rdi
	sub	rcx,rsi
	call	assign_value
	pop	rsi
	call	move_to_next_symbol
	jc	invalid_argument
	cmp	al,')'
	jne	invalid_argument
	inc	rsi
    prepare_macro_parameters:
	mov	rdi,[expression_workspace.memory_start]
	add	rdi,sizeof.LineExcerpt
	xor	eax,eax
	mov	[macro_greedy],al
	mov	[number_of_parameters],eax
    macro_parameter_declaration:
	call	move_to_next_symbol
	jc	macro_parameters_declared
	cmp	al,'&'
	sete	al
	mov	[contextless_processing],al
	jne	identify_macro_parameter_name
	inc	rsi
    identify_macro_parameter_name:
	mov	rbx,[new_local_namespace]
	mov	dl,SYMCLASS_PARAMETER
	push	rdi
	call	identify_symbol_in_namespace
	mov	rax,rdi
	pop	rdi
	jc	macro_parameters_declared
	test	rbx,rbx
	jz	invalid_argument
	cmp	rax,[new_local_namespace]
	jne	invalid_argument
	mov	eax,[number_of_parameters]
	shl	eax,4
	add	rax,[assembly_stack_base]
	lea	rcx,[rax+16]
	cmp	rcx,[assembly_stack_end]
	jbe	store_macro_parameter_leaf
	mov	rax,[assembly_stack_base]
	sub	rcx,rax
	call	grow_stack
	mov	[assembly_stack_base],rax
	add	rcx,rax
	mov	[assembly_stack_end],rcx
	mov	ecx,[number_of_parameters]
	shl	rcx,4
	add	rax,rcx
      store_macro_parameter_leaf:
	mov	[rax],rbx
	mov	cl,[contextless_processing]
	mov	[rax+8],cl
	lea	rdx,[expression_workspace]
	mov	ecx,sizeof.LineExcerpt
	call	reserve_workspace
	mov	[rdi+LineExcerpt.data_start],rsi
	mov	[rdi+LineExcerpt.data_end],rsi
	inc	[number_of_parameters]
	call	move_to_next_symbol
	jc	macro_parameters_declared
	cmp	al,':'
	je	macro_parameter_with_default_value
	cmp	al,'='
	je	macro_parameter_with_default_value
	cmp	al,'*'
	jne	next_parameter_declaration
	and	[rdi+LineExcerpt.data_start],0
	inc	rsi
	call	move_to_next_symbol
	jnc	next_parameter_declaration
	xor	al,al
	jmp	next_parameter_declaration
      macro_parameter_with_default_value:
	inc	rsi
	call	move_to_next_symbol
	jc	get_plain_default_value
	cmp	al,'<'
	je	get_enclosed_default_value
      get_plain_default_value:
	mov	dl,','
	xor	dh,dh
	mov	[breakpoint_token],'&'
	call	cut_piece_of_line
	jmp	next_parameter_declaration
      get_enclosed_default_value:
	inc	rsi
	mov	dl,'>'
	mov	dh,'<'
	mov	[breakpoint_token],0
	call	cut_piece_of_line
	cmp	al,'>'
	jne	invalid_argument
	inc	rsi
	call	move_to_next_symbol
	jc	macro_parameters_declared
      next_parameter_declaration:
	test	al,al
	jz	macro_parameters_declared
	inc	rsi
	add	rdi,sizeof.LineExcerpt
	cmp	al,','
	je	macro_parameter_declaration
	cmp	al,'&'
	jne	invalid_argument
	or	[macro_greedy],1
	call	move_to_next_symbol
	jnc	invalid_argument
      macro_parameters_declared:
	call	warp_to_next_symbol
       ; cmp	 [number_of_line_embeddings],0
       ; jne	 internal_error
	lea	rdx,[assembly_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	mov	rcx,[line_end]
	sub	rcx,rsi
	add	rcx,(1+sizeof.RecognitionContext)*2
	call	reserve_workspace
	xor	eax,eax
	mov	[breakpoint_token],al
	mov	[parameter_index],eax
    macro_parameter_definition:
	mov	eax,[number_of_parameters]
	mov	r10d,[parameter_index]
	sub	rax,r10
	jz	macro_parameters_ready
	jmp	get_macro_parameter
    macro_parameter_after_comma:
	mov	eax,[number_of_parameters]
	mov	r10d,[parameter_index]
	sub	rax,r10
	jz	macro_parameters_ready
	inc	rsi
      get_macro_parameter:
	mov	rdi,[assembly_workspace.memory_start]
	mov	ecx,[parameter_index]
	shl	rcx,4
	add	rcx,[assembly_stack_base]
	mov	rbx,[rcx]
	test	[assembly_mode],AMODE_DEFINITION
	setnz	dl
	or	dl,[rcx+8]
	mov	[contextless_processing],dl
	cmp	[macro_greedy],0
	je	standard_parameter_value
	cmp	eax,1
	ja	standard_parameter_value
	xor	edx,edx
	call	extract_piece_of_line
	jmp	parameter_value_ready
      standard_parameter_value:
	call	extract_argument_value
      parameter_value_ready:
	or	[rbx+SymbolTree_Leaf.flags],SYM_VARIABLE
	call	update_value_definition
	mov	[value_type],VALTYPE_SYMBOLIC
	cmp	rdi,[assembly_workspace.memory_start]
	je	empty_parameter_value
	call	finish_extracted_parameter
	push	rsi
	mov	rsi,[assembly_workspace.memory_start]
	mov	rcx,rdi
	sub	rcx,rsi
    assign_parameter_value:
	call	assign_value
	pop	rsi
    parameter_value_assigned:
	inc	[parameter_index]
	call	move_to_next_symbol
	jc	macro_parameter_definition
	cmp	al,','
	je	macro_parameter_after_comma
    macro_parameters_ready:
	mov	rdx,[instruction_value]
	mov	rcx,[instruction_body]
	sub	rcx,[rdx+ValueDefinition.value]
	push	rcx
	call	create_source_entry
	pop	rax
	jc	stack_limit_exceeded
	mov	[rbx+SourceEntry.type],SOURCE_MACRO
	mov	[rbx+SourceEntry.text],rdx
	mov	[rbx+SourceEntry.offset],eax
	or	[rdx+ValueDefinition.flags],VAL_IN_USE
	inc	[rdx+ValueDefinition.reference_count]
	mov	rax,[new_local_namespace]
	mov	[local_namespace],rax
	and	[rax+SymbolTree_Root.parameters],0
	mov	[rbx+SourceEntry.local_namespace],rax
	mov	rcx,[instruction_branch]
	test	rcx,rcx
	jz	instruction_assembled
	mov	[rbx+SourceEntry.name],rcx
	or	[rbx+SourceEntry.name_length],-1
	jmp	instruction_assembled
    stack_limit_exceeded:
	lea	rdx,[_stack_limit_exceeded]
	call	register_error
	test	[assembly_mode],AMODE_SKIP
	jnz	assembly_line
	test	[assembly_mode],AMODE_DEFINITION
	jz	assembly_line
	jmp	add_line_to_macro
    empty_parameter_value:
	mov	edi,[parameter_index]
	inc	rdi
	assert	sizeof.LineExcerpt = 1 shl 5
	shl	edi,5
	add	rdi,[expression_workspace.memory_start]
	mov	rax,[rdi+LineExcerpt.data_start]
	test	rax,rax
	jz	missing_argument
	mov	rcx,[rdi+LineExcerpt.data_end]
	sub	rcx,rax
	push	rsi
	mov	rsi,rax
	test	rcx,rcx
	jz	assign_parameter_value
	push	rbx rdx
	mov	rbx,rdi
	mov	rdi,[assembly_workspace.memory_start]
	add	rcx,2*(1+sizeof.RecognitionContext)
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	mov	al,40h
	cmp	[rbx+LineExcerpt.recognition_context],0
	je	parameter_with_current_context
	stosb
	mov	rax,rsi
	mov	rsi,[rbx+LineExcerpt.recognition_context]
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	rep	movsd
	mov	[context_boundary],rdi
	mov	rsi,rax
	jmp	copy_parameter_contents
      parameter_with_current_context:
	cmp	[contextless_processing],0
	jne	copy_parameter_contents
	stosb
	call	store_current_context
      copy_parameter_contents:
	call	store_token
	cmp	rsi,[rbx+LineExcerpt.data_end]
	jne	copy_parameter_contents
	call	store_context_reset_token
	pop	rdx rbx
	mov	rsi,[assembly_workspace.memory_start]
	mov	rcx,rdi
	sub	rcx,rsi
	jmp	assign_parameter_value
    finish_extracted_parameter:
	test	[assembly_mode],AMODE_DEFINITION
	jz	store_context_reset_token
	cmp	[embedded_context],0
	jne	store_context_reset_token
	retn
    store_context_reset_token:
	cmp	rdi,[context_boundary]
	je	context_reset_in_reused_token
	mov	al,40h
	stosb
      store_context_reset:
	xor	eax,eax
	assert	sizeof.RecognitionContext and 11b = 0
	mov	ecx,sizeof.RecognitionContext shr 2
	rep	stosd
	retn
      context_reset_in_reused_token:
	sub	rdi,sizeof.RecognitionContext
	jmp	store_context_reset

local_directive:
	test	[assembly_mode],AMODE_SKIP
	jnz	assembly_line
	test	[assembly_mode],AMODE_DEFINITION
	jnz	add_line_to_macro
	mov	rbx,[local_namespace]
	test	rbx,rbx
	jz	unexpected_instruction
	or	[symbol_definition],1
	mov	dl,SYMCLASS_PARAMETER
	call	identify_symbol_in_namespace
	jc	missing_argument
	test	rbx,rbx
	jz	invalid_argument
	cmp	rdi,[local_namespace]
	jne	invalid_argument
	or	[rbx+SymbolTree_Leaf.flags],SYM_VARIABLE
	call	update_value_definition
	mov	eax,[current_pass]
	mov	[rdx+ValueDefinition.pass],eax
	mov	[rdx+ValueDefinition.type],VALTYPE_NATIVE_COMMAND
	lea	rax,[local_symbol_name]
	mov	r11,[rdx+ValueDefinition.value]
	mov	[rdx+ValueDefinition.value],rax
	mov	rax,r11
	cmp	[rdx+ValueDefinition.block_length],0
	je	next_local_declaration
	and	[rdx+ValueDefinition.block_length],0
	call	mfree
    next_local_declaration:
	call	move_to_next_symbol
	jc	assembly_line
	cmp	al,','
	jne	invalid_argument
	inc	rsi
	jmp	local_directive
outscope_directive:
	test	[assembly_mode],AMODE_SKIP
	jnz	assemble_prefixed_instruction
	mov	rbx,[source_context]
	mov	eax,[rbx+SourceContext.number_of_entries]
	dec	rax
	imul	eax,sizeof.SourceEntry
	lea	rbx,[rbx+sizeof.SourceContext+rax]
	test	[assembly_mode],AMODE_DEFINITION
	jnz	define_outscope
	mov	rcx,[rbx+SourceEntry.local_namespace]
	test	[rcx+SymbolTree_Root.flags],NAMESPACE_UNATTACHED
	jnz	unexpected_instruction
	mov	rax,[rcx+SymbolTree_Root.chain]
	test	rax,rax
	jz	unexpected_instruction
    outscope_namespace_ok:
	mov	[parameter_namespace],rax
	test	[rax+SymbolTree_Root.flags],NAMESPACE_UNATTACHED
	jz	outscope_local_namespace_ok
	xor	eax,eax
    outscope_local_namespace_ok:
	mov	[local_namespace],rax
    assemble_prefixed_instruction:
	mov	[line_start],rsi
	mov	rax,[embedded_context]
	mov	[line_context],rax
	jmp	assemble_instruction
    define_outscope:
	cmp	[rbx+SourceEntry.type],SOURCE_MACRO
	je	assemble_prefixed_instruction
	jmp	ignored_directive

define_data:
	and	[label_leaf],0
define_labeled_data:
	movzx	eax,[rdx+ValueDefinition.attribute]
	mov	[data_unit_length],eax
	test	rax,rax
	jnz	data_unit_length_ok
	call	get_numeric_constant_value
	test	rdx,rdx
	jz	invalid_argument
	mov	ecx,4
	lea	rdi,[data_unit_length]
	call	fit_value
	jc	value_out_of_range
	js	value_out_of_range
	cmp	[data_unit_length],0
	je	value_out_of_range
	call	get_component
	jc	missing_argument
	cmp	al,':'
	je	data_unit_length_ok
	cmp	al,','
	jne	invalid_argument
    data_unit_length_ok:
	cmp	[label_leaf],0
	je	data_definition
	call	define_data_label
    data_definition:
	call	peek_at_component
	jc	missing_argument
	cmp	al,'?'
	je	single_uninitialized_unit
	call	get_constant_value
	cmp	al,30h
	je	numeric_data
	cmp	al,2Eh
	je	float_data
	cmp	al,22h
	jne	invalid_argument
	call	output_string
    data_outputted:
	call	get_component
	jc	instruction_assembled
	cmp	al,','
	jne	invalid_argument
	jmp	data_definition
    float_data:
	push	rsi
	push	rdx
	mov	ecx,[data_unit_length]
	call	initialize_output
	pop	rsi
	mov	ecx,[data_unit_length]
	call	fit_float
	pop	rsi
	jmp	data_outputted
    numeric_data:
	call	keep_value
	call	peek_at_component
	jc	single_data_unit
	cmp	al,1Ah
	jne	single_data_unit
	test	rdx,rdx
	jz	single_data_unit
	cmp	[rdx+ValueDefinition.type],VALTYPE_NATIVE_PREPOSITION
	jne	single_data_unit
	cmp	[rdx+ValueDefinition.value],PREPOSITION_DUP
	je	duplication_operator
    single_data_unit:
	mov	ecx,[data_unit_length]
	call	initialize_output
	call	get_kept_value
	mov	ecx,[data_unit_length]
	call	fit_value
	jc	data_out_of_range
	jmp	data_outputted
    data_out_of_range:
	call	clear_data_unit
	jmp	value_out_of_range
    single_uninitialized_unit:
	and	[current_component],0
	mov	ecx,[data_unit_length]
	call	uninitialized_output
	jmp	data_outputted
    duplication_operator:
	call	get_kept_value
	lea	rdi,[number_of_iterations]
	mov	ecx,4
	call	fit_value
	jc	value_out_of_range
	js	value_out_of_range
	xor	eax,eax
	mov	[current_component],al
	mov	[initial_parentheses],eax
	call	peek_at_component
	jc	invalid_argument
	cmp	al,'?'
	je	reserve_through_duplication
	mov	rdi,[expression_workspace.memory_start]
	mov	[expression_sequence_end],rdi
	or	[leave_opening_parentheses],1
    parse_duplicated_expression:
	call	parse_expression
	add	[initial_parentheses],ecx
	jrcxz	duplicated_value_parsed
	mov	rax,[expression_workspace.memory_start]
	mov	eax,[rax]
	test	rax,rax
	jnz	duplicated_value_parsed
	call	get_component
	jc	invalid_argument
	cmp	al,'?'
	jne	invalid_argument
	mov	rdi,[expression_workspace.memory_start]
	or	eax,-1
	stosd
    duplicated_value_parsed:
	mov	[expression_sequence_end],rdi
	and	[leave_opening_parentheses],0
	cmp	[initial_parentheses],1
	jb	duplicated_data_parsed
	ja	invalid_argument
	call	get_component
	jc	missing_closing_parenthesis
	cmp	al,')'
	je	duplicated_data_parsed
	cmp	al,','
	jne	invalid_argument
	mov	rdi,[expression_sequence_end]
	call	peek_at_component
	jc	invalid_argument
	mov	rdi,[expression_sequence_end]
	cmp	al,'?'
	jne	parse_duplicated_expression
	and	[current_component],0
	mov	ecx,4
	lea	rdx,[expression_workspace]
	call	reserve_workspace
	or	eax,-1
	stosd
	jmp	duplicated_value_parsed
    duplicated_data_parsed:
	cmp	[number_of_iterations],0
	je	data_outputted
    duplicated_data:
	mov	rax,[expression_workspace.memory_start]
	mov	[expression_sequence_cursor],rax
    generate_duplicate:
	mov	rax,[expression_sequence_cursor]
	cmp	rax,[expression_sequence_end]
	je	duplicate_outputted
	cmp	dword [rax],-1
	je	duplicated_uninitialized_unit
	push	rsi
	mov	rsi,rax
	mov	rdi,[calculation_workspace.memory_start]
	call	calculate_parsed_expression
	mov	[expression_sequence_cursor],rsi
	pop	rsi
	jc	duplicate_outputted
	call	pop_terms
	jc	invalid_argument
	call	get_calculated_constant_value
	cmp	al,30h
	je	duplicated_data_unit
	cmp	al,2Eh
	je	duplicated_data_unit
	cmp	al,22h
	jne	invalid_argument
	call	output_string
	jmp	generate_duplicate
    duplicated_data_unit:
	push	rax rdx
	mov	ecx,[data_unit_length]
	call	initialize_output
	pop	rdx rax
	mov	ecx,[data_unit_length]
	cmp	al,2Eh
	je	duplicated_float
	call	fit_value
	jc	data_out_of_range
	jmp	generate_duplicate
    duplicated_float:
	push	rsi
	mov	rsi,rdx
	call	fit_float
	pop	rsi
	jmp	generate_duplicate
    duplicated_uninitialized_unit:
	add	rax,4
	mov	[expression_sequence_cursor],rax
	mov	ecx,[data_unit_length]
	call	uninitialized_output
	jmp	generate_duplicate
    duplicate_outputted:
	dec	[number_of_iterations]
	jnz	duplicated_data
	jmp	data_outputted
    reserve_through_duplication:
	and	[current_component],0
	mov	eax,[number_of_iterations]
	mul	[data_unit_length]
	test	rdx,rdx
	jnz	duplication_overflow
	mov	rcx,rax
	call	uninitialized_output
	jmp	data_outputted
    duplication_overflow:
	lea	rdx,[_area_overflow]
	call	register_error
	jmp	data_outputted
    output_string:
	push	rsi
	mov	rsi,rdx
	mov	ecx,[rsi]
	call	initialize_output
	lodsd
	mov	rcx,rax
	rep	movsb
	pop	rsi
	mov	ecx,[data_unit_length]
	xor	edx,edx
	div	ecx
	test	rdx,rdx
	jz	string_outputted
	sub	rcx,rdx
	push	rcx
	call	initialize_output
	pop	rcx
	xor	al,al
	rep	stosb
      string_outputted:
	retn
    define_data_label:
	push	rsi
	call	get_current_address_value
	lea	rdi,[rsi+rcx]
	mov	ecx,4+4+8
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	; RDI follows a moved workspace. Refresh the address record's base too.
	mov	rsi,[rdx+Workspace.memory_start]
	mov	edx,[data_unit_length]
	bsr	eax,edx
	inc	al
	shr	al,3
	inc	al
	stosd
	mov	[rdi],edx
	add	rdi,rax
	xor	eax,eax
	stosq
	mov	rbx,[label_leaf]
	call	create_constant_value_definition
	test	rdx,rdx
	jz	data_label_defined
	mov	rcx,rdi
	sub	rcx,rsi
	call	assign_shiftable_value
      data_label_defined:
	call	update_current_label
	pop	rsi
	retn

reserve_labeled_data:
	movzx	eax,[rdx+ValueDefinition.attribute]
	mov	[data_unit_length],eax
	call	define_data_label
	jmp	data_reservation
reserve_data:
	movzx	eax,[rdx+ValueDefinition.attribute]
	mov	[data_unit_length],eax
    data_reservation:
	call	get_numeric_constant_value
	test	rdx,rdx
	jz	invalid_argument
	mov	ecx,4
	mov	rdi,[assembly_workspace.memory_start]
	call	fit_value
	jc	reservation_out_of_range
	js	reservation_out_of_range
	mov	eax,[rdi]
	mul	[data_unit_length]
	test	rdx,rdx
	jnz	reservation_overflow
	mov	rcx,rax
	call	uninitialized_output
	jmp	instruction_assembled
    reservation_out_of_range:
	lea	rdx,[_value_out_of_range]
	call	register_error
	jmp	instruction_assembled
    reservation_overflow:
	lea	rdx,[_area_overflow]
	call	register_error
	jmp	instruction_assembled

include_labeled_data:
	mov	[data_unit_length],1
	call	define_data_label
include_data:
	xor	eax,eax
	mov	[data_offset],eax
	mov	[file_offset],rax
	call	get_constant_value
	cmp	al,22h
	jne	invalid_argument
	push	rsi
	call	prepare_file_path
	pop	rsi
	call	get_component
	jc	include_all_available_data
	cmp	al,':'
	jne	get_data_length
	call	get_numeric_constant_value
	test	rdx,rdx
	jz	invalid_argument
	lea	rdi,[file_offset]
	mov	ecx,8
	call	fit_value
	jc	value_out_of_range
	js	value_out_of_range
	call	get_component
	jc	include_all_available_data
    get_data_length:
	cmp	al,','
	jne	invalid_argument
	call	get_numeric_constant_value
	test	rdx,rdx
	jz	invalid_argument
	lea	rdi,[data_length]
	mov	ecx,4
	call	fit_value
	jc	value_out_of_range
	js	value_out_of_range
	push	rsi
	mov	ecx,[data_length]
	call	initialize_output
	mov	rsi,[assembly_workspace.memory_start]
	call	get_file_data
	test	rbx,rbx
	jnz	read_from_file
	mov	rsi,[local_path]
	call	get_file_data
	test	rbx,rbx
	jz	data_file_not_found
      read_from_file:
	call	read_file_data
	jc	file_data_not_read
	pop	rsi
	jmp	instruction_assembled
    data_file_not_found:
	xor	al,al
	mov	ecx,[data_length]
	rep	stosb
	mov	rbx,rsi
	lea	rdx,[_source_file_not_found]
	call	register_error
	pop	rsi
	jmp	instruction_assembled
    include_all_available_data:
	push	rsi
	mov	rsi,[assembly_workspace.memory_start]
	call	get_file_data
	test	rbx,rbx
	jnz	measure_available_data
	mov	rsi,[local_path]
	call	get_file_data
	test	rbx,rbx
	jz	data_file_not_found
      measure_available_data:
	mov	ecx,dword [rbx+FileData.length]
	mov	edx,dword [rbx+FileData.length+4]
	sub	ecx,dword [file_offset]
	sbb	edx,dword [file_offset+4]
	jc	file_data_not_read
	jnz	out_of_memory
	mov	[data_length],ecx
	push	rbx
	call	initialize_output
	pop	rbx
	call	read_file_data
	jc	file_data_not_read
	pop	rsi
	jmp	instruction_assembled
    file_data_not_read:
	mov	rbx,rsi
	lea	rdx,[_error_reading_file]
	call	register_error
	pop	rsi
	jmp	instruction_assembled

load_value:
	or	[symbol_definition],1
	mov	dl,SYMCLASS_EXPRESSION
	call	identify_symbol
	jc	missing_argument
	test	rbx,rbx
	jz	invalid_identifier
	mov	[label_leaf],rbx
	mov	[size_specified],0
	call	peek_at_component
	jc	load_syntax_error
	cmp	al,':'
	je	size_after_separator
	cmp	al,1Ah
	jne	get_load_size
	test	rdx,rdx
	jz	get_load_size
	cmp	[rdx+ValueDefinition.type],VALTYPE_NATIVE_PREPOSITION
	jne	get_load_size
	cmp	[rdx+ValueDefinition.value],PREPOSITION_FROM
	jne	load_syntax_error
	and	[current_component],0
	jmp	get_source_address
    size_after_separator:
	and	[current_component],0
    get_load_size:
	call	get_numeric_constant_value
	test	rdx,rdx
	jz	load_syntax_error
	or	[size_specified],1
	lea	rdi,[value_length]
	mov	ecx,4
	call	fit_value
	jc	value_out_of_range
	js	value_out_of_range
	call	get_component
	jc	load_syntax_error
	cmp	al,1Ah
	jne	load_syntax_error
	test	rdx,rdx
	jz	load_syntax_error
	cmp	[rdx+ValueDefinition.type],VALTYPE_NATIVE_PREPOSITION
	jne	load_syntax_error
	cmp	[rdx+ValueDefinition.value],PREPOSITION_FROM
	jne	load_syntax_error
    get_source_address:
	call	peek_at_component
	jc	invalid_argument
	cmp	al,':'
	je	load_from_output_offset
	mov	rax,[current_area]
	mov	[data_area],rax
	and	[data_area_symbol],0
	and	[leave_opening_parentheses],0
	mov	rdi,[expression_workspace.memory_start]
	call	parse_expression
	call	peek_at_component
	jc	source_address_parsed
	cmp	al,':'
	jne	source_address_parsed
	and	[current_component],0
	mov	rdi,[expression_workspace.memory_start]
	call	get_area_value
	jc	invalid_area
	mov	[data_area],rdx
	mov	[data_area_symbol],rbx
	mov	rdi,[expression_workspace.memory_start]
	call	parse_expression
    source_address_parsed:
	call	calculate_relative_address
	jc	invalid_argument
	lea	rdi,[data_offset]
	mov	ecx,4
	call	fit_value
	jc	data_out_of_area
	js	data_out_of_area
	lea	rdx,[assembly_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	mov	eax,[value_length]
	stosd
	mov	rcx,rax
	call	reserve_workspace
	mov	rdx,[data_area]
	call	load_from_area
	jc	loaded_no_value
    value_loaded:
	mov	rbx,[label_leaf]
	call	update_value_definition
	test	rdx,rdx
	jz	instruction_assembled
	push	rsi
	mov	rsi,[assembly_workspace.memory_start]
	mov	ecx,[rsi]
	add	rcx,4
	mov	[value_type],VALTYPE_STRING
	call	assign_value
	pop	rsi
	jmp	instruction_assembled
    load_syntax_error:
	lea	rdx,[_invalid_argument]
	jmp	error_while_loading
    data_out_of_area:
	lea	rdx,[_address_out_of_range]
    error_while_loading:
	call	register_error
    loaded_no_value:
	mov	rdi,[assembly_workspace.memory_start]
	xor	eax,eax
	stosd
	jmp	value_loaded
   calculate_relative_address:
	push	rsi
	mov	rsi,[expression_workspace.memory_start]
	mov	rdi,[calculation_workspace.memory_start]
	call	calculate_parsed_expression
	jc	invalid_relative_address
	mov	rbx,rdi
	mov	rdi,[expression_workspace.memory_start]
	mov	rsi,rdi
	mov	eax,EXPR_SYMBOL_VALUE
	stosd
	mov	rdx,[data_area]
	mov	rax,[data_area_symbol]
	test	rax,rax
	jnz	data_area_symbol_ok
	mov	rax,[void_symbol]
	mov	[rax+SymbolTree_Leaf.definition],rdx
      data_area_symbol_ok:
	stosq
	mov	rax,rdx
	stosq
	mov	eax,EXPR_OPERATOR
	stosd
	lea	rax,[extract_first_term_metadata]
	stosq
	mov	eax,EXPR_OPERATOR
	stosd
	lea	rax,[calculate_sub]
	stosq
	xor	eax,eax
	stosd
	mov	rdi,rbx
	call	calculate_parsed_expression
	jc	invalid_relative_address
	call	pop_terms
	jc	invalid_relative_address
	cmp	[size_specified],0
	jne	addressed_length_ok
	and	[value_length],0
	mov	rdx,[rdi+ExpressionTerm.metadata]
	test	rdx,rdx
	jz	addressed_length_ok
	cmp	qword [rdx],0
	jne	addressed_length_ok
	add	rdx,8
	mov	rsi,rdi
	mov	ecx,4
	lea	rdi,[value_length]
	call	fit_value
	jc	invalid_relative_address
	js	invalid_relative_address
	mov	ecx,[rdx]
	cmp	qword [rdx+4+rcx],0
	jne	invalid_relative_address
	mov	rdi,rsi
      addressed_length_ok:
	pop	rsi
	mov	rax,rdi
      check_for_uncanceled_terms:
	add	rax,sizeof.ExpressionTerm
	cmp	[rax+ExpressionTerm.attributes],0
	je	relative_address_ok
	cmp	[rax+ExpressionTerm.metadata],0
	je	check_for_uncanceled_terms
	lea	rdx,[_address_out_of_range]
	call	register_error
      relative_address_ok:
	call	get_term_value
	clc
	retn
      invalid_relative_address:
	pop	rsi
	stc
	retn
    load_from_output_offset:
	call	read_output_offset
	jc	value_out_of_range
	lea	rdx,[assembly_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	mov	eax,[value_length]
	stosd
	mov	rcx,rax
	call	reserve_workspace
	push	rsi
	call	read_from_output
	pop	rsi
	cmp	[value_length],0
	jne	data_out_of_area
	jmp	value_loaded
    read_output_offset:
	and	[current_component],0
	call	get_numeric_constant_value
	test	rdx,rdx
	jz	output_offset_out_of_range
	push	rdi
	lea	rdi,[file_offset]
	mov	ecx,8
	call	fit_value
	pop	rdi
	jc	output_offset_out_of_range
	js	output_offset_out_of_range
	cmp	[size_specified],0
	jne	output_offset_ok
	and	[value_length],0
	mov	rdx,[rdi+ExpressionTerm.metadata]
	test	rdx,rdx
	jz	output_offset_ok
	cmp	qword [rdx],0
	jne	output_offset_ok
	add	rdx,8
	mov	ecx,4
	lea	rdi,[value_length]
	call	fit_value
	jc	output_offset_out_of_range
	js	output_offset_out_of_range
      output_offset_ok:
	clc
	retn
      output_offset_out_of_range:
	stc
	retn

store_value:
	mov	[size_specified],0
	call	get_constant_value
	cmp	al,22h
	je	store_string_value
	cmp	al,30h
	jne	invalid_argument
	call	keep_value
	call	peek_at_component
	jc	invalid_argument
	cmp	al,':'
	je	size_after_value
	cmp	al,1Ah
	jne	size_before_value
	test	rdx,rdx
	jz	invalid_argument
	cmp	[rdx+ValueDefinition.type],VALTYPE_NATIVE_PREPOSITION
	je	get_destination_address
    size_before_value:
	or	[size_specified],1
	call	get_kept_value
	lea	rdi,[value_length]
	mov	ecx,4
	call	fit_value
	jc	value_out_of_range
	js	value_out_of_range
	call	get_constant_value
	cmp	al,22h
	je	value_after_size_ok
	cmp	al,30h
	jne	invalid_argument
    value_after_size_ok:
	call	keep_value
	jmp	value_with_size_ready
    store_string_value:
	mov	eax,[rdx]
	mov	[value_length],eax
	call	keep_value
	call	peek_at_component
	jc	invalid_argument
	cmp	al,':'
	jne	check_symbol_after_value_with_size
    size_after_value:
	and	[current_component],0
	call	get_constant_value
	cmp	al,30h
	jne	invalid_argument
	or	[size_specified],1
	lea	rdi,[value_length]
	mov	ecx,4
	call	fit_value
	jc	value_out_of_range
	js	value_out_of_range
    value_with_size_ready:
	call	peek_at_component
	jc	invalid_argument
    check_symbol_after_value_with_size:
	cmp	al,1Ah
	jne	invalid_argument
	test	rdx,rdx
	jz	invalid_argument
	cmp	[rdx+ValueDefinition.type],VALTYPE_NATIVE_PREPOSITION
	jne	invalid_argument
    get_destination_address:
	cmp	[rdx+ValueDefinition.value],PREPOSITION_AT
	jne	invalid_argument
	and	[current_component],0
	call	peek_at_component
	jc	invalid_argument
	cmp	al,':'
	je	store_at_output_offset
	mov	rax,[current_area]
	mov	[data_area],rax
	and	[data_area_symbol],0
	and	[leave_opening_parentheses],0
	mov	rdi,[expression_workspace.memory_start]
	call	parse_expression
	call	peek_at_component
	jc	destination_address_parsed
	cmp	al,':'
	jne	destination_address_parsed
	and	[current_component],0
	mov	rdi,[expression_workspace.memory_start]
	call	get_area_value
	jc	invalid_area
	mov	ecx,[current_pass]
	cmp	[rdx+ValueDefinition.pass],ecx
	jne	invalid_area
	mov	[data_area],rdx
	mov	[data_area_symbol],rbx
	mov	rdi,[expression_workspace.memory_start]
	call	parse_expression
    destination_address_parsed:
	call	calculate_relative_address
	jc	invalid_argument
	lea	rdi,[data_offset]
	mov	ecx,4
	call	fit_value
	jc	store_out_of_area
	js	store_out_of_area
	call	prepare_area_to_write
	call	get_kept_value
	call	fit_value
	jc	value_out_of_range
	jmp	instruction_assembled
    store_out_of_area:
	lea	rdx,[_address_out_of_range]
	call	register_error
	jmp	instruction_assembled
    store_at_output_offset:
	call	read_output_offset
	jc	value_out_of_range
	mov	ecx,[value_length]
	lea	rdx,[assembly_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	call	reserve_workspace
	call	get_kept_value
	mov	ecx,[value_length]
	call	fit_value
	jc	value_out_of_range
	push	rsi
	mov	rsi,[assembly_workspace.memory_start]
	call	rewrite_output
	pop	rsi
	cmp	[value_length],0
	jne	store_out_of_area
	jmp	instruction_assembled

display_data:
	call	get_constant_value
	cmp	al,30h
	je	display_character_data
	cmp	al,22h
	jne	invalid_argument
	call	display_string_data
    display_next_value:
	call	get_component
	jc	assembly_line
	cmp	al,','
	jne	invalid_argument
	jmp	display_data
    display_character_data:
	call	display_single_byte_data
	jmp	display_next_value

format_directive:
	mov	rdx,[rbx+SymbolTree_Leaf.branch]
	call	get_symbol_namespace
	and	[symbol_definition],0
	mov	dl,SYMCLASS_INSTRUCTION
	call	identify_symbol_in_namespace
	jc	invalid_argument
	test	rbx,rbx
	jz	invalid_argument
	mov	al,[rbx+SymbolTree_Leaf.class]
	cmp	al,SYMCLASS_INSTRUCTION
	jne	invalid_argument
	call	get_available_value
	jc	invalid_argument
	jmp	prefixed_directive
format_executable:
	or	[output_executable],1
format_binary:
	call	get_component
	jc	instruction_assembled
	cmp	al,1Ah
	jne	invalid_argument
	test	rdx,rdx
	jz	invalid_argument
	cmp	[rdx+ValueDefinition.type],VALTYPE_NATIVE_PREPOSITION
	jne	invalid_argument
	cmp	[rdx+ValueDefinition.value],PREPOSITION_AS
	jne	invalid_argument
	cmp	[output_extension],0
	jne	repeated_declaration
	call	get_constant_value
	cmp	al,22h
	jne	invalid_argument
	mov	rdi,rsi
	mov	ecx,[rdx]
	mov	[output_extension_length],ecx
	lea	rsi,[zero_value]
	jrcxz	store_extension
	lea	rsi,[rdx+4]
    store_extension:
	mov	rbx,[auxiliary_output_areas]
	call	get_from_map
	jnc	extension_stored
	xor	eax,eax
	mov	ecx,[output_extension_length]
	call	put_into_map
    extension_stored:
	mov	[output_extension],rsi
    validate_extension:
	lea	rbx,[characters]
    scan_extension:
	test	rcx,rcx
	jz	extension_valid
	lodsb
	xlatb
	test	al,al
	jz	invalid_argument
	dec	rcx
	jmp	scan_extension
    extension_valid:
	mov	rsi,rdi
	jmp	instruction_assembled

custom_error:
	mov	rdi,[assembly_workspace.memory_start]
	add	rdi,4
    create_custom_error_message:
	push	rdi
	call	get_constant_value
	pop	rdi
	cmp	al,30h
	je	attach_byte_to_error_message
	cmp	al,22h
	jne	invalid_argument
	mov	rbx,rdx
	mov	ecx,[rdx]
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	mov	rdx,rsi
	lea	rsi,[rbx+4]
	mov	ecx,[rbx]
	rep	movsb
	mov	rsi,rdx
	jmp	collect_next_part_of_message
    attach_byte_to_error_message:
	mov	rbx,rdx
	mov	ecx,1
	lea	rdx,[assembly_workspace]
	call	reserve_workspace
	mov	rdx,rbx
	mov	ecx,1
	call	fit_value
	jc	value_out_of_range
	inc	rdi
    collect_next_part_of_message:
	push	rdi
	call	get_component
	pop	rdi
	jc	custom_error_message_ready
	cmp	al,','
	jne	invalid_argument
	jmp	create_custom_error_message
    custom_error_message_ready:
	mov	rdx,[assembly_workspace.memory_start]
	sub	rdi,rdx
	sub	rdi,4
	mov	[rdx],edi
	call	register_volatile_error
	test	rdx,rdx
	jz	instruction_assembled
	or	[rdx+Error.flags],ERR_CUSTOM
	jmp	instruction_assembled

choose_to_remove_comments:
	and	[preprocessing_mode],not PMODE_RETAIN_COMMENTS
	jmp	instruction_assembled
choose_to_retain_comments:
	or	[preprocessing_mode],PMODE_RETAIN_COMMENTS
	jmp	instruction_assembled
choose_to_combine_lines:
	and	[preprocessing_mode],not PMODE_ISOLATE_LINES
	jmp	instruction_assembled
choose_to_isolate_lines:
	or	[preprocessing_mode],PMODE_ISOLATE_LINES
	jmp	instruction_assembled

missing_argument:
	lea	rdx,[_missing_argument]
	call	register_error
	jmp	assembly_line

invalid_argument:
	lea	rdx,[_invalid_argument]
	call	register_error
	jmp	assembly_line

invalid_identifier:
	lea	rdx,[_invalid_identifier]
	call	register_error
	jmp	assembly_line

value_out_of_range:
	lea	rdx,[_value_out_of_range]
	call	register_error
	jmp	assembly_line

missing_closing_parenthesis:
	lea	rdx,[_missing_closing_parenthesis]
	call	register_error
	jmp	assembly_line

unexpected_instruction:
	lea	rdx,[_unexpected_instruction]
	call	register_error
	jmp	assembly_line

repeated_declaration:
	lea	rdx,[_repeated_declaration]
	call	register_error
	jmp	assembly_line
