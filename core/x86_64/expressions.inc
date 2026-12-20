; ExpressionTerm is the evaluation stack record. The compiled stream
; uses a dword tag followed by one or two qword operands. A zero tag
; terminates the stream without an operand.

struct ExpressionTerm
	attributes dd ?		; EXPR_# in low byte, plus any EXPRF_#
	metadata dq ?
	value dq ?
ends

EXPR_NUMBER = 30h
EXPR_STRING = 22h
EXPR_FLOAT = 2Eh

EXPR_SYMBOL_VALUE = 10h
EXPR_OPERATOR = 20h
EXPR_SYMBOL = 40h

EXPR_POLYNOMIAL = 31h

EXPR_MISSING_ARGUMENT = 29h
EXPR_MISSING_PARENTHESIS = 28h

EXPRF_VALUE_IN_WORKSPACE = 100h
EXPRF_CALM_LITERAL = 200h

EXPRF_OPERATOR_UNARY = 1000h

convert_number:
; in:
;  rdx - 32-bit length followed by a string of that length
; out:
;  cf set when number has no known prefix or suffix but is not a plain decimal number
;  when cf = 0:
;   rdx - 32-bit length followed by binary data of that length, null when string did not represent a valid number
;  when cf = 1:
;   rdx preserved
; preserves: rsi
	mov	rdi,[value_workspace.memory_start]
	add	rdi,[value_position]
	mov	ecx,[rdx]
	add	rdx,4
	cmp	byte [rdx],'$'
	je	pascal_hexadecimal_number
	cmp	ecx,2
	jb	check_number_suffix
	cmp	word [rdx],'0x'
	je	c_hexadecimal_number
    check_number_suffix:
	movzx	eax,byte [rdx+rcx-1]
	mov	al,[rbp+rax]
	cmp	al,'h'
	je	suffixed_hexadecimal_number
	cmp	al,'b'
	je	suffixed_binary_number
	cmp	al,'o'
	je	suffixed_octal_number
	cmp	al,'q'
	je	suffixed_octal_number
	cmp	al,'d'
	jne	decimal_number
	or	ah,1
	dec	rcx
	jz	invalid_number
    decimal_number:
	mov	rbx,rcx
      check_decimal_digits:
	mov	al,[rdx+rbx-1]
	cmp	al,27h
	je	check_decimal_padding
	cmp	al,'_'
	je	check_decimal_padding
	cmp	al,'0'
	jb	unknown_number
	cmp	al,'9'
	ja	unknown_number
      check_next_decimal_digit:
	dec	rbx
	jnz	check_decimal_digits
	push	rcx rdx
	add	rcx,12
	lea	rdx,[value_workspace]
	call	reserve_workspace
	xor	eax,eax
	mov	dword [rdi+4],eax
	add	rax,4
	mov	dword [rdi],eax
	pop	rdx rbx
    convert_decimal_number:
	mov	al,[rdx]
	cmp	al,27h
	je	skip_decimal_digit
	cmp	al,'_'
	je	skip_decimal_digit
	sub	al,'0'
	mov	ecx,[rdi]
	xor	ecx,ecx
      add_decimal_digit:
	add	rcx,4
	movzx	eax,al
	add	[rdi+rcx],eax
	setc	al
	sets	ah
	cmp	ecx,[rdi]
	jb	add_decimal_digit
	or	ah,al
	jz	decimal_digit_added
	xor	ah,ah
	add	rcx,4
	mov	[rdi+rcx],eax
	mov	[rdi],ecx
      decimal_digit_added:
	dec	rbx
	jz	decimal_number_converted
      next_decimal_digit:
	inc	rdx
	push	rbx rdx
	mov	ebx,10
	xor	ecx,ecx
	xor	edx,edx
      multiply_decimal_number:
	add	rcx,4
	mov	eax,[rdi+rcx]
	mov	[rdi+rcx],edx
	mul	ebx
	add	[rdi+rcx],eax
	cmp	ecx,[rdi]
	jb	multiply_decimal_number
	test	rdx,rdx
	jz	decimal_number_multiplied
	add	rcx,4
	mov	[rdi+rcx],edx
	mov	[rdi],ecx
      decimal_number_multiplied:
	pop	rdx rbx
	xor	eax,eax
	jmp	convert_decimal_number
      check_decimal_padding:
	cmp	rbx,rcx
	jne	check_next_decimal_digit
	dec	rcx
	jmp	check_next_decimal_digit
      skip_decimal_digit:
	inc	rdx
	dec	rbx
	jnz	convert_decimal_number
      decimal_number_converted:
	lea	rdx,[rdi+4]
	mov	ecx,[rdi]
	dec	rcx
    optimize_number:
	movsx	eax,byte [rdx+rcx-1]
	cmp	ah,[rdx+rcx]
	jne	number_optimized
	loop	optimize_number
	cmp	byte [rdx],0
	je	number_finished
      number_optimized:
	inc	rcx
      number_finished:
	sub	rdx,4
	mov	[rdx],ecx
	lea	rdi,[rdx+4+rcx]
	sub	rdi,[value_workspace.memory_start]
	mov	[value_position],rdi
       ; clc
	retn
    c_hexadecimal_number:
	sub	rcx,3
	jc	invalid_number
	add	rdx,2
	jmp	hexadecimal_number
    pascal_hexadecimal_number:
	inc	rdx
    suffixed_hexadecimal_number:
	sub	rcx,2
	jc	invalid_number
    hexadecimal_number:
	push	rdx rcx
	shr	ecx,1
	add	rcx,6
	lea	rdx,[value_workspace]
	call	reserve_workspace
	pop	rbx rdx
	push	rdi
	xor	eax,eax
	stosd
	mov	[rdi],al
	xor	cl,cl
      hexadecimal_digit:
	movzx	eax,byte [rdx+rbx]
	cmp	al,27h
	je	skip_hexadecimal_digit
	cmp	al,'_'
	je	skip_hexadecimal_digit
	mov	al,[rbp+rax]
	sub	al,'0'
	jc	invalid_digit
	cmp	al,10
	jb	hexadecimal_digit_ok
	sub	al,'a'-'0'
	jc	invalid_digit
	add	al,10
	cmp	al,16
	jae	invalid_digit
      hexadecimal_digit_ok:
	shl	al,cl
	or	[rdi],al
	sub	rbx,1
	jc	number_converted
	xor	cl,4
	jnz	hexadecimal_digit
	inc	rdi
	mov	[rdi],cl
	jmp	hexadecimal_digit
      skip_hexadecimal_digit:
	sub	rbx,1
	jnc	hexadecimal_digit
    number_converted:
	pop	rdx
	inc	rdi
	and	byte [rdi],0
	add	rdx,4
	mov	rcx,rdi
	sub	rcx,rdx
	jmp	optimize_number
    suffixed_binary_number:
	sub	rcx,2
	jc	invalid_number
	push	rdx rcx
	shr	ecx,3
	add	rcx,6
	lea	rdx,[value_workspace]
	call	reserve_workspace
	pop	rbx rdx
	push	rdi
	xor	eax,eax
	stosd
	mov	[rdi],al
	xor	cl,cl
      binary_digit:
	mov	al,[rdx+rbx]
	cmp	al,27h
	je	skip_binary_digit
	cmp	al,'_'
	je	skip_binary_digit
	sub	al,'0'
	jc	invalid_digit
	cmp	al,2
	jae	invalid_digit
	shl	al,cl
	or	[rdi],al
	sub	rbx,1
	jc	number_converted
	inc	cl
	and	cl,111b
	jnz	binary_digit
	inc	rdi
	mov	[rdi],cl
	jmp	binary_digit
      skip_binary_digit:
	sub	rbx,1
	jnc	binary_digit
	jmp	number_converted
    suffixed_octal_number:
	sub	rcx,2
	jc	invalid_number
	push	rdx rcx
	shr	ecx,1
	add	rcx,6
	lea	rdx,[value_workspace]
	call	reserve_workspace
	pop	rbx rdx
	push	rdi
	xor	eax,eax
	stosd
	mov	[rdi],al
	xor	cl,cl
      octal_digit:
	mov	al,[rdx+rbx]
	cmp	al,27h
	je	skip_octal_digit
	cmp	al,'_'
	je	skip_octal_digit
	sub	al,'0'
	jc	invalid_digit
	cmp	al,8
	jae	invalid_digit
	shl	eax,cl
	or	[rdi],al
	add	cl,3
	cmp	cl,8
	jb	skip_octal_digit
	sub	cl,8
	inc	rdi
	mov	[rdi],ah
	xor	eax,eax
      skip_octal_digit:
	sub	rbx,1
	jnc	octal_digit
	jmp	number_converted
    unknown_number:
	test	ah,ah
	jnz	invalid_number
	sub	rdx,4
	stc
	retn
    invalid_digit:
	pop	rdi
    invalid_number:
	xor	edx,edx
	mov	al,30h
	clc
	retn

convert_number_back:
; in:
;  rdx - 32-bit length followed by binary data of that length
; out:
;  rdx - 32-bit length followed by a string of that length
; note:
;  the number is treated as unsigned
;  returned string is in temporary storage and should be copied out of it immediately
	mov	rdi,[value_workspace.memory_start]
	add	rdi,[value_position]
	mov	ecx,[rdx]
	lea	rcx,[rcx*4+8]		; do not wrap the reserve at 1 GiB
	mov	rsi,rdx
	lea	rdx,[value_workspace]
	call	reserve_workspace
	lodsd
	lea	rbx,[rdi+4+(rax+1)*4]
	mov	rdx,rdi
	mov	rcx,rax
	rep	movsb
	xchg	rax,rcx
	stosd
	jrcxz	highest_dword_offset_ok
	dec	rcx
	and	ecx,not 11b
    highest_dword_offset_ok:
	mov	rsi,rdx
	mov	rdi,rbx
	push	rdi
    obtain_digit:
	xor	edx,edx
    divide_highest_dwords:
	mov	eax,[rsi+rcx]
	call	div10
	test	rax,rax
	jnz	more_digits_to_come
	sub	rcx,4
	jnc	divide_highest_dwords
	pop	rcx
	cmp	rcx,rdi
	je	store_final_digit
	test	dl,dl
	jz	finish_number
    store_final_digit:
	add	dl,'0'
	dec	rdi
	mov	[rdi],dl
    finish_number:
	sub	rcx,rdi
	sub	rdi,4
	mov	[rdi],ecx
	mov	rdx,rdi
	retn
    more_digits_to_come:
	mov	rbx,rcx
    divide_remaining_dwords:
	mov	[rsi+rbx],eax
	sub	rbx,4
	jc	store_digit
	mov	eax,[rsi+rbx]
	call	div10
	jmp	divide_remaining_dwords
    store_digit:
	add	dl,'0'
	dec	rdi
	mov	[rdi],dl
	jmp	obtain_digit
    div10:
       ; cmp	 edx,10
       ; jae	 internal_error
	push	rbx rcx
	push	rax
	mov	rbx,rax
	mov	rcx,rdx
	shld	edx,eax,2
	sub	ebx,edx
	sbb	ecx,0
	mov	rax,rbx
	mov	ebx,1999999Ah
	mul	ebx
	mov	rax,rcx
	imul	eax,ebx
	add	rax,rdx
	pop	rdx
	imul	ecx,eax,10
	sub	rdx,rcx
	cmp	edx,10
	jb	div10_done
	sub	rdx,10
	inc	rax
      div10_done:
	pop	rcx rbx
	retn

fit_value:
; in:
;  rdx - 32-bit length followed by numeric data
;  ecx = number of bytes that the value has to fit into
;  rdi - buffer for the specified amount of bytes, null when just checking whether value fits in range
; out:
;  sf set when value is negative
;  cf set if value does not fit into extended range for specified size
;  when cf = 0:
;   rdi - value fit into specified amount of bytes
; preserves: rdx, rsi, rdi
; note: when value is zero, it fits even into zero byte range
	mov	rbx,rcx
	cmp	[rdx],ecx
	jbe	term_in_range
	xor	al,al
	cmp	[rdx+4+rcx],al
	je	check_redundant_bytes
	dec	al
	cmp	[rdx+4+rcx],al
	jne	term_out_of_range
	jrcxz	term_out_of_range
    check_redundant_bytes:
	inc	rcx
	cmp	ecx,[rdx]
	je	term_in_range
	cmp	[rdx+4+rcx],al
	je	check_redundant_bytes
    term_out_of_range:
	mov	ecx,[rdx]
	mov	al,[rdx+4+rcx-1]
	test	al,al
	stc
	retn
    term_in_range:
	test	rdi,rdi
	jz	value_fit
	mov	ecx,[rdx]
	cmp	rcx,rbx
	jbe	copy_value
	mov	rcx,rbx
    copy_value:
	lea	rax,[rdx+4]
	xchg	rax,rsi
	call	copy_bytes
	mov	rsi,rax
	mov	ecx,[rdx]
	movsx	eax,byte [rdx+4+rcx-1]
	mov	al,ah
	mov	rcx,rbx
	mov	r10d,[rdx]
	sub	rcx,r10
	jbe	value_ready
	rep	stosb
    value_ready:
	sub	rdi,rbx
    value_fit:
	test	al,al
	clc
	retn

start_decimal_converter:
; preserves: rbx
	lea	rdx,[value_workspace]
	mov	rdi,[value_position]
	mov	[converter_position],edi
	add	rdi,[rdx+Workspace.memory_start]
	mov	ecx,2*sizeof.FloatData
	call	reserve_workspace
	lea	rcx,[rdi+2*sizeof.FloatData]
	sub	rcx,[rdx+Workspace.memory_start]
	mov	[value_position],rcx
	mov	rsi,rdi
	xor	eax,eax
	assert	sizeof.FloatData and 11b = 0
	mov	ecx,sizeof.FloatData shr 2
	rep	stosd
	mov	rdx,rdi
	mov	ecx,sizeof.FloatData shr 2
	rep	stosd
	mov	[rdx+FloatData.exponent],7
	retn

convert_decimal_digit:
; in:
;  al = value of subsequent digit
;  ecx = number of zero digits to insert before
; out:
;  rdi - FloatData holding the value corresponding to digits converted so far
; note: start_decimal_converter should be called before converting the first digit
	mov	rsi,[value_workspace.memory_start]
	mov	r10d,[converter_position]
	add	rsi,r10
	mov	rdi,rsi
	shl	eax,24
	mov	[rsi+sizeof.FloatData+FloatData.mantissa],eax
	jrcxz	multiply_by_ten
	inc	rcx
	call	multiply_float_by_power_of_ten
	jmp	add_subsequent_digit
      multiply_by_ten:
	mov	ecx,10
	call	multiply_float_by_unsigned_int
      add_subsequent_digit:
	mov	rsi,rdi
	lea	rbx,[rsi+sizeof.FloatData]
	call	add_floats
	retn

finish_decimal_conversion:
; out:
;  rdi - FloatData holding the converted value
; preserves: rbx, rcx, rsi, rdi
; note: this function should not be called before all the digits of a value have been processed by convert_decimal_digit
	mov	eax,[converter_position]
	mov	rdi,[value_workspace.memory_start]
	add	rdi,rax
	add	rax,2*sizeof.FloatData
	cmp	rax,[value_position]
	jne	decimal_conversion_finished
	sub	rax,sizeof.FloatData
	mov	[value_position],rax
      decimal_conversion_finished:
	retn

keep_value:
; in:
;  rdx - numeric or string data returned by source parsing or expression evaluating functions
; preserves: rbx, rsi, rdi
; note:
;  this function should be used in conjunction with get_kept_value to retain access to data
;  while calling other parsing or expression evaluating functions
	xor	al,al
	cmp	rdx,[value_workspace.memory_end]
	jae	keep_value_pointer
	mov	rcx,rdx
	sub	rcx,[value_workspace.memory_start]
	jc	keep_value_pointer
	mov	rdx,rcx
	inc	al
    keep_value_pointer:
	mov	[kept_value],rdx
	mov	[kept_value_in_workspace],al
	retn

get_kept_value:
; out:
;  rdx - numeric or string data previously passed to keep_value
; preserves: rax, rbx, rcx, rsi, rdi
	mov	rdx,[kept_value]
	cmp	[kept_value_in_workspace],0
	je	kept_value_ok
	add	rdx,[value_workspace.memory_start]
    kept_value_ok:
	retn

get_constant_value:
; in:
;  rsi = pointer into preprocessed line or the last embedded line
; out:
;  rsi = pointer advanced past the processed part of line
;  al = type of value, zero when expression gave no result
;  when al = 22h:
;   rdx - 32-bit length followed by string data
;  when al = 30h:
;   rdx - 32-bit length followed by numeric data
;  when al = 2Eh:
;   rdx - FloatData
	call	get_expression_value
	jc	return_empty_type
    get_calculated_constant_value:
    ; in:
    ;  rdi - list of ExpressionTerm elements as returned by get_expression_value
    ; out:
    ;  same as get_constant_value
    ; preserves: rsi, rdi
	call	forbid_variable_terms
	call	get_term_value
	mov	eax,[rdi+ExpressionTerm.attributes]
	assert	EXPR_STRING = 22h
	assert	EXPR_NUMBER = 30h
	assert	EXPR_FLOAT = 2Eh
	retn
    return_empty_type:
	xor	al,al
	retn
    forbid_variable_terms:
	mov	rax,rdi
      detect_variable_terms:
	add	rax,sizeof.ExpressionTerm
	cmp	[rax+ExpressionTerm.attributes],0
	je	expression_terms_ok
	cmp	[rax+ExpressionTerm.metadata],0
	je	detect_variable_terms
	lea	rdx,[_misused_variable_term]
	call	register_error
      expression_terms_ok:
	retn

get_numeric_constant_value:
; in:
;  rsi = pointer into preprocessed line or the last embedded line
; out:
;  rsi = pointer advanced past the processed part of line
;  rdx - 32-bit length followed by numeric data, null when expression gave no result
;  rdi - ExpressionTerm, null when expression gave no result
	call	get_expression_value
	jc	empty_numeric_constant
	call	forbid_variable_terms
	call	get_numeric_term_value
	retn
    empty_numeric_constant:
	xor	edx,edx
	xor	edi,edi
	retn

get_expression_value:
; in:
;  rsi = pointer into preprocessed line or the last embedded line
; out:
;  cf set if expression gave no result
;  rsi = pointer advanced past the processed part of line
;  when cf = 0:
;   rdi - list of ExpressionTerm elements, the closing element has attributes set to zero
	mov	rdi,[expression_workspace.memory_start]
	and	[leave_opening_parentheses],0
	call	parse_expression
	push	rsi
	mov	rsi,[expression_workspace.memory_start]
	mov	rdi,[calculation_workspace.memory_start]
	call	calculate_parsed_expression
	call	pop_terms
	pop	rsi
	retn

convert_terms_to_numeric_value:
; in:
;  rdi - list of ExpressionTerm elements as returned by get_expression_value
; out:
;  rsi - value in VALTYPE_NUMERIC format
;  ecx = length of value
; note: the returned value is placed in assembly workspace
	lea	rdx,[assembly_workspace]
    convert_terms_to_numeric_value_in_workspace:
    ; in:
    ;  rdx - Workspace
    ;  rdi - list of ExpressionTerm elements as returned by get_expression_value
    ; out:
    ;  rsi - value in VALTYPE_NUMERIC format (same as [edx+Workspace.memory_start])
    ;  ecx = length of value
    ; preserves: rdx
	mov	rbx,[rdx+Workspace.memory_start]
      copy_numeric_term_values:
	mov	rsi,rdx
	call	get_numeric_term_value
	xchg	rsi,rdx
	xchg	rbx,rdi
	mov	ecx,[rsi]
	add	rcx,12
	call	reserve_workspace
	lodsd
	stosd
	mov	rcx,rax
	call	copy_bytes
      next_numeric_term:
	add	rbx,sizeof.ExpressionTerm
	cmp	[rbx+ExpressionTerm.attributes],0
	je	numeric_term_values_copied
	mov	rax,[rbx+ExpressionTerm.metadata]
	test	rax,rax
	jz	next_numeric_term
	stosq
	xchg	rbx,rdi
	jmp	copy_numeric_term_values
      numeric_term_values_copied:
	xor	eax,eax
	stosq
	mov	rsi,[rdx+Workspace.memory_start]
	mov	rcx,rdi
	sub	rcx,rsi
	retn

update_predicted_shift:
; in:
;  rdx - ValueDefinition that is going to be updated
;  rsi - new value in VALTYPE_NUMERIC fomat
; preserves: rbx, rcx, rdx, rsi
	test	rdx,rdx
	jz	zero_shift
	cmp	[rdx+ValueDefinition.type],VALTYPE_NUMERIC
	jne	zero_shift
	mov	eax,[current_pass]
	dec	rax
	cmp	eax,[rdx+ValueDefinition.pass]
	jne	zero_shift
	call	get_low_dword
	mov	[predicted_shift],eax
	mov	rdi,[rdx+ValueDefinition.value]
	xchg	rsi,rdi
	call	get_low_dword
	sub	[predicted_shift],eax
	test	byte [predicted_shift+3],11000000b
	mov	rsi,rdi
	jnp	zero_shift
	retn
    zero_shift:
	mov	[predicted_shift],0
	retn
    get_low_dword:
	mov	eax,[rsi]
	cmp	eax,1
	jb	low_dword_ready
	je	dword_from_single_byte
	cmp	eax,3
	jb	dword_from_two_bytes
	je	dword_from_three_bytes
	mov	eax,[rsi+4]
      low_dword_ready:
	retn
      dword_from_single_byte:
	movsx	eax,byte [rsi+4]
	retn
      dword_from_two_bytes:
	movsx	eax,word [rsi+4]
	retn
      dword_from_three_bytes:
	mov	eax,[rsi+4-1]
	sar	eax,8
	retn

get_area_value:
; in:
;  rdi - command sequence created by parse_expression
; out:
;  cf set if expression does not yield a valid and accessible VALTYPE_AREA value
;  when cf = 0:
;   rbx - SymbolTree_Leaf
;   rdx - ValueDefinition
; preserves: rsi
	mov	al,[rdi]
	cmp	al,EXPR_SYMBOL
	je	check_for_plain_symbol
	cmp	al,EXPR_SYMBOL_VALUE
	jne	no_plain_area_symbol
	cmp	dword [rdi+4+2*8],0
	jne	no_plain_area_symbol
	mov	rdx,[rdi+4+8]
	test	rdx,rdx
	jz	no_plain_area_symbol
      check_area_symbol:
	cmp	[rdx+ValueDefinition.type],VALTYPE_AREA
	jne	no_plain_area_symbol
	mov	rbx,[rdi+4]
	call	mark_symbol_as_used
	clc
	retn
      check_for_plain_symbol:
	cmp	dword [rdi+4+8],0
	jne	no_plain_area_symbol
	mov	rbx,[rdi+4]
	call	get_available_value
	jnc	check_area_symbol
      no_plain_area_symbol:
	push	rsi
	mov	rsi,rdi
	mov	rdi,[calculation_workspace.memory_start]
	call	calculate_parsed_expression
	jc	invalid_area_expression
	call	pop_terms
	jc	invalid_area_expression
	mov	rax,rdi
	xor	esi,esi
      extract_variable_term:
	add	rax,sizeof.ExpressionTerm
	cmp	[rax+ExpressionTerm.attributes],0
	je	variable_term_extracted
	cmp	[rax+ExpressionTerm.metadata],0
	je	extract_variable_term
	test	rsi,rsi
	jnz	invalid_area_expression
	mov	rsi,rax
	jmp	extract_variable_term
      variable_term_extracted:
	test	rsi,rsi
	jz	invalid_area_expression
	call	get_term_value
	xor	ecx,ecx
	mov	rdi,rcx
	call	fit_value
	jc	invalid_area_expression
	mov	rdi,rsi
	call	get_term_value
	mov	ecx,1
	lea	rdi,[value]
	call	fit_value
	jc	invalid_area_expression
	cmp	byte [value],1
	jne	invalid_area_expression
	mov	rbx,[rsi+ExpressionTerm.metadata]
	mov	rdx,[rbx+SymbolTree_Leaf.definition]
	test	rdx,rdx
	jz	invalid_area_expression
	cmp	[rdx+ValueDefinition.type],VALTYPE_AREA
	jne	invalid_area_expression
	pop	rsi
	clc
	retn
      invalid_area_expression:
	pop	rsi
      invalid_area_symbol:
	stc
	retn

get_component:
; same as get_processed_value
; note: after any expression evaluation functions have been used, only this function should be used to retrieve components of line
	xor	r11d,r11d
	mov	al,[current_component]
	mov	[current_component],r11b
	test	al,al
	jz	get_processed_value
    get_component_data:
	mov	rbx,[component_symbol]
	mov	rdx,[component_value]
	mov	ecx,[component_whitespace]
	clc
	retn

peek_at_component:
; same as get_component, but returned values are also kept in component variables
; note:
;  the retrieved value is still going to be available to expression evaluation functions or to the next call of get_component
;  to consume the value it is enough to set [current_component] to zero
	cmp	[current_component],0
	jne	get_current_component
	call	get_processed_value
	jc	component_ok
	mov	[current_component],al
	mov	[component_symbol],rbx
	mov	[component_value],rdx
	mov	[component_whitespace],ecx
    component_ok:
	retn
    get_current_component:
	mov	al,[current_component]
	jmp	get_component_data

parse_expression:
; in:
;  rsi = pointer into preprocessed line or the last embedded line
;  rdi = pointer to a place in expression workspace where the parsed command sequence should be stored
;  [leave_opening_parentheses] = non-zero when parentheses opened in the beginning of expression that did not get closed should be returned to caller instead of being registered in parsed expression
; out:
;  rsi = pointer advanced past the processed part of line
;  rdi = pointer advanced past the created sequence in expression workspace
;  ecx = number of parentheses opened in the beginning of expression that did not get closed (zero when [leave_opening_parentheses] was zero)
	mov	[expression_end],rdi
	sub	rdi,[expression_workspace.memory_start]
	mov	[expression_position],edi
	mov	rax,[operator_stack_base]
	mov	[operator_stack],rax
	mov	[operator_stack_position],rax
	mov	[operation_argument_expected],1
    get_expression_element:
	mov	rdi,[expression_end]
	lea	rdx,[expression_workspace]
	mov	rcx,[operator_stack_position]
	sub	rcx,[operator_stack_base]
	add	rcx,24
	call	reserve_workspace
	mov	[expression_end],rdi
	call	peek_at_component
	mov	rdi,[expression_end]
	jc	expression_line_end
	cmp	al,'('
	je	open_subexpression
	cmp	al,')'
	je	close_subexpression
	cmp	al,30h
	je	store_expression_number
	cmp	al,22h
	je	store_expression_string
	cmp	al,2Eh
	je	store_expression_float
	cmp	al,1Ah
	je	expression_symbol
	movzx	eax,al
	shl	eax,3
	add	rax,[operator_table]
	mov	rdx,[rax]
	test	rdx,rdx
	jz	terminate_expression
	xor	ebx,ebx
	mov	rcx,rdx
	jmp	identify_operator
    expression_symbol:
	test	rdx,rdx
	jz	store_expression_symbol
	mov	rcx,rdx
    identify_operator:
	cmp	[rcx+ValueDefinition.type],VALTYPE_NATIVE_COMMAND
	jne	inspect_expression_symbol
	test	[rcx+ValueDefinition.attribute],OPERATOR_UNARY
	setnz	al
	xor	al,[operation_argument_expected]
	jz	store_expression_operator
	mov	rcx,[rcx+ValueDefinition.previous]
	test	rcx,rcx
	jnz	identify_operator
    inspect_expression_symbol:
	cmp	[rdx+ValueDefinition.type],VALTYPE_NATIVE_COMPARATOR
	je	terminate_expression
    store_expression_symbol:
	cmp	[operation_argument_expected],0
	je	terminate_expression
	mov	eax,EXPR_SYMBOL_VALUE
	stosd
	mov	rax,rbx
	stosq
	mov	rax,rdx
	stosq
    expression_symbol_stored:
	mov	[expression_end],rdi
	and	[operation_argument_expected],0
	and	[current_component],0
	jmp	get_expression_element
    store_expression_number:
	cmp	[operation_argument_expected],0
	je	terminate_expression
	mov	eax,EXPR_NUMBER
    value_pointer_in_expression:
	cmp	rdx,[value_workspace.memory_end]
	jae	value_pointer_in_expression_ok
	mov	rbx,rdx
	sub	rbx,[value_workspace.memory_start]
	jc	value_pointer_in_expression_ok
	mov	rdx,rbx
	or	eax,EXPRF_VALUE_IN_WORKSPACE
    value_pointer_in_expression_ok:
	stosd
	mov	rax,rdx
	stosq
	jmp	expression_symbol_stored
    store_expression_string:
	cmp	[operation_argument_expected],0
	je	terminate_expression
	mov	eax,EXPR_STRING
	jmp	value_pointer_in_expression
    store_expression_float:
	cmp	[operation_argument_expected],0
	je	terminate_expression
	mov	eax,EXPR_FLOAT
	jmp	value_pointer_in_expression
    store_expression_operator:
	mov	rdx,[rcx+ValueDefinition.value]
	mov	cl,[rcx+ValueDefinition.attribute]
	mov	ch,cl
	and	cl,OPERATOR_PRECEDENCE_MASK
	mov	rbx,[operator_stack_position]
	cmp	[operation_argument_expected],0
	jne	push_operator
    establish_operator_precedence:
	cmp	rbx,[operator_stack]
	je	push_operator
	cmp	cl,[rbx-12]
	ja	push_operator
	jb	store_pending_operator
	test	ch,OPERATOR_RIGHT_ASSOCIATIVE
	jnz	push_operator
    store_pending_operator:
	sub	rbx,12
	xor	eax,eax
	test	byte [rbx+1],OPERATOR_UNARY
	setnz	al
	shl	eax,bsf EXPRF_OPERATOR_UNARY
	mov	al,EXPR_OPERATOR
	stosd
	mov	rax,[rbx+4]
	stosq
	jmp	establish_operator_precedence
    push_operator:
	call	reserve_operator_stack
	mov	[rbx],ecx
	mov	[rbx+4],rdx
	add	rbx,12
	mov	[operator_stack_position],rbx
	mov	[expression_end],rdi
	or	[operation_argument_expected],1
	and	[current_component],0
	jmp	get_expression_element
    open_subexpression:
	cmp	[operation_argument_expected],0
	je	terminate_expression
	mov	rbx,[operator_stack_position]
	call	reserve_operator_stack
	mov	rax,[operator_stack]
	sub	rax,[operator_stack_base]
	mov	[rbx],eax
	add	rbx,4
	mov	[operator_stack],rbx
	mov	[operator_stack_position],rbx
	and	[current_component],0
	jmp	get_expression_element
    close_subexpression:
	mov	rax,[operator_stack]
	cmp	rax,[operator_stack_base]
	je	terminate_expression
	cmp	[operation_argument_expected],0
	je	subexpression_closed
	mov	eax,EXPR_MISSING_ARGUMENT
	stosd
    subexpression_closed:
	call	store_remaining_operators
	mov	[expression_end],rdi
	sub	rbx,4
	mov	eax,[rbx]
	add	rax,[operator_stack_base]
	mov	[operator_stack],rax
	mov	[operator_stack_position],rbx
	and	[current_component],0
	jmp	get_expression_element
    expression_line_end:
	and	[current_component],0
    terminate_expression:
	cmp	[operation_argument_expected],0
	je	close_expression
	mov	rax,[operator_stack_position]
	cmp	rax,[operator_stack]
	jne	expression_terminated_prematurely
	mov	rax,rdi
	sub	rax,[expression_workspace.memory_start]
	cmp	eax,[expression_position]
	je	close_expression
    expression_terminated_prematurely:
	mov	eax,EXPR_MISSING_ARGUMENT
	stosd
    close_expression:
	call	store_remaining_operators
	xor	ecx,ecx
	cmp	rbx,[operator_stack_base]
	jne	forcibly_close_subexpressions
    expression_parsed:
	xor	eax,eax
	stosd
	retn
    forcibly_close_subexpressions:
	sub	rbx,4
	mov	eax,[rbx]
	add	rax,[operator_stack_base]
	mov	[operator_stack],rax
	cmp	[leave_opening_parentheses],0
	je	internal_parenthesis
	cmp	rax,rbx
	je	external_parenthesis
    internal_parenthesis:
	mov	eax,EXPR_MISSING_PARENTHESIS
	inc	rcx
	rep	stosd
	mov	[operator_stack_position],rbx
	call	store_remaining_operators
	cmp	rbx,[operator_stack_base]
	jne	forcibly_close_subexpressions
	jmp	expression_parsed
    external_parenthesis:
	inc	rcx
	cmp	rbx,[operator_stack_base]
	jne	forcibly_close_subexpressions
	jmp	expression_parsed
    reserve_operator_stack:
	mov	rax,[operator_stack_end]
	sub	rax,12
	cmp	rbx,rax
	jbe	operator_stack_ready
	push	rdx
	mov	rax,[operator_stack_base]
	sub	rbx,rax
	sub	[operator_stack],rax
	mov	rcx,[operator_stack_end]
	sub	rcx,rax
	add	rcx,12
	call	grow_stack
	add	rbx,rax
	add	[operator_stack],rax
	mov	[operator_stack_base],rax
	add	rax,rcx
	mov	[operator_stack_end],rax
	pop	rdx
    operator_stack_ready:
	retn
    store_remaining_operators:
	mov	rbx,[operator_stack_position]
    store_operator:
	cmp	rbx,[operator_stack]
	je	remaining_operators_stored
	sub	rbx,12
	xor	eax,eax
	test	byte [rbx+1],OPERATOR_UNARY
	setnz	al
	shl	eax,bsf EXPRF_OPERATOR_UNARY
	mov	al,EXPR_OPERATOR
	stosd
	mov	rax,[rbx+4]
	stosq
	jmp	store_operator
    remaining_operators_stored:
	retn

calculate_parsed_expression:
; in:
;  rsi - command sequence created by parse_expression
;  rdi - top of the stack in the calculation workspace
; out:
;  cf set if expression had structural errors
;  rsi = pointer moved past the processed sequence
;  rdi - top of the updated stack
;  when cf = 0:
;   eax = non-zero if result is considered not yet known for resolving purposes
	mov	[expression_end],rsi
	mov	rax,rdi
	sub	rax,[calculation_workspace.memory_start]
	mov	[calculation_position],rax
	cmp	dword [rsi],0
	je	invalid_expression
    calculation_loop:
	mov	rsi,[expression_end]
	lodsd
	cmp	al,EXPR_OPERATOR
	je	execute_operator
	cmp	al,EXPR_NUMBER
	je	push_literal
	cmp	al,EXPR_STRING
	je	push_literal
	cmp	al,EXPR_FLOAT
	je	push_literal
	cmp	al,EXPR_SYMBOL_VALUE
	je	push_symbol_value
	cmp	al,EXPR_SYMBOL
	je	push_symbol_current_value
	cmp	al,EXPR_POLYNOMIAL
	je	push_polynomial_literal
	test	rax,rax
	jnz	structural_error
       ; clc
	retn
    execute_operator:
	lodsq
	mov	[expression_end],rsi
	jmp	rax
    push_literal:
	mov	rbx,rax
	lea	rdx,[calculation_workspace]
	mov	ecx,2*sizeof.ExpressionTerm
	call	reserve_workspace
	lodsq
	test	ebx,EXPRF_CALM_LITERAL
	jnz	calm_literal_value
	test	ebx,EXPRF_VALUE_IN_WORKSPACE
	jnz	valid_literal_value
	test	rax,rax
	jnz	valid_literal_value
	jmp	invalid_number_in_expression
    calm_literal_value:
	add	rax,[calm_literals]
    valid_literal_value:
	mov	[rdi+ExpressionTerm.attributes],ebx
	mov	[rdi+ExpressionTerm.value],rax
	xor	eax,eax
	mov	[rdi+ExpressionTerm.metadata],rax
	mov	[rdi+sizeof.ExpressionTerm+ExpressionTerm.attributes],eax
	add	rdi,2*sizeof.ExpressionTerm
	mov	[expression_end],rsi
	jmp	calculation_loop
    push_polynomial_literal:
    ; occurring only in reduced CALM expressions
	mov	rbx,rax
	lodsq
	mov	[expression_end],rsi
	test	ebx,EXPRF_CALM_LITERAL
	jz	polynomial_value_ready
	add	rax,[calm_literals]
      polynomial_value_ready:
	xor	esi,esi
	mov	rbx,rax
	jmp	push_polynomial
    push_symbol_current_value:
    ; occurring only in CALM expressions, entire expression workspace should be free to use
	lodsq
	test	rax,rax
	jz	invalid_identifier_in_expression
	mov	rbx,rax
	mov	[expression_end],rsi
	call	use_available_value
	jc	undefined_symbol_in_expression
	mov	al,[rdx+ValueDefinition.type]
	cmp	al,VALTYPE_SYMBOLIC
	jne	identify_value_to_push
	push	rsi rdi
	call	clear_line_embeddings
	xor	esi,esi
	xor	ecx,ecx
	call	embed_symbolic_value
	mov	rdi,[expression_workspace.memory_start]
	and	[leave_opening_parentheses],0
	call	parse_expression
	pop	rdi
	call	get_component
	jnc	invalid_subexpression
	mov	rsi,[expression_workspace.memory_start]
	push	[calculation_position]
	call	calculate_parsed_expression
	pop	[calculation_position]
	jc	invalid_subexpression
	pop	[expression_end]
	test	rax,rax
	jnz	unknown_result
	jmp	calculation_loop
    invalid_subexpression:
	pop	[expression_end]
	lea	rdx,[_invalid_expression]
	call	register_error
	jmp	unknown_result
    push_symbol_value:
	lodsq
	test	rax,rax
	jz	invalid_identifier_in_expression
	mov	rbx,rax
	lodsq
	mov	rdx,rax
	call	mark_symbol_as_used
	mov	[expression_end],rsi
	test	rdx,rdx
	jz	undefined_symbol_in_expression
	mov	al,[rdx+ValueDefinition.type]
    identify_value_to_push:
	cmp	al,VALTYPE_NUMERIC
	je	push_numeric_symbol
	cmp	al,VALTYPE_ELEMENT
	je	push_element
	cmp	al,VALTYPE_AREA
	je	push_area
	cmp	al,VALTYPE_STRING
	je	push_string
	cmp	al,VALTYPE_FLOAT
	je	push_float
	cmp	al,VALTYPE_PLAIN
	je	push_plain_symbol
	cmp	al,VALTYPE_NATIVE_FUNCTION
	jne	invalid_symbol_in_expression
	jmp	[rdx+ValueDefinition.value]
    push_numeric_symbol:
	xor	esi,esi
	test	[rdx+ValueDefinition.flags],VAL_SHIFTABLE
	jz	predicted_shift_ok
	mov	eax,[rdx+ValueDefinition.pass]
	cmp	eax,[current_pass]
	je	predicted_shift_ok
	mov	esi,[predicted_shift]
      predicted_shift_ok:
	mov	rbx,[rdx+ValueDefinition.value]
	mov	rax,rbx
	mov	r10d,[rdx+ValueDefinition.value_length]
	add	rax,r10
      push_polynomial:
	push	rax rdi
	lea	rdx,[calculation_workspace]
	mov	ecx,2*sizeof.ExpressionTerm
	call	reserve_workspace
	mov	[rdi+ExpressionTerm.attributes],EXPR_NUMBER
	mov	[rdi+ExpressionTerm.value],rbx
	test	rsi,rsi
	jz	push_numeric_terms
	or	[next_pass_needed],1
	lea	rcx,[temporary_value]
	mov	dword [rcx],4
	mov	dword [rcx+4],esi
	lea	rsi,[rdi+sizeof.ExpressionTerm]
	mov	[rsi+ExpressionTerm.attributes],EXPR_NUMBER
	mov	[rsi+ExpressionTerm.value],rcx
	push	rbx
	call	add_term_values
	pop	rbx
      push_numeric_terms:
	add	rdi,sizeof.ExpressionTerm
	lea	rdx,[calculation_workspace]
	mov	ecx,sizeof.ExpressionTerm
	call	reserve_workspace
	mov	eax,[rbx]
	lea	rbx,[rbx+4+rax]
	mov	rax,[rbx]
	test	rax,rax
	jz	numeric_terms_pushed
	mov	rax,[rbx]
	mov	[rdi+ExpressionTerm.metadata],rax
	add	rbx,8
	mov	[rdi+ExpressionTerm.attributes],EXPR_NUMBER
	mov	[rdi+ExpressionTerm.value],rbx
	jmp	push_numeric_terms
      numeric_terms_pushed:
	pop	rdx rcx
	sub	rcx,12
	cmp	rbx,rcx
	jbe	symbol_metadata_ok
	xor	ebx,ebx
      symbol_metadata_ok:
	mov	[rdx+ExpressionTerm.metadata],rbx
	xor	eax,eax
	mov	[rdi+ExpressionTerm.attributes],eax
	add	rdi,sizeof.ExpressionTerm
	jmp	calculation_loop
    push_plain_symbol:
	mov	rbx,[rdx+ValueDefinition.value]
    push_plain_value:
	lea	rdx,[calculation_workspace]
	mov	ecx,2*sizeof.ExpressionTerm
	call	reserve_workspace
	mov	rsi,rdi
	lea	rdx,[value_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	add	rdi,[value_position]
	mov	ecx,4+4
	call	reserve_workspace
	xor	eax,eax
	test	rbx,rbx
	jz	number_length_ok
	bsr	eax,ebx
	inc	al
	shr	al,3
	inc	al
      number_length_ok:
	stosd
	mov	[rdi],ebx
	add	rax,rdi
	sub	rax,[value_workspace.memory_start]
	mov	r11,[value_position]
	mov	[value_position],rax
	mov	rax,r11
	mov	rdi,rsi
	mov	[rdi+ExpressionTerm.attributes],EXPR_NUMBER + EXPRF_VALUE_IN_WORKSPACE
	mov	[rdi+ExpressionTerm.value],rax
	xor	eax,eax
	mov	[rdi+ExpressionTerm.metadata],rax
	mov	[rdi+sizeof.ExpressionTerm+ExpressionTerm.attributes],eax
	add	rdi,2*sizeof.ExpressionTerm
	jmp	calculation_loop
    push_string:
	mov	al,EXPR_STRING
    push_value:
	mov	[term_type],al
	mov	rbx,[rdx+ValueDefinition.value]
	lea	rdx,[calculation_workspace]
	mov	ecx,2*sizeof.ExpressionTerm
	call	reserve_workspace
	mov	[rdi+ExpressionTerm.value],rbx
	xor	eax,eax
	mov	[rdi+ExpressionTerm.metadata],rax
	mov	[rdi+sizeof.ExpressionTerm+ExpressionTerm.attributes],eax
	mov	al,[term_type]
	mov	[rdi+ExpressionTerm.attributes],eax
	add	rdi,2*sizeof.ExpressionTerm
	jmp	calculation_loop
    push_float:
	mov	al,EXPR_FLOAT
	jmp	push_value
    push_area:
	mov	rsi,rdx
	jmp	push_variable_term
    push_element:
	xor	esi,esi
    push_variable_term:
	lea	rdx,[calculation_workspace]
	mov	ecx,3*sizeof.ExpressionTerm
	call	reserve_workspace
	mov	eax,EXPR_NUMBER
	mov	[rdi+ExpressionTerm.attributes],eax
	mov	[rdi+ExpressionTerm.metadata],rsi
	mov	[rdi+sizeof.ExpressionTerm+ExpressionTerm.attributes],eax
	lea	r10,[zero_value]
	mov	[rdi+ExpressionTerm.value],r10
	lea	r10,[singular_value]
	mov	[rdi+sizeof.ExpressionTerm+ExpressionTerm.value],r10
	mov	[rdi+sizeof.ExpressionTerm+ExpressionTerm.metadata],rbx
	and	[rdi+2*sizeof.ExpressionTerm+ExpressionTerm.attributes],0
	add	rdi,3*sizeof.ExpressionTerm
	jmp	calculation_loop
    base_address_value:
	mov	rdx,[current_area]
    area_address_value:
	; The base address is stored in front of the data of the area, and
	; output that uses this value may move the block. Keep a copy.
	mov	rbx,[rdx+ValueDefinition.value]
	add	rbx,sizeof.AreaHeader
	lea	rdx,[calculation_workspace]
	mov	ecx,sizeof.ExpressionTerm
	call	reserve_workspace
	mov	rsi,rdi
	lea	rdx,[value_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	add	rdi,[value_position]
	mov	ecx,[rbx]
	add	rcx,4
	call	reserve_workspace
	mov	rax,[value_position]
	mov	[rsi+ExpressionTerm.attributes],EXPR_NUMBER + EXPRF_VALUE_IN_WORKSPACE
	mov	[rsi+ExpressionTerm.value],rax
	and	[rsi+ExpressionTerm.metadata],0
	mov	ecx,[rbx]
	add	rcx,4
	add	[value_position],rcx
	mov	rax,rsi
	mov	rsi,rbx
	rep	movsb
	mov	rdi,rax
	jmp	push_variable_terms
    push_numeric_value:
	lea	rdx,[calculation_workspace]
	mov	ecx,sizeof.ExpressionTerm
	call	reserve_workspace
	mov	[rdi+ExpressionTerm.attributes],EXPR_NUMBER
	mov	[rdi+ExpressionTerm.value],rbx
	and	[rdi+ExpressionTerm.metadata],0
	jmp	push_variable_terms
    truncated_address_value:
	xor	esi,esi
	jmp	push_current_address
    current_address_value:
	or	esi,-1
      push_current_address:
	lea	rdx,[calculation_workspace]
	mov	ecx,2*sizeof.ExpressionTerm
	call	reserve_workspace
	mov	rax,[current_area]
	mov	rbx,[rax+ValueDefinition.value]
	mov	ecx,[rax+ValueDefinition.value_length]
	mov	r10d,[rbx+AreaHeader.base_address_length]
	sub	rcx,r10
	sub	rcx,sizeof.AreaHeader
	and	esi,[rbx+AreaHeader.uninitialized_length]
	add	rcx,rsi
	add	rbx,sizeof.AreaHeader
	lea	rsi,[temporary_value]
	; The offset is unsigned. Four bytes would turn negative at 2 GiB.
	mov	dword [rsi],8
	mov	[rsi+4],rcx
	mov	[rdi+ExpressionTerm.attributes],EXPR_NUMBER
	mov	[rdi+ExpressionTerm.value],rsi
	and	[rdi+ExpressionTerm.metadata],0
	lea	rsi,[rdi+sizeof.ExpressionTerm]
	mov	[rsi+ExpressionTerm.attributes],EXPR_NUMBER
	mov	[rsi+ExpressionTerm.value],rbx
	call	add_term_values
	mov	rbx,[rsi+ExpressionTerm.value]
      push_variable_terms:
	mov	eax,[rbx]
	lea	rbx,[rbx+4+rax]
      convert_variable_term:
	add	rdi,sizeof.ExpressionTerm
	lea	rdx,[calculation_workspace]
	mov	ecx,sizeof.ExpressionTerm
	call	reserve_workspace
	mov	rax,[rbx]
	test	rax,rax
	jz	variable_terms_converted
	mov	[rdi+ExpressionTerm.metadata],rax
	add	rbx,8
	mov	[rdi+ExpressionTerm.attributes],EXPR_NUMBER
	mov	[rdi+ExpressionTerm.value],rbx
	mov	eax,[rbx]
	lea	rbx,[rbx+4+rax]
	jmp	convert_variable_term
      variable_terms_converted:
	mov	[rdi+ExpressionTerm.attributes],eax
	add	rdi,sizeof.ExpressionTerm
	jmp	calculation_loop
    truncated_position_value:
	call	prepare_to_push_computed_value
	call	get_output_length
	jmp	push_output_position
      prepare_to_push_computed_value:
	lea	rdx,[calculation_workspace]
	mov	ecx,2*sizeof.ExpressionTerm
	call	reserve_workspace
	mov	rsi,rdi
	lea	rdx,[value_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	add	rdi,[value_position]
	mov	ecx,4+8
	call	reserve_workspace
	retn
    current_position_value:
	call	prepare_to_push_computed_value
	call	get_output_position
      push_output_position:
	mov	rdi,[value_workspace.memory_start]
	add	rdi,[value_position]
      push_computed_value:
	mov	rcx,rax
	or	ecx,edx
	jz	computed_value_length_ok
	bsr	ecx,edx
	jnz	long_computed_value
	bsr	ecx,eax
	inc	cl
	shr	cl,3
	inc	cl
	jmp	computed_value_length_ok
      long_computed_value:
	inc	cl
	shr	cl,3
	add	cl,1+4
      computed_value_length_ok:
	mov	[rdi],ecx
	add	rdi,4
	stosd
	mov	rax,rdx
	stosd
	lea	rcx,[rdi+rcx-8]
	sub	rcx,[value_workspace.memory_start]
	mov	r11,[value_position]
	mov	[value_position],rcx
	mov	rcx,r11
	mov	rdi,rsi
	mov	[rdi+ExpressionTerm.attributes],EXPR_NUMBER + EXPRF_VALUE_IN_WORKSPACE
	mov	[rdi+ExpressionTerm.value],rcx
	xor	eax,eax
	mov	[rdi+ExpressionTerm.metadata],rax
	mov	[rdi+sizeof.ExpressionTerm+ExpressionTerm.attributes],eax
	add	rdi,2*sizeof.ExpressionTerm
	jmp	calculation_loop
    current_time_value:
	call	prepare_to_push_computed_value
	call	get_timestamp
	jmp	push_computed_value
    current_line_number_value:
	call	prepare_to_push_computed_value
	call	get_file_source_entry
	mov	eax,[rbx+SourceEntry.line_number]
	xor	edx,edx
	jmp	push_computed_value
    current_file_name_value:
	lea	rdx,[calculation_workspace]
	mov	ecx,2*sizeof.ExpressionTerm
	call	reserve_workspace
	push	rdi
	call	get_file_source_entry
	jmp	push_file_name_value
    main_file_name_value:
	lea	rdx,[calculation_workspace]
	mov	ecx,2*sizeof.ExpressionTerm
	call	reserve_workspace
	push	rdi
	mov	rbx,[source_context]
	lea	rbx,[rbx+sizeof.SourceContext]
      push_file_name_value:
	mov	rsi,[rbx+SourceEntry.name]
	xor	ecx,ecx
	cmp	[rbx+SourceEntry.type],SOURCE_FILE
	jne	file_name_length_ok
	mov	ecx,[rbx+SourceEntry.name_length]
	test	rcx,rcx
	jnz	file_name_length_ok
	mov	rdi,rsi
	xor	al,al
	dec	rcx
	repne	scasb
	add	rcx,2
	neg	ecx
      file_name_length_ok:
	mov	rbx,rcx
	add	rcx,4
	lea	rdx,[value_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	add	rdi,[value_position]
	call	reserve_workspace
	mov	rax,rbx
	stosd
	mov	rcx,rbx
	rep	movsb
	mov	rax,rdi
	sub	rax,[value_workspace.memory_start]
	mov	r11,[value_position]
	mov	[value_position],rax
	mov	rax,r11
	pop	rdi
	mov	[rdi+ExpressionTerm.attributes],EXPR_STRING + EXPRF_VALUE_IN_WORKSPACE
	mov	[rdi+ExpressionTerm.value],rax
	xor	eax,eax
	mov	[rdi+ExpressionTerm.metadata],rax
	mov	[rdi+sizeof.ExpressionTerm+ExpressionTerm.attributes],eax
	add	rdi,2*sizeof.ExpressionTerm
	jmp	calculation_loop
    structural_error:
	cmp	eax,EXPR_MISSING_PARENTHESIS
	je	expression_missing_parenthesis
    invalid_expression:
	lea	rdx,[_invalid_expression]
	call	register_error
	stc
	retn
    expression_missing_parenthesis:
	lea	rdx,[_missing_closing_parenthesis]
	call	register_error
	stc
	retn
    undefined_symbol_in_expression:
	cmp	[next_pass_needed],0
	jne	unknown_result
	lea	rdx,[_undefined_symbol]
	jmp	error_causing_unknown_result
    invalid_identifier_in_expression:
	lea	rdx,[_invalid_identifier]
	jmp	error_causing_unknown_result
    invalid_number_in_expression:
	lea	rdx,[_invalid_number]
	jmp	error_causing_unknown_result
    invalid_symbol_in_expression:
	lea	rdx,[_invalid_symbol_value]
    error_causing_unknown_result:
	call	register_error
    unknown_result:
	mov	rax,rdi
	mov	rdi,[calculation_position]
	add	rdi,[calculation_workspace.memory_start]
	cmp	rdi,rax
	jb	unknown_result_terms_ready
	mov	rdi,rax
	lea	rdx,[calculation_workspace]
	mov	ecx,2*sizeof.ExpressionTerm
	call	reserve_workspace
	xor	eax,eax
	mov	[rdi+ExpressionTerm.metadata],rax
	mov	[rdi+sizeof.ExpressionTerm+ExpressionTerm.attributes],eax
      unknown_result_terms_ready:
	mov	[rdi+ExpressionTerm.attributes],EXPR_NUMBER
	lea	r10,[zero_value]
	mov	[rdi+ExpressionTerm.value],r10
	add	rdi,2*sizeof.ExpressionTerm
	mov	rsi,[expression_end]
    skip_expression:
	lodsd
	cmp	al,EXPR_OPERATOR
	je	skip_pointer
	cmp	al,EXPR_NUMBER
	je	skip_pointer
	cmp	al,EXPR_STRING
	je	skip_pointer
	cmp	al,EXPR_FLOAT
	je	skip_pointer
	cmp	al,EXPR_SYMBOL
	je	skip_pointer
	cmp	al,EXPR_SYMBOL_VALUE
	je	skip_two_pointers
	cmp	al,EXPR_POLYNOMIAL
	je	skip_pointer
	test	rax,rax
	jnz	invalid_expression
	inc	rax
       ; clc
	retn
    skip_two_pointers:
	add	rsi,8
    skip_pointer:
	add	rsi,8
	jmp	skip_expression

pop_terms:
; in:
;  rdi = top of the stack
; out:
;  rdi = new top of the stack, at the same time a pointer to the first term of retrieved linear polynomial
;  cf set when there were no more entries on the stack
; preserves: rax, rbx, rcx, rdx, rsi
	cmp	rdi,[calculation_workspace.memory_start]
	je	nothing_to_pop
	sub	rdi,sizeof.ExpressionTerm
      find_first_term:
	cmp	rdi,[calculation_workspace.memory_start]
	je	first_term_found
	cmp	[rdi-sizeof.ExpressionTerm+ExpressionTerm.attributes],0
	je	first_term_found
	sub	rdi,sizeof.ExpressionTerm
	jmp	find_first_term
      first_term_found:
	clc
	retn
      nothing_to_pop:
	and	[rdi+ExpressionTerm.metadata],0
	and	[rdi+sizeof.ExpressionTerm+ExpressionTerm.attributes],0
	mov	[rdi+ExpressionTerm.attributes],EXPR_NUMBER
	lea	r10,[zero_value]
	mov	[rdi+ExpressionTerm.value],r10
	stc
	retn

calculate_to_number:
	call	pop_terms
	cmp	byte [rdi+ExpressionTerm.attributes],EXPR_FLOAT
	je	single_term_result
    make_terms_numeric:
	mov	eax,[rdi+ExpressionTerm.attributes]
	test	rax,rax
	jz	all_terms_numeric
	call	get_numeric_term_value
	add	rdi,sizeof.ExpressionTerm
	jmp	make_terms_numeric
    all_terms_numeric:
	add	rdi,sizeof.ExpressionTerm
	jmp	calculation_loop

calculate_to_string:
	call	pop_terms
	call	get_string_term_value
	jmp	single_term_result

calculate_to_float:
	call	pop_terms
	call	get_float_term_value
	jmp	single_term_result

extract_integer_part:
	call	pop_terms
	call	truncate_term_value
	jmp	single_term_result

calculate_neg:
	call	pop_terms
	cmp	byte [rdi+ExpressionTerm.attributes],EXPR_FLOAT
	je	negate_float_term
	call	negate_term_value
	add	rdi,sizeof.ExpressionTerm
    negate_element_terms:
	cmp	[rdi+ExpressionTerm.attributes],0
	je	all_terms_negated
	cmp	[rdi+ExpressionTerm.metadata],0
	je	negate_next_term
	call	negate_term_value
    negate_next_term:
	add	rdi,sizeof.ExpressionTerm
	jmp	negate_element_terms
    all_terms_negated:
	add	rdi,sizeof.ExpressionTerm
	jmp	calculation_loop
    negate_float_term:
	call	prepare_altered_float_term
	xor	[rbx+FloatData.attributes],FLOAT_NEGATIVE
    single_term_result:
	add	rdi,sizeof.ExpressionTerm
	mov	rax,rdi
	call	check_for_excess_terms
	jnc	single_term_result_ok
	lea	rdx,[_misused_variable_term]
	call	register_error
      single_term_result_ok:
	and	[rdi+ExpressionTerm.attributes],0
	add	rdi,sizeof.ExpressionTerm
	jmp	calculation_loop
    check_for_excess_terms:
	cmp	[rax+ExpressionTerm.attributes],0
	je	no_excess_terms
	cmp	[rax+ExpressionTerm.metadata],0
	jne	excess_terms
	add	rax,sizeof.ExpressionTerm
	jne	check_for_excess_terms
      no_excess_terms:
	clc
	retn
      excess_terms:
	stc
	retn
    prepare_altered_float_term:
	mov	rbx,rdi
	lea	rdx,[value_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	add	rdi,[value_position]
	mov	ecx,sizeof.FloatData
	call	reserve_workspace
	xchg	rdi,rbx
	call	get_term_value
	xchg	rdi,rbx
	mov	rsi,rdx
	assert	sizeof.FloatData and 11b = 0
	mov	ecx,sizeof.FloatData shr 2
	rep	movsd
	mov	rax,rdi
	sub	rax,[value_workspace.memory_start]
	mov	r11,[value_position]
	mov	[value_position],rax
	mov	rax,r11
	sub	rdi,sizeof.FloatData
	xchg	rdi,rbx
	mov	[rdi+ExpressionTerm.value],rax
	or	[rdi+ExpressionTerm.attributes],EXPRF_VALUE_IN_WORKSPACE
	retn

calculate_add:
	call	pop_terms
	mov	rsi,rdi
	call	pop_terms
	cmp	byte [rsi+ExpressionTerm.attributes],EXPR_FLOAT
	je	add_float_terms
	cmp	byte [rdi+ExpressionTerm.attributes],EXPR_FLOAT
	je	add_float_terms
	cmp	[rdi+ExpressionTerm.metadata],0
	jne	add_constant_terms
	mov	rax,[rsi+ExpressionTerm.metadata]
	mov	[rdi+ExpressionTerm.metadata],rax
    add_constant_terms:
	call	add_term_values
	add	rsi,sizeof.ExpressionTerm
    add_variable_terms:
	cmp	[rsi+ExpressionTerm.attributes],0
	je	all_terms_added
	mov	rax,[rsi+ExpressionTerm.metadata]
	test	rax,rax
	jz	add_next_term
	push	rdi
    find_element_to_add_to:
	add	rdi,sizeof.ExpressionTerm
	cmp	[rdi+ExpressionTerm.attributes],0
	je	attach_new_element
	cmp	rax,[rdi+ExpressionTerm.metadata]
	jne	find_element_to_add_to
	push	rsi
	call	add_term_values
	jnz	variable_term_added
	and	[rdi+ExpressionTerm.metadata],0
    variable_term_added:
	pop	rsi rdi
    add_next_term:
	add	rsi,sizeof.ExpressionTerm
	jmp	add_variable_terms
    attach_new_element:
	assert	sizeof.ExpressionTerm and 11b = 0
	mov	ecx,sizeof.ExpressionTerm shr 2
	rep	movsd
	and	[rdi+ExpressionTerm.attributes],0
	pop	rdi
	jmp	add_variable_terms
    all_terms_added:
	add	rdi,sizeof.ExpressionTerm
	cmp	[rdi+ExpressionTerm.attributes],0
	jne	all_terms_added
	add	rdi,sizeof.ExpressionTerm
	jmp	calculation_loop
    add_float_terms:
	lea	rax,[add_floats]
    operation_on_float_terms:
	push	rsi rdi rax
	mov	rbx,rdi
	lea	rdx,[value_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	add	rdi,[value_position]
	mov	ecx,sizeof.FloatData
	call	reserve_workspace
	lea	rcx,[rdi+sizeof.FloatData]
	sub	rcx,[rdx+Workspace.memory_start]
	mov	[value_position],rcx
	xchg	rdi,rbx
	call	get_float_term_value
	xchg	rdi,rsi
	call	get_float_term_value
	mov	rdi,rsi
	mov	rsi,rdx
	call	get_term_value
	mov	rdi,rbx
	mov	rbx,rdx
	pop	rax
	call	rax
	mov	rbx,rdi
	sub	rbx,[value_workspace.memory_start]
	test	[rdi+FloatData.attributes],FLOAT_INFINITE or FLOAT_INDETERMINATE or FLOAT_UNDERFLOW
	jz	operation_on_float_terms_ok
	lea	rdx,[_indeterminate_result]
	call	register_error
	xor	eax,eax
	mov	[rdi+FloatData.attributes],eax
	add	rdi,FloatData.mantissa
	mov	ecx,MANTISSA_SEGMENTS
	rep	stosd
      operation_on_float_terms_ok:
	pop	rdi rsi
	mov	[rdi+ExpressionTerm.value],rbx
	mov	[rdi+ExpressionTerm.attributes],EXPR_FLOAT + EXPRF_VALUE_IN_WORKSPACE
	and	[rdi+ExpressionTerm.metadata],0
    finish_calculation_on_single_terms:
	add	rdi,sizeof.ExpressionTerm
	mov	rax,rdi
	call	check_for_excess_terms
	jc	single_terms_violation
	lea	rax,[rsi+sizeof.ExpressionTerm]
	call	check_for_excess_terms
	jnc	single_terms_ok
      single_terms_violation:
	lea	rdx,[_misused_variable_term]
	call	register_error
      single_terms_ok:
	and	[rdi+ExpressionTerm.attributes],0
	add	rdi,sizeof.ExpressionTerm
	jmp	calculation_loop

calculate_sub:
	call	pop_terms
	mov	rsi,rdi
	call	pop_terms
	cmp	byte [rsi+ExpressionTerm.attributes],EXPR_FLOAT
	je	subtract_float_terms
	cmp	byte [rdi+ExpressionTerm.attributes],EXPR_FLOAT
	je	subtract_float_terms
	cmp	[rdi+ExpressionTerm.metadata],0
	jne	subtract_constant_terms
	mov	rax,[rsi+ExpressionTerm.metadata]
	mov	[rdi+ExpressionTerm.metadata],rax
    subtract_constant_terms:
	call	subtract_term_values
	add	rsi,sizeof.ExpressionTerm
    subtract_variable_terms:
	cmp	[rsi+ExpressionTerm.attributes],0
	je	all_terms_subtracted
	mov	rax,[rsi+ExpressionTerm.metadata]
	test	rax,rax
	jz	subtract_next_term
	push	rdi
    find_element_to_subtract_from:
	add	rdi,sizeof.ExpressionTerm
	cmp	[rdi+ExpressionTerm.attributes],0
	je	attach_negated_element
	cmp	rax,[rdi+ExpressionTerm.metadata]
	jne	find_element_to_subtract_from
	push	rsi
	call	subtract_term_values
	jnz	variable_term_subtracted
	and	[rdi+ExpressionTerm.metadata],0
    variable_term_subtracted:
	pop	rsi rdi
    subtract_next_term:
	add	rsi,sizeof.ExpressionTerm
	jmp	subtract_variable_terms
    attach_negated_element:
	assert	sizeof.ExpressionTerm and 11b = 0
	mov	ecx,sizeof.ExpressionTerm shr 2
	rep	movsd
	sub	rdi,sizeof.ExpressionTerm
	call	negate_term_value
	add	rdi,sizeof.ExpressionTerm
	and	[rdi+ExpressionTerm.attributes],0
	pop	rdi
	jmp	subtract_variable_terms
    all_terms_subtracted:
	add	rdi,sizeof.ExpressionTerm
	cmp	[rdi+ExpressionTerm.attributes],0
	jne	all_terms_subtracted
	add	rdi,sizeof.ExpressionTerm
	jmp	calculation_loop
    subtract_float_terms:
	lea	rax,[subtract_floats]
	jmp	operation_on_float_terms

calculate_mul:
	call	pop_terms
	mov	rsi,rdi
	call	pop_terms
	cmp	byte [rsi+ExpressionTerm.attributes],EXPR_FLOAT
	je	multiply_float_terms
	cmp	byte [rdi+ExpressionTerm.attributes],EXPR_FLOAT
	je	multiply_float_terms
	cmp	[rsi+sizeof.ExpressionTerm+ExpressionTerm.attributes],0
	jne	multiply_by_destination
    multiply_terms:
	call	multiply_term_values
	jnz	multiply_next_term
	and	[rdi+ExpressionTerm.metadata],0
    multiply_next_term:
	add	rdi,sizeof.ExpressionTerm
	cmp	[rdi+ExpressionTerm.attributes],0
	je	terms_multiplied
	jmp	multiply_terms
    terms_multiplied:
	add	rdi,sizeof.ExpressionTerm
	jmp	calculation_loop
    multiply_by_destination:
	and	[rsi+ExpressionTerm.metadata],0
	cmp	[rdi+sizeof.ExpressionTerm+ExpressionTerm.attributes],0
	je	duplicate_destination_constant_term
	lea	rdx,[_nonlinear_polynomial]
	call	register_error
    duplicate_destination_constant_term:
	mov	eax,[rdi+ExpressionTerm.attributes]
	mov	rdx,[rdi+ExpressionTerm.value]
	mov	[rdi+sizeof.ExpressionTerm+ExpressionTerm.attributes],eax
	mov	[rdi+sizeof.ExpressionTerm+ExpressionTerm.value],rdx
    multiply_source_terms:
	mov	rax,[rsi+ExpressionTerm.metadata]
	mov	[rdi+ExpressionTerm.metadata],rax
	call	multiply_term_values
	jnz	multiply_next_source_term
	and	[rdi+ExpressionTerm.metadata],0
    multiply_next_source_term:
	add	rsi,sizeof.ExpressionTerm
	add	rdi,sizeof.ExpressionTerm
	cmp	[rsi+ExpressionTerm.attributes],0
	je	source_terms_multiplied
	cmp	[rsi+sizeof.ExpressionTerm+ExpressionTerm.attributes],0
	je	multiply_source_terms
	jmp	duplicate_destination_constant_term
    source_terms_multiplied:
	and	[rdi+ExpressionTerm.attributes],0
	jmp	terms_multiplied
    multiply_float_terms:
	lea	rax,[multiply_floats]
	jmp	operation_on_float_terms

calculate_div:
	call	pop_terms
	mov	rax,rdi
	call	check_for_excess_terms
	jnc	divisor_ok
	lea	rdx,[_misused_variable_term]
	call	register_error
    divisor_ok:
	mov	rsi,rdi
	call	pop_terms
	cmp	byte [rsi+ExpressionTerm.attributes],EXPR_FLOAT
	je	divide_float_terms
	cmp	byte [rdi+ExpressionTerm.attributes],EXPR_FLOAT
	je	divide_float_terms
	and	[rdi+ExpressionTerm.metadata],0
	mov	eax,[rsi+ExpressionTerm.attributes]
	mov	rdx,[rsi+ExpressionTerm.value]
	mov	[rsi+sizeof.ExpressionTerm+ExpressionTerm.attributes],eax
	mov	[rsi+sizeof.ExpressionTerm+ExpressionTerm.value],rdx
	call	divide_term_values
    divide_variable_term:
	add	rdi,sizeof.ExpressionTerm
	cmp	[rdi+ExpressionTerm.attributes],0
	je	division_done
	cmp	[rdi+ExpressionTerm.metadata],0
	je	divide_variable_term
	mov	eax,[rsi+sizeof.ExpressionTerm+ExpressionTerm.attributes]
	mov	rdx,[rsi+sizeof.ExpressionTerm+ExpressionTerm.value]
	mov	[rsi+ExpressionTerm.attributes],eax
	mov	[rsi+ExpressionTerm.value],rdx
	call	divide_term_values
	jz	divide_variable_term
	lea	rdx,[_subdivided_variable_term]
	call	register_error
	jmp	divide_variable_term
    division_done:
	add	rdi,sizeof.ExpressionTerm
	jmp	calculation_loop
    divide_float_terms:
	lea	rax,[divide_floats]
	jmp	operation_on_float_terms

calculate_mod:
	call	pop_terms
	mov	rsi,rdi
	call	pop_terms
	call	divide_term_values
	and	[rsi+ExpressionTerm.metadata],0
	assert	sizeof.ExpressionTerm and 11b = 0
	mov	ecx,sizeof.ExpressionTerm shr 2
	rep	movsd
	mov	rax,rdi
	call	check_for_excess_terms
	jc	mod_variable_term
	mov	rax,rsi
	call	check_for_excess_terms
	jnc	mod_terms_ok
      mod_variable_term:
	lea	rdx,[_misused_variable_term]
	call	register_error
      mod_terms_ok:
	and	[rdi+ExpressionTerm.attributes],0
	add	rdi,sizeof.ExpressionTerm
	jmp	calculation_loop

calculate_not:
	call	pop_terms
	call	invert_term_value_bits
	jmp	single_term_result

calculate_xor:
	call	pop_terms
	mov	rsi,rdi
	call	pop_terms
	call	bitwise_add_term_values
    finish_bitwise_calculation:
	cmp	[rdi+ExpressionTerm.metadata],0
	jne	finish_calculation_on_single_terms
	mov	rax,[rsi+ExpressionTerm.metadata]
	mov	[rdi+ExpressionTerm.metadata],rax
	jmp	finish_calculation_on_single_terms

calculate_and:
	call	pop_terms
	mov	rsi,rdi
	call	pop_terms
	call	bitwise_multiply_term_values
	jmp	finish_bitwise_calculation

calculate_or:
	call	pop_terms
	mov	rsi,rdi
	call	pop_terms
	call	bitwise_inclusive_or_of_term_values
	jmp	finish_bitwise_calculation

calculate_shl:
	call	pop_terms
	call	get_numeric_term_value
	mov	ecx,5
	call	fit_value
	js	negative_shift_left
	jc	huge_shift_left
    shift_left:
	mov	rsi,rdi
    check_shift_left_argument:
	add	rdi,sizeof.ExpressionTerm
	cmp	[rdi+ExpressionTerm.attributes],0
	je	shift_left_argument_ok
	cmp	[rdi+ExpressionTerm.metadata],0
	je	check_shift_left_argument
	lea	rdx,[_misused_variable_term]
	call	register_error
    shift_left_argument_ok:
	mov	rdi,rsi
	call	pop_terms
	and	[rdi+ExpressionTerm.metadata],0
	cmp	byte [rdi+ExpressionTerm.attributes],EXPR_FLOAT
	je	shift_floating_point_left
    shift_term_left:
	mov	eax,[rsi]
	mov	dl,[rsi+4]
	call	shift_term_value_left
    shift_variable_term_left:
	add	rdi,sizeof.ExpressionTerm
	cmp	[rdi+ExpressionTerm.attributes],0
	je	shift_done
	cmp	[rdi+ExpressionTerm.metadata],0
	je	shift_variable_term_left
	jmp	shift_term_left
    shift_done:
	add	rdi,sizeof.ExpressionTerm
	jmp	calculation_loop
    negative_shift_left:
	jc	huge_shift_right
	not	byte [rdi+4]
	neg	dword [rdi]
	jc	shift_right
	inc	byte [rdi+4]
	jnz	shift_right
    huge_shift_right:
	or	eax,-1
	mov	[rdi],eax
	mov	[rdi+4],al
	jmp	shift_right
    shift_floating_point_left:
	push	rsi
	call	prepare_altered_float_term
	pop	rsi
	xchg	rsi,rbx
	call	get_float_unnormalization
	jc	single_term_result
	mov	eax,[rsi+FloatData.exponent]
	cdq
	add	eax,[rbx]
	movzx	ebx,byte [rbx+4]
	adc	ebx,edx
	mov	[rsi+FloatData.exponent],eax
	cdq
	cmp	rbx,rdx
	jne	floating_point_over_boundary
	test	rcx,rcx
	jz	single_term_result
	push	rdi
	mov	rdi,rsi
	and	[mantissa_tail],0
	call	normalize_float
	pop	rdi
	jmp	single_term_result
    floating_point_over_boundary:
	jrcxz	floating_point_out_of_range
	test	rbx,rbx
	jnz	floating_point_out_of_range
	mov	ecx,7FFFFFFFh
	sub	rax,rcx
	mov	[rsi+FloatData.exponent],ecx
	push	rax rdi
	mov	rdi,rsi
	and	[mantissa_tail],0
	call	normalize_float
	pop	rdi rcx
	mov	eax,[rsi+FloatData.exponent]
	cdq
	add	eax,ecx
	js	floating_point_out_of_range
	adc	edx,0
	jnz	floating_point_out_of_range
	mov	[rsi+FloatData.exponent],eax
	jmp	single_term_result
    floating_point_out_of_range:
	lea	rdx,[_value_out_of_range]
	call	register_error
	jmp	single_term_result

calculate_shr:
	call	pop_terms
	call	get_numeric_term_value
	mov	ecx,5
	call	fit_value
	js	negative_shift_right
	jc	huge_shift_right
    shift_right:
	mov	rsi,rdi
    check_shift_right_argument:
	add	rdi,sizeof.ExpressionTerm
	cmp	[rdi+ExpressionTerm.attributes],0
	je	shift_right_argument_ok
	cmp	[rdi+ExpressionTerm.metadata],0
	je	check_shift_right_argument
	lea	rdx,[_misused_variable_term]
	call	register_error
    shift_right_argument_ok:
	mov	rdi,rsi
	call	pop_terms
	and	[rdi+ExpressionTerm.metadata],0
	cmp	byte [rdi+ExpressionTerm.attributes],EXPR_FLOAT
	je	shift_floating_point_right
    shift_term_right:
	mov	eax,[rsi]
	mov	dl,[rsi+4]
	call	shift_term_value_right
    shift_variable_term_right:
	add	rdi,sizeof.ExpressionTerm
	cmp	[rdi+ExpressionTerm.attributes],0
	je	shift_done
	cmp	[rdi+ExpressionTerm.metadata],0
	je	shift_variable_term_right
	call	get_term_value
	mov	ecx,[rsi]
	mov	bl,cl
	mov	al,[rsi+4]
	shrd	ecx,eax,3
	shr	al,3
	jnz	not_exact_shift
	cmp	ecx,[rdx]
	jae	not_exact_shift
	xchg	rdi,rdx
	add	rdi,4
	xor	al,al
	repe	scasb
	xchg	rdi,rdx
	jne	not_exact_shift
	mov	cl,bl
	and	cl,8-1
	jz	shift_term_right
	mov	al,1
	shl	al,cl
	dec	al
	test	[rdx],al
	jz	shift_term_right
    not_exact_shift:
	lea	rdx,[_subdivided_variable_term]
	call	register_error
	jmp	shift_variable_term_right
    negative_shift_right:
	jc	huge_shift_left
	not	byte [rdi+4]
	neg	dword [rdi]
	jc	shift_left
	inc	byte [rdi+4]
	jnz	shift_left
    huge_shift_left:
	or	eax,-1
	mov	[rdi],eax
	mov	[rdi+4],al
	jmp	shift_left
    shift_floating_point_right:
	push	rsi
	call	prepare_altered_float_term
	pop	rsi
	xchg	rsi,rbx
	call	get_float_unnormalization
	jc	single_term_result
	mov	eax,[rsi+FloatData.exponent]
	cdq
	sub	eax,[rbx]
	movzx	ecx,byte [rbx+4]
	sbb	edx,ecx
	mov	rcx,rdx
	mov	[rsi+FloatData.exponent],eax
	cdq
	cmp	rcx,rdx
	je	single_term_result
	cmp	ecx,-1
	jne	floating_point_out_of_range
	mov	[rsi+FloatData.exponent],-80000000h
	mov	rcx,rax
	neg	ecx
	push	rdi
	mov	rdi,rsi
	and	[mantissa_tail],0
	call	unnormalize_float
	pop	rdi
	mov	[rsi+FloatData.exponent],-80000000h
	call	get_float_unnormalization
	jc	floating_point_out_of_range
	jmp	single_term_result

calculate_bsf:
	call	pop_terms
	mov	rsi,rdi
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
	mov	ecx,10
	lea	rdx,[value_workspace]
	call	reserve_workspace
	call	find_first_set_bit_in_term_value
	jz	bit_scan_result_undefined
	movzx	edx,dl
    bit_scan_result_ready:
	mov	rbx,rdi
	and	dword [rdi],0
	add	rdi,4
	stosd
	mov	ax,dx
	stosw
	mov	ecx,6
      optimize_result_value:
	cmp	[rdi-1],dh
	jne	result_value_ready
	movsx	eax,byte [rdi-2]
	cmp	ah,dh
	jne	result_value_ready
	dec	rdi
	loop	optimize_result_value
      result_value_ready:
	mov	[rbx],ecx
	sub	rdi,[value_workspace.memory_start]
	mov	[value_position],rdi
	sub	rbx,[value_workspace.memory_start]
	mov	rdi,rsi
	mov	[rdi+ExpressionTerm.value],rbx
	mov	[rdi+ExpressionTerm.attributes],EXPR_NUMBER + EXPRF_VALUE_IN_WORKSPACE
	and	[rdi+ExpressionTerm.metadata],0
	jmp	single_term_result

calculate_bsr:
	call	pop_terms
	mov	rsi,rdi
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
	mov	ecx,10
	lea	rdx,[value_workspace]
	call	reserve_workspace
	cmp	byte [rsi+ExpressionTerm.attributes],EXPR_FLOAT
	je	extract_float_exponent
	call	find_last_set_bit_in_term_value
	jc	bit_scan_result_undefined
	movzx	edx,dl
	jmp	bit_scan_result_ready
    bit_scan_result_undefined:
	mov	rdi,rsi
	lea	rdx,[_indeterminate_result]
	call	register_error
	lea	r10,[zero_value]
	mov	[rdi+ExpressionTerm.value],r10
	mov	[rdi+ExpressionTerm.attributes],EXPR_NUMBER
	and	[rdi+ExpressionTerm.metadata],0
	jmp	single_term_result
    extract_float_exponent:
	mov	rdi,rsi
	mov	[destination_term],rdi
	call	get_term_value
	mov	rsi,rdx
	call	get_float_unnormalization
	jc	exponent_indeterminate
	mov	eax,[rsi+FloatData.exponent]
	cdq
	sub	eax,ecx
	sbb	edx,0
      exponent_extracted:
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
	mov	rsi,[destination_term]
	jmp	bit_scan_result_ready
      exponent_indeterminate:
	lea	rdx,[_indeterminate_result]
	call	register_error
	xor	eax,eax
	xor	edx,edx
	jmp	exponent_extracted

calculate_bswap:
	call	pop_terms
	call	get_numeric_term_value
	mov	ecx,4
	call	fit_value
	js	bswap_argument_out_of_range
	jc	bswap_argument_out_of_range
	mov	rsi,rdi
	mov	rax,rdi
	call	check_for_excess_terms
	jnc	bswap_argument_ok
	lea	rdx,[_misused_variable_term]
	call	register_error
      bswap_argument_ok:
	call	pop_terms
	and	[rdi+ExpressionTerm.metadata],0
	mov	ebx,[rsi]
	call	reverse_term_value_bytes
	jmp	single_term_result
      bswap_argument_out_of_range:
	lea	rdx,[_value_out_of_range]
	call	register_error
	call	pop_terms
	jmp	single_term_result

calculate_bappend:
	call	pop_terms
	mov	[source_term],rdi
	call	pop_terms
	mov	[destination_term],rdi
	call	get_string_term_value
	mov	ecx,[rdx]
	mov	rdi,[source_term]
	call	get_string_term_value
	mov	r10d,[rdx]
	add	rcx,r10
	add	rcx,4
	mov	rdi,[value_position]
	lea	rdx,[value_workspace]
	add	rdi,[rdx+Workspace.memory_start]
	call	reserve_workspace
	push	rdi
	mov	rdi,[destination_term]
	call	get_term_value
	mov	[rdi+ExpressionTerm.attributes],EXPR_STRING + EXPRF_VALUE_IN_WORKSPACE
	mov	rax,[value_position]
	mov	[rdi+ExpressionTerm.value],rax
	pop	rdi
	mov	rsi,rdx
	mov	ecx,[rsi]
	movsd
	rep	movsb
	push	rdi
	mov	rdi,[source_term]
	call	get_term_value
	pop	rdi
	mov	rsi,rdx
	lodsd
	mov	rcx,rax
	rep	movsb
	mov	rdx,[value_workspace.memory_start]
	sub	rdi,rdx
	mov	r11,[value_position]
	mov	[value_position],rdi
	mov	rdi,r11
	add	rdi,rdx
	add	[rdi],eax
	mov	rsi,[source_term]
	mov	rdi,[destination_term]
	jmp	finish_calculation_on_single_terms

count_bytes:
	call	pop_terms
	call	get_string_term_value
	mov	rsi,rdi
	add	rsi,sizeof.ExpressionTerm
	mov	rax,rsi
	call	check_for_excess_terms
	mov	ebx,[rdx]
	jnc	push_plain_value
	lea	rdx,[_misused_variable_term]
	call	register_error
	jmp	push_plain_value

count_elements:
	call	pop_terms
	mov	rdx,[rdi+ExpressionTerm.metadata]
	xor	ebx,ebx
	mov	rdx,rdi
      count_variable_terms:
	add	rdx,sizeof.ExpressionTerm
	cmp	[rdx+ExpressionTerm.attributes],0
	je	push_plain_value
	cmp	[rdx+ExpressionTerm.metadata],0
	je	count_variable_terms
	inc	rbx
	jmp	count_variable_terms

extract_element_reverse:
	xor	eax,eax
extract_element:
	call	get_indexed_term
	jc	replace_with_zero
	jrcxz	replace_with_constant_unit
	mov	rbx,[rbx+ExpressionTerm.metadata]
	jmp	push_element
    get_indexed_term:
	call	pop_terms
	mov	rsi,rdi
	call	pop_terms
	mov	rbx,rdi
	test	rax,rax
	jnz	process_term_indexing
	xchg	rbx,rsi
      process_term_indexing:
	mov	rdx,rsi
      check_term_index:
	add	rdx,sizeof.ExpressionTerm
	cmp	[rdx+ExpressionTerm.attributes],0
	je	term_index_ok
	cmp	[rdx+ExpressionTerm.metadata],0
	je	check_term_index
	lea	rdx,[_misused_variable_term]
	call	register_error
      term_index_ok:
	push	rbx
	xchg	rdi,rsi
	call	get_numeric_term_value
	mov	ecx,4
	call	fit_value
	xchg	rsi,rdi
	pop	rbx
	js	no_such_term
	jc	no_such_term
	xor	ecx,ecx
      find_indexed_term:
	cmp	ecx,[rsi]
	je	term_found
      find_next_term:
	add	rbx,sizeof.ExpressionTerm
	cmp	[rbx+ExpressionTerm.attributes],0
	je	no_such_term
	cmp	[rbx+ExpressionTerm.metadata],0
	je	find_next_term
	inc	rcx
	jmp	find_indexed_term
      term_found:
	clc
	retn
      no_such_term:
	stc
	retn
    replace_with_constant_unit:
	lea	rdx,[singular_value]
	jmp	replace_with_simple_number
    replace_with_zero:
	lea	rdx,[zero_value]
    replace_with_simple_number:
	mov	eax,EXPR_NUMBER
    replace_with_simple_constant:
	mov	[rdi+ExpressionTerm.attributes],eax
	mov	[rdi+ExpressionTerm.value],rdx
	xor	eax,eax
	mov	[rdi+ExpressionTerm.metadata],rax
	mov	[rdi+sizeof.ExpressionTerm+ExpressionTerm.attributes],eax
	add	rdi,2*sizeof.ExpressionTerm
	jmp	calculation_loop

extract_scale_reverse:
	xor	eax,eax
extract_scale:
	call	get_indexed_term
	jc	replace_with_zero
	mov	eax,[rbx+ExpressionTerm.attributes]
	mov	rdx,[rbx+ExpressionTerm.value]
	mov	[rdi+ExpressionTerm.attributes],eax
	mov	[rdi+ExpressionTerm.value],rdx
	and	[rdi+sizeof.ExpressionTerm+ExpressionTerm.attributes],0
	add	rdi,2*sizeof.ExpressionTerm
	jmp	calculation_loop

extract_metadata_reverse:
	xor	eax,eax
extract_metadata:
	call	get_indexed_term
	jc	replace_with_zero
    extract_term_metadata:
	mov	rbx,[rbx+ExpressionTerm.metadata]
	test	rbx,rbx
	jz	replace_with_zero
	test	rcx,rcx
	jz	extract_label_metadata
	mov	rdx,[rbx+SymbolTree_Leaf.definition]
	test	rdx,rdx
	jz	replace_with_zero
	cmp	[rdx+ValueDefinition.type],VALTYPE_AREA
	je	area_address_value
	cmp	[rdx+ValueDefinition.type],VALTYPE_ELEMENT
	jne	replace_with_zero
	mov	ecx,[rdx+ValueDefinition.value_length]
	jrcxz	replace_with_zero
	jmp	push_numeric_symbol
extract_size:
	call	pop_terms
	mov	rbx,[rdi+ExpressionTerm.metadata]
	test	rbx,rbx
	jz	replace_with_zero
    extract_label_metadata:
	cmp	dword [rbx],0
	jne	extract_area_size
	add	rbx,8
	jmp	push_numeric_value
    extract_area_size:
	call	prepare_to_push_computed_value
	xor	edx,edx
	mov	eax,[rbx+ValueDefinition.value_length]
	mov	rdi,[rbx+ValueDefinition.value]
	sub	rax,sizeof.AreaHeader
	mov	r10d,[rdi+AreaHeader.base_address_length]
	sub	rax,r10
	add	eax,[rdi+AreaHeader.uninitialized_length]
	adc	edx,0
	jmp	push_output_position
extract_first_term_metadata:
	call	pop_terms
	lea	rbx,[rdi+sizeof.ExpressionTerm]
	mov	ecx,1
	jmp	extract_term_metadata

get_term_value:
; in: rdi - ExpressionTerm
; out: rdx - 32-bit length followed by data
; preserves: rax, rbx, rcx, rsi, rdi
	mov	rdx,[rdi+ExpressionTerm.value]
	test	[rdi+ExpressionTerm.attributes],EXPRF_VALUE_IN_WORKSPACE
	jz	value_pointer_ready
	add	rdx,[value_workspace.memory_start]
    value_pointer_ready:
	retn

get_numeric_term_value:
; in: rdi - ExpressionTerm
; out: rdx - 32-bit length followed by numeric data
; preserves: rbx, rsi, rdi
; note:
;  term is converted to numeric and the value workspace may be modified in process
;  other pointers to term values may become invalidated
	mov	eax,[rdi+ExpressionTerm.attributes]
	mov	rdx,[rdi+ExpressionTerm.value]
	test	eax,EXPRF_VALUE_IN_WORKSPACE
	jz	convert_to_numeric
	add	rdx,[value_workspace.memory_start]
      convert_to_numeric:
	cmp	al,EXPR_FLOAT
	je	wrong_numeric_type
	cmp	al,EXPR_NUMBER
	je	value_pointer_ready
	mov	eax,[rdx]
	test	byte [rdx+4+rax-1],80h
	jnz	extend_to_unsigned_value
	mov	byte [rdi+ExpressionTerm.attributes],EXPR_NUMBER
	retn
      wrong_numeric_type:
	lea	rdx,[_invalid_value]
	call	register_error
	lea	rdx,[zero_value]
	mov	[rdi+ExpressionTerm.value],rdx
	mov	[rdi+ExpressionTerm.attributes],EXPR_NUMBER
	retn
      extend_to_unsigned_value:
	push	rsi rdi
	mov	rsi,rdi
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
	mov	ecx,[rdx]
	add	rcx,5
	lea	rdx,[value_workspace]
	call	reserve_workspace
	jnc	pointer_for_unsigned_value_ready
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
      pointer_for_unsigned_value_ready:
	mov	eax,EXPR_NUMBER + EXPRF_VALUE_IN_WORKSPACE
	mov	r11d,[rsi+ExpressionTerm.attributes]
	mov	[rsi+ExpressionTerm.attributes],eax
	mov	eax,r11d
	mov	rdx,[value_position]
	mov	r11,[rsi+ExpressionTerm.value]
	mov	[rsi+ExpressionTerm.value],rdx
	mov	rdx,r11
	mov	rsi,rdx
	test	eax,EXPRF_VALUE_IN_WORKSPACE
	jz	make_unsigned_value
	add	rsi,[value_workspace.memory_start]
      make_unsigned_value:
	mov	rdx,rdi
	lodsd
	stosd
	mov	rcx,rax
	rep	movsb
	xor	al,al
	stosb
	sub	rdi,[value_workspace.memory_start]
	mov	[value_position],rdi
	inc	dword [rdx]
	pop	rdi rsi
	retn

get_string_term_value:
; in: rdi - ExpressionTerm
; out: rdx - 32-bit length followed by string data
; preserves: rbx, rcx, rsi, rdi
	mov	eax,[rdi+ExpressionTerm.attributes]
	cmp	al,EXPR_STRING
	je	string_value_available
	mov	byte [rdi+ExpressionTerm.attributes],EXPR_STRING
	cmp	al,EXPR_NUMBER
	je	string_value_available
	lea	rdx,[_invalid_value]
	call	register_error
	lea	rdx,[zero_value]
	mov	[rdi+ExpressionTerm.value],rdx
	mov	[rdi+ExpressionTerm.attributes],EXPR_STRING
	retn
      string_value_available:
	mov	rdx,[rdi+ExpressionTerm.value]
	test	eax,EXPRF_VALUE_IN_WORKSPACE
	jz	string_value_pointer_ready
	add	rdx,[value_workspace.memory_start]
      string_value_pointer_ready:
	retn

get_float_term_value:
; in: rdi - ExpressionTerm
; out: rdx - FloatData
; preserves: rbx, rsi, rdi
; note:
;  term is converted to float and the value workspace may be modified in process
;  other pointers to term values may become invalidated
	mov	eax,[rdi+ExpressionTerm.attributes]
	mov	rdx,[rdi+ExpressionTerm.value]
	test	eax,EXPRF_VALUE_IN_WORKSPACE
	jz	convert_to_float
	add	rdx,[value_workspace.memory_start]
      convert_to_float:
	cmp	al,EXPR_FLOAT
	je	value_pointer_ready
	cmp	al,EXPR_STRING
	je	convert_positive_to_float
	mov	eax,[rdx]
	test	byte [rdx+4+rax-1],80h
	jnz	convert_negative_to_float
      convert_positive_to_float:
	push	rbx rsi
	mov	rbx,rdi
	lea	rdx,[value_workspace]
	mov	rdi,[rdx+Workspace.memory_start]
	add	rdi,[value_position]
	mov	ecx,sizeof.FloatData
	call	reserve_workspace
	xchg	rdi,rbx
	call	get_term_value
	mov	rsi,rdx
	lea	rax,[rbx+sizeof.FloatData]
	sub	rax,[value_workspace.memory_start]
	mov	r11,[value_position]
	mov	[value_position],rax
	mov	rax,r11
	mov	[rdi+ExpressionTerm.value],rax
	mov	[rdi+ExpressionTerm.attributes],EXPR_FLOAT + EXPRF_VALUE_IN_WORKSPACE
	push	rdi
	mov	rdi,rbx
	call	number_to_float
	mov	rdx,rdi
	pop	rdi rsi rbx
	retn
      convert_negative_to_float:
	push	rbx
	call	negate_term_value
	pop	rbx
	call	convert_positive_to_float
	or	[rdx+FloatData.attributes],FLOAT_NEGATIVE
	retn

negate_term_value:
; in:
;  rdi - ExpressionTerm
; out:
;  zf set if result is zero
; preserves: rsi, rdi
	push	rsi
	mov	[destination_term],rdi
	call	get_numeric_term_value
	mov	rsi,rdx
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
	mov	ecx,[rsi]
	add	rcx,5
	lea	rdx,[value_workspace]
	call	reserve_workspace
	jnc	pointers_ready_for_negation
	mov	rdi,[destination_term]
	call	get_term_value
	mov	rsi,rdx
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
      pointers_ready_for_negation:
	mov	edx,[rsi]
	and	edx,not 11b
	mov	eax,1
	xor	ecx,ecx
	add	rsi,4
	add	rdi,4
      negate_dwords:
	cmp	rcx,rdx
	je	dwords_negated
	mov	ebx,[rsi+rcx]
	not	ebx
	add	eax,ebx
	mov	[rdi+rcx],eax
	setc	al
	movzx	eax,al
	add	rcx,4
	jmp	negate_dwords
      dwords_negated:
	mov	edx,[rsi-4]
      negate_bytes:
	cmp	rcx,rdx
	je	bytes_negated
	mov	bl,[rsi+rcx]
	not	bl
	add	al,bl
	mov	[rdi+rcx],al
	setc	al
	inc	rcx
	jmp	negate_bytes
      bytes_negated:
	movsx	ebx,byte [rsi+rcx-1]
	not	bh
	add	al,bh
	mov	[rdi+rcx],al
	pop	rsi
    value_calculated:
	jrcxz	check_for_zero
      optimize_value:
	movsx	edx,byte [rdi+rcx-1]
	cmp	dh,[rdi+rcx]
	jne	value_optimized
	loop	optimize_value
      check_for_zero:
	cmp	byte [rdi],0
	je	finish_value
      value_optimized:
	inc	rcx
      finish_value:
	sub	rdi,4
	mov	[rdi],ecx
    value_finished:
	mov	rdx,rdi
	sub	rdx,[value_workspace.memory_start]
	lea	rax,[rdx+4+rcx]
	mov	[value_position],rax
	mov	rdi,[destination_term]
	mov	[rdi+ExpressionTerm.value],rdx
	mov	[rdi+ExpressionTerm.attributes],EXPR_NUMBER + EXPRF_VALUE_IN_WORKSPACE
	test	rcx,rcx
	retn

add_term_values:
; in:
;  rsi - source ExpressionTerm
;  rdi - destination ExpressionTerm
; out:
;  zf set if result is zero
; preserves: rsi, rdi
	call	prepare_pointers_for_summation
	mov	edx,[rbx]
	cmp	edx,[rsi]
	jb	shorter_addend_selected
	mov	edx,[rsi]
	xchg	rbx,rsi
      shorter_addend_selected:
	and	edx,not 11b
	add	rbx,4
	add	rsi,4
	add	rdi,4
	xor	al,al
	xor	ecx,ecx
      add_dwords:
	cmp	rcx,rdx
	je	dwords_added
	neg	al
	mov	eax,[rsi+rcx]
	adc	eax,[rbx+rcx]
	mov	[rdi+rcx],eax
	setc	al
	add	rcx,4
	jmp	add_dwords
      dwords_added:
	mov	edx,[rbx-4]
      add_bytes:
	cmp	rcx,rdx
	je	bytes_added
	neg	al
	mov	al,[rsi+rcx]
	adc	al,[rbx+rcx]
	mov	[rdi+rcx],al
	setc	al
	inc	rcx
	jmp	add_bytes
      bytes_added:
	movsx	ebx,byte [rbx+rcx-1]
	sar	ebx,8
	mov	edx,[rsi-4]
	sub	rdx,rcx
	and	edx,not 11b
	add	rdx,rcx
      carry_dwords:
	cmp	rcx,rdx
	je	dwords_carried
	neg	al
	mov	eax,[rsi+rcx]
	adc	eax,ebx
	mov	[rdi+rcx],eax
	setc	al
	add	rcx,4
	jmp	carry_dwords
      dwords_carried:
	mov	edx,[rsi-4]
      carry_bytes:
	cmp	rcx,rdx
	je	bytes_carried
	neg	al
	mov	al,[rsi+rcx]
	adc	al,bl
	mov	[rdi+rcx],al
	setc	al
	inc	rcx
	jmp	carry_bytes
      bytes_carried:
	movsx	edx,byte [rsi+rcx-1]
	neg	al
	mov	al,dh
	adc	al,bl
	mov	[rdi+rcx],al
	mov	rsi,[source_term]
	jmp	value_calculated
    prepare_pointers_for_summation:
	mov	[source_term],rsi
	mov	[destination_term],rdi
	call	get_numeric_term_value
	mov	ebx,[rdx]
	mov	rdi,rsi
	call	get_numeric_term_value
	mov	ecx,[rdx]
	cmp	rcx,rbx
	jae	sum_length_estimated
	mov	rcx,rbx
      sum_length_estimated:
	add	rcx,5
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
	lea	rdx,[value_workspace]
	call	reserve_workspace
	mov	rdi,[destination_term]
	call	get_term_value
	mov	rbx,rdx
	mov	rdi,rsi
	call	get_term_value
	mov	rsi,rdx
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
	retn

subtract_term_values:
; in:
;  rsi - source ExpressionTerm
;  rdi - destination ExpressionTerm
; out:
;  zf set if result is zero
; preserves: rsi, rdi
	call	prepare_pointers_for_summation
	mov	edx,[rsi]
	cmp	edx,[rbx]
	jb	shorter_length_selected
	mov	edx,[rbx]
      shorter_length_selected:
	push	rdx
	and	edx,not 11b
	add	rbx,4
	add	rsi,4
	add	rdi,4
	xor	al,al
	xor	ecx,ecx
      subtract_dwords:
	cmp	rcx,rdx
	je	dwords_subtracted
	neg	al
	mov	eax,[rbx+rcx]
	sbb	eax,[rsi+rcx]
	mov	[rdi+rcx],eax
	setc	al
	add	rcx,4
	jmp	subtract_dwords
      dwords_subtracted:
	pop	rdx
      subtract_bytes:
	cmp	rcx,rdx
	je	bytes_subtracted
	neg	al
	mov	al,[rbx+rcx]
	sbb	al,[rsi+rcx]
	mov	[rdi+rcx],al
	setc	al
	inc	rcx
	jmp	subtract_bytes
      bytes_subtracted:
	cmp	ecx,[rbx-4]
	je	minuend_ended
	xchg	rsi,rbx
	movsx	ebx,byte [rbx+rcx-1]
	sar	ebx,8
	mov	edx,[rsi-4]
	sub	rdx,rcx
	and	edx,not 11b
	add	rdx,rcx
      borrow_dwords:
	cmp	rcx,rdx
	je	dwords_borrowed
	neg	al
	mov	eax,[rsi+rcx]
	sbb	eax,ebx
	mov	[rdi+rcx],eax
	setc	al
	add	rcx,4
	jmp	borrow_dwords
      dwords_borrowed:
	mov	edx,[rsi-4]
      borrow_bytes:
	cmp	rcx,rdx
	je	bytes_borrowed
	neg	al
	mov	al,[rsi+rcx]
	sbb	al,bl
	mov	[rdi+rcx],al
	setc	al
	inc	rcx
	jmp	borrow_bytes
      bytes_borrowed:
	movsx	edx,byte [rsi+rcx-1]
	neg	al
	mov	al,dh
	sbb	al,bl
	mov	[rdi+rcx],al
	mov	rsi,[source_term]
	jmp	value_calculated
      minuend_ended:
	movsx	ebx,byte [rbx+rcx-1]
	sar	ebx,8
	mov	edx,[rsi-4]
	sub	rdx,rcx
	and	edx,not 11b
	add	rdx,rcx
      subtract_supernumerary_dwords:
	cmp	rcx,rdx
	je	supernumerary_dwords_subtracted
	neg	al
	mov	rax,rbx
	sbb	eax,[rsi+rcx]
	mov	[rdi+rcx],eax
	setc	al
	add	rcx,4
	jmp	subtract_supernumerary_dwords
      supernumerary_dwords_subtracted:
	mov	edx,[rsi-4]
      subtract_supernumerary_bytes:
	cmp	rcx,rdx
	je	supernumerary_bytes_subtracted
	neg	al
	mov	al,bl
	sbb	al,[rsi+rcx]
	mov	[rdi+rcx],al
	setc	al
	inc	rcx
	jmp	subtract_supernumerary_bytes
      supernumerary_bytes_subtracted:
	movsx	edx,byte [rsi+rcx-1]
	neg	al
	mov	al,bl
	sbb	al,dh
	mov	[rdi+rcx],al
	mov	rsi,[source_term]
	jmp	value_calculated

multiply_term_values:
; in:
;  rsi - source ExpressionTerm
;  rdi - destination ExpressionTerm
; out:
;  zf set if result is zero
; preserves: rsi, rdi
	mov	[source_term],rsi
	mov	[destination_term],rdi
	call	get_numeric_term_value
	lea	rdi,[multiplier]
	mov	ecx,4
	call	fit_value
	jnc	multiply_by_dword
	mov	rdi,rsi
	call	get_numeric_term_value
	mov	rsi,[destination_term]
	lea	rdi,[multiplier]
	mov	ecx,4
	call	fit_value
	jnc	multiply_by_dword
	mov	rdi,[source_term]
	call	get_term_value
	mov	ebx,[rdx]
	mov	rdi,[destination_term]
	call	get_term_value
	mov	eax,[rdx]
	mov	rcx,rbx
	add	rcx,rax
	cmp	rbx,rax
	jae	split_length_selected
	xchg	rbx,rax
      split_length_selected:
	shr	ebx,1
	add	rcx,18
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
	lea	rdx,[value_workspace]
	call	reserve_workspace
	mov	rax,rdi
	mov	rdi,[source_term]
	push	rdi
	call	get_term_value
	mov	rdi,rax
	mov	rsi,rdx
	call	split_value
	mov	rax,rdi
	mov	rdi,[destination_term]
	push	rdi
	call	get_term_value
	mov	rdi,rax
	mov	rsi,rdx
	call	split_value
	sub	rdi,[value_workspace.memory_start]
	mov	rdx,rdi
	mov	rdi,[free_temporary_terms]
	add	[free_temporary_terms],6*sizeof.ExpressionTerm
	mov	eax,EXPR_NUMBER + EXPRF_VALUE_IN_WORKSPACE
	mov	r11,[value_position]
	mov	[value_position],rdx
	mov	rdx,r11
	push	rdx
	mov	rsi,[value_workspace.memory_start]
	mov	ecx,4
      create_temporary_terms:
	mov	[rdi+ExpressionTerm.attributes],eax
	mov	[rdi+ExpressionTerm.value],rdx
	mov	r10d,[rsi+rdx]
	add	rdx,r10
	add	rdx,4
	add	rdi,sizeof.ExpressionTerm
	loop	create_temporary_terms
	mov	ecx,2
      duplicate_temporary_terms:
	mov	[rdi+ExpressionTerm.attributes],eax
	mov	rdx,[rdi-4*sizeof.ExpressionTerm+ExpressionTerm.value]
	mov	[rdi+ExpressionTerm.value],rdx
	add	rdi,sizeof.ExpressionTerm
	loop	duplicate_temporary_terms
	push	rbx
	sub	rdi,6*sizeof.ExpressionTerm
	lea	rsi,[rdi+2*sizeof.ExpressionTerm]
	call	multiply_term_values
	add	rsi,sizeof.ExpressionTerm
	add	rdi,sizeof.ExpressionTerm
	call	multiply_term_values
	add	rdi,sizeof.ExpressionTerm
	call	add_term_values
	add	rsi,2*sizeof.ExpressionTerm
	add	rdi,2*sizeof.ExpressionTerm
	call	add_term_values
	mov	rsi,rdi
	sub	rdi,2*sizeof.ExpressionTerm
	call	multiply_term_values
	add	rdi,sizeof.ExpressionTerm
	mov	eax,[rsi-3*sizeof.ExpressionTerm+ExpressionTerm.attributes]
	mov	rdx,[rsi-3*sizeof.ExpressionTerm+ExpressionTerm.value]
	mov	[rsi+ExpressionTerm.attributes],eax
	mov	[rsi+ExpressionTerm.value],rdx
	mov	eax,[rdi-3*sizeof.ExpressionTerm+ExpressionTerm.attributes]
	mov	rdx,[rdi-3*sizeof.ExpressionTerm+ExpressionTerm.value]
	mov	[rdi+ExpressionTerm.attributes],eax
	mov	[rdi+ExpressionTerm.value],rdx
	call	add_term_values
	sub	rdi,sizeof.ExpressionTerm
	sub	rsi,sizeof.ExpressionTerm
	call	subtract_term_values
	mov	rax,[rsp]
	xor	dl,dl
	shld	edx,eax,3
	shl	eax,3
	call	shift_term_value_left
	mov	rsi,rdi
	sub	rdi,2*sizeof.ExpressionTerm
	call	add_term_values
	mov	rsi,rdi
	add	rdi,sizeof.ExpressionTerm
	pop	rax
	xor	dl,dl
	shld	edx,eax,4
	shl	eax,4
	call	shift_term_value_left
	pop	[value_position]
	mov	eax,[rdi+ExpressionTerm.attributes]
	mov	rdx,[rdi+ExpressionTerm.value]
	pop	rdi
	mov	[rdi+ExpressionTerm.attributes],eax
	mov	[rdi+ExpressionTerm.value],rdx
	call	add_term_values
	mov	[free_temporary_terms],rsi
	pop	rsi
	test	rdi,rdi
	retn
    split_value:
	cmp	ebx,[rsi]
	jae	too_small_to_split
	mov	rax,rbx
	inc	rax
	stosd
	mov	rcx,rbx
	lodsd
	rep	movsb
	mov	rcx,rax
	xor	al,al
	stosb
	sub	rcx,rbx
	mov	rax,rcx
	stosd
	rep	movsb
	retn
      too_small_to_split:
	lodsd
	mov	rcx,rax
	stosd
	rep	movsb
	xor	eax,eax
	stosd
	retn
    multiply_by_dword:
	sets	al
	mov	[multiplier_sign],al
	movzx	eax,al
	or	eax,[multiplier]
	jz	zero_product
	mov	rbx,rsi
	mov	rdi,rsi
	call	get_numeric_term_value
	mov	rsi,rdx
	mov	ecx,[rsi]
	add	rcx,16
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
	lea	rdx,[value_workspace]
	call	reserve_workspace
	jnc	pointers_ready_for_multiplication_by_dword
	mov	rdi,rbx
	call	get_term_value
	mov	rsi,rdx
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
      pointers_ready_for_multiplication_by_dword:
	mov	eax,[rsi]
	and	eax,not 11b
	mov	[rdi],eax
	add	rsi,4
	add	rdi,4
	xor	ebx,ebx
	xor	ecx,ecx
      multiply_dwords_by_dword:
	cmp	ecx,[rdi-4]
	je	dwords_multiplied_by_dword
	mov	eax,[rsi+rcx]
	mul	[multiplier]
	add	eax,ebx
	adc	edx,0
	mov	rbx,rdx
	mov	[rdi+rcx],eax
	add	rcx,4
	jmp	multiply_dwords_by_dword
      dwords_multiplied_by_dword:
	mov	edx,[rsi-4]
	and	edx,11b
	jz	only_sign_in_last_dword
	cmp	edx,2
	jb	single_byte_in_last_dword
	je	two_bytes_in_last_dword
	movsx	eax,byte [rsi+rcx+2]
	shl	eax,16
	mov	ax,[rsi+rcx]
	jmp	last_dword_ready
      two_bytes_in_last_dword:
	movsx	eax,word [rsi+rcx]
	jmp	last_dword_ready
      single_byte_in_last_dword:
	movsx	eax,byte [rsi+rcx]
	jmp	last_dword_ready
      only_sign_in_last_dword:
	movsx	eax,byte [rsi+rcx-1]
	sar	eax,8
      last_dword_ready:
	mov	[rdi-4],eax
	mul	[multiplier]
	add	eax,ebx
	adc	edx,0
	mov	[rdi+rcx],eax
	xor	eax,eax
	mov	ebx,[rsi-4]
	test	byte [rsi+rbx-1],80h
	jz	product_extension
	sub	edx,[multiplier]
	sbb	eax,0
      product_extension:
	mov	[rdi+rcx+4],edx
	add	rcx,8
	mov	[rdi+rcx],eax
	cmp	[multiplier_sign],0
	je	product_ready
	mov	edx,[rsi-4]
	and	edx,not 11b
	xor	ecx,ecx
	xor	al,al
      adjust_product:
	cmp	rcx,rdx
	je	finish_product_adjustment
	neg	al
	mov	eax,[rsi+rcx]
	sbb	[rdi+rcx+4],eax
	setc	al
	add	rcx,4
	jmp	adjust_product
      finish_product_adjustment:
	neg	al
	mov	eax,[rdi-4]
	cdq
	sbb	[rdi+rcx+4],eax
	sbb	[rdi+rcx+8],edx
	add	rcx,8
      product_ready:
	mov	rsi,[source_term]
	jmp	value_calculated
    zero_product:
    ; zf already set
	mov	rsi,[source_term]
	mov	rdi,[destination_term]
	lea	r10,[zero_value]
	mov	[rdi+ExpressionTerm.value],r10
	mov	[rdi+ExpressionTerm.attributes],EXPR_NUMBER
	retn

divide_term_values:
; in:
;  rsi - divisor ExpressionTerm, to be replaced with remainder
;  rdi - dividend ExpressionTerm, to be replaced with quotient
; out:
;  zf set if remainder is zero
; preserves: rsi, rdi
	mov	[source_term],rsi
	mov	[destination_term],rdi
	call	get_numeric_term_value
	mov	eax,[rdx]
	test	byte [rdx+4+rax-1],80h
	jnz	negative_dividend
	xchg	rdi,rsi
	call	get_numeric_term_value
	mov	eax,[rdx]
	test	byte [rdx+4+rax-1],80h
	jnz	negative_divisor
	lea	rdi,[divisor]
	mov	ecx,4
	call	fit_value
	jnc	divide_by_dword
	xor	eax,eax
	mov	ebx,[rdx]
      find_divisor_length:
	mov	al,[rdx+4+rbx-1]
	test	al,al
	jnz	divisor_length_ok
	dec	rbx
	jmp	find_divisor_length
      divisor_length_ok:
	bsr	ecx,eax
	inc	cl
	mov	[long_divisor_length],ebx
	mov	[high_bits_count],cl
	mov	ebx,[rdx+4+rbx-5]
	shrd	ebx,eax,cl
	inc	rbx
	mov	[divisor],ebx
	mov	rax,[source_term]
	mov	[long_divisor_term],rax
	mov	rax,[destination_term]
	mov	[long_dividend_term],rax
	mov	rdi,[free_temporary_terms]
	add	[free_temporary_terms],4*sizeof.ExpressionTerm
	mov	[division_temporary_terms],rdi
	xor	eax,eax
	mov	[rdi+ExpressionTerm.attributes],eax
    compare_dividend_with_divisor:
	mov	rsi,rdx
	mov	rdi,[long_dividend_term]
	call	get_term_value
	xor	eax,eax
	mov	ebx,[rdx]
      find_dividend_length:
	test	rbx,rbx
	jz	no_dividend
	mov	al,[rdx+4+rbx-1]
	test	al,al
	jnz	dividend_length_ok
	dec	rbx
	jmp	find_dividend_length
      dividend_length_ok:
	cmp	ebx,[long_divisor_length]
	ja	long_division
	jb	dividend_to_remainder
	bsr	ecx,eax
	inc	cl
	cmp	cl,[high_bits_count]
	ja	long_division
	jb	dividend_to_remainder
      compare_with_divisor_bytes:
	mov	al,[rdx+4+rbx-1]
	cmp	al,[rsi+4+rbx-1]
	ja	subtract_divisor
	jb	dividend_to_remainder
	dec	rbx
	jnz	compare_with_divisor_bytes
	mov	rsi,[long_divisor_term]
	mov	rdi,[long_dividend_term]
	mov	eax,EXPR_NUMBER
	mov	[rsi+ExpressionTerm.attributes],eax
	lea	r10,[zero_value]
	mov	[rsi+ExpressionTerm.value],r10
	mov	[rdi+ExpressionTerm.attributes],eax
	lea	r10,[singular_value]
	mov	[rdi+ExpressionTerm.value],r10
	jmp	accomodate_quotient
    no_dividend:
	; zero has no significant byte to find
	mov	rdi,[long_dividend_term]
	mov	[rdi+ExpressionTerm.attributes],EXPR_NUMBER
	lea	r10,[zero_value]
	mov	[rdi+ExpressionTerm.value],r10
    dividend_to_remainder:
	mov	rsi,[division_temporary_terms]
	mov	[free_temporary_terms],rsi
	mov	eax,[rsi+ExpressionTerm.attributes]
	mov	rdx,[rsi+ExpressionTerm.value]
	test	rax,rax
	jnz	quotient_ready
	mov	eax,EXPR_NUMBER
	lea	rdx,[zero_value]
      quotient_ready:
	mov	rsi,[long_divisor_term]
	mov	rdi,[long_dividend_term]
	mov	r11d,[rdi+ExpressionTerm.attributes]
	mov	[rdi+ExpressionTerm.attributes],eax
	mov	eax,r11d
	mov	r11,[rdi+ExpressionTerm.value]
	mov	[rdi+ExpressionTerm.value],rdx
	mov	rdx,r11
	mov	[rsi+ExpressionTerm.attributes],eax
	mov	[rsi+ExpressionTerm.value],rdx
	jmp	test_remainder
    subtract_divisor:
	mov	rsi,[long_divisor_term]
	mov	rdi,[long_dividend_term]
	call	subtract_term_values
	mov	eax,EXPR_NUMBER
	lea	rdx,[singular_value]
	mov	r11d,[rdi+ExpressionTerm.attributes]
	mov	[rdi+ExpressionTerm.attributes],eax
	mov	eax,r11d
	mov	r11,[rdi+ExpressionTerm.value]
	mov	[rdi+ExpressionTerm.value],rdx
	mov	rdx,r11
	mov	[rsi+ExpressionTerm.attributes],eax
	mov	[rsi+ExpressionTerm.value],rdx
    accomodate_quotient:
	mov	rsi,[division_temporary_terms]
	mov	[free_temporary_terms],rsi
	cmp	[rsi+ExpressionTerm.attributes],0
	je	quotient_complete
	call	add_term_values
      quotient_complete:
	mov	rsi,[long_divisor_term]
      test_remainder:
	xchg	rdi,rsi
	call	get_term_value
	xchg	rdi,rsi
	cmp	dword [rdx],0
	retn
    long_division:
	mov	rdi,[division_temporary_terms]
	add	rdi,sizeof.ExpressionTerm
	mov	rsi,[long_dividend_term]
	mov	eax,[rsi+ExpressionTerm.attributes]
	mov	rdx,[rsi+ExpressionTerm.value]
	mov	[rdi+ExpressionTerm.attributes],eax
	mov	[rdi+ExpressionTerm.value],rdx
	mov	ecx,8
	cmp	[divisor],0
	je	shift_dividend_right
	add	cl,32
      shift_dividend_right:
	xor	edx,edx
	mov	eax,[long_divisor_length]
	shld	edx,eax,3
	shl	eax,3
	sub	cl,[high_bits_count]
	sub	eax,ecx
	sbb	edx,0
	call	shift_term_value_right
	cmp	[divisor],0
	je	quotient_approximation_ready
	mov	rsi,rdi
	mov	[destination_term],rsi
	add	rdi,sizeof.ExpressionTerm
	mov	[source_term],rdi
	call	divide_by_dword
      quotient_approximation_ready:
	mov	rsi,[division_temporary_terms]
	cmp	[rsi+ExpressionTerm.attributes],0
	jne	accumulate_quotient
	mov	eax,[rdi+ExpressionTerm.attributes]
	mov	rdx,[rdi+ExpressionTerm.value]
	mov	[rsi+ExpressionTerm.attributes],eax
	mov	[rsi+ExpressionTerm.value],rdx
	jmp	calculate_remainder
      accumulate_quotient:
	xchg	rsi,rdi
	call	add_term_values
	mov	rdi,rsi
      calculate_remainder:
	mov	rsi,[long_divisor_term]
	call	multiply_term_values
	mov	rsi,rdi
	mov	rdi,[long_dividend_term]
	call	subtract_term_values
	mov	rdi,[long_divisor_term]
	call	get_term_value
	jmp	compare_dividend_with_divisor
    negative_divisor:
	call	negate_term_value
	xchg	rdi,rsi
	call	divide_term_values
	pushf
	call	negate_term_value
	popf
	retn
    negative_dividend:
	call	negate_term_value
	xchg	rdi,rsi
	call	get_numeric_term_value
	mov	eax,[rdx]
	test	byte [rdx+4+rax-1],80h
	jnz	negative_dividend_and_divisor
	xchg	rdi,rsi
	call	divide_term_values
	call	negate_term_value
	jmp	negative_remainder
    negative_dividend_and_divisor:
	call	negate_term_value
	xchg	rdi,rsi
	call	divide_term_values
    negative_remainder:
	xchg	rdi,rsi
	call	negate_term_value
	xchg	rdi,rsi
	retn
    divide_by_dword:
	cmp	[divisor],0
	je	division_by_zero
	mov	rbx,rsi
	mov	rdi,rsi
	call	get_term_value
	mov	rsi,rdx
	mov	ecx,[rsi]
	add	rcx,4+9
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
	lea	rdx,[value_workspace]
	call	reserve_workspace
	jnc	pointers_ready_for_division_by_dword
	mov	rdi,rbx
	call	get_term_value
	mov	rsi,rdx
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
      pointers_ready_for_division_by_dword:
	mov	eax,[rsi]
	add	rsi,4
	add	rdi,4
	mov	rcx,rax
	and	ecx,not 11b
	xor	edx,edx
	and	eax,11b
	jz	first_dword_for_division_ready
	cmp	eax,2
	jb	single_byte_in_first_dword
	je	two_bytes_in_first_dword
	mov	dl,[rsi+rcx+2]
	shl	edx,16
      two_bytes_in_first_dword:
	mov	dh,[rsi+rcx+1]
      single_byte_in_first_dword:
	mov	dl,[rsi+rcx]
      first_dword_for_division_ready:
	mov	rax,rdx
	xor	edx,edx
	div	[divisor]
	mov	[rdi+rcx],eax
      divide_dwords:
	sub	rcx,4
	jc	dwords_divided
	mov	eax,[rsi+rcx]
	div	[divisor]
	mov	[rdi+rcx],eax
	jmp	divide_dwords
      dwords_divided:
	mov	ecx,[rsi-4]
	and	ecx,not 11b
	add	rcx,4
	call	optimize_positive_value
	lea	rbx,[rdi-4]
	mov	[rbx],ecx
	lea	rdi,[rdi+rcx+4]
	mov	ecx,5
	mov	[rdi],edx
	mov	[rdi+4],ch
	call	optimize_positive_value
	lea	rax,[rdi-4]
	mov	[rax],ecx
	sub	rbx,[value_workspace.memory_start]
	mov	rdi,[destination_term]
	mov	[rdi+ExpressionTerm.value],rbx
	mov	[rdi+ExpressionTerm.attributes],EXPR_NUMBER + EXPRF_VALUE_IN_WORKSPACE
	sub	rax,[value_workspace.memory_start]
	mov	rsi,[source_term]
	mov	[rsi+ExpressionTerm.value],rax
	mov	[rsi+ExpressionTerm.attributes],EXPR_NUMBER + EXPRF_VALUE_IN_WORKSPACE
	add	rax,4
	add	rax,rcx
	mov	[value_position],rax
	test	rcx,rcx
	retn
    optimize_positive_value:
	mov	al,[rdi+rcx-1]
	test	al,al
	js	zero_extension_needed
	jnz	positive_value_optimized
	dec	rcx
	jnz	optimize_positive_value
      positive_value_optimized:
	retn
      zero_extension_needed:
	inc	rcx
	retn
    division_by_zero:
	lea	rdx,[_indeterminate_result]
	call	register_error
	xor	eax,eax
	jmp	zero_product

invert_term_value_bits:
; in:
;  rdi - ExpressionTerm
; out:
;  zf set if result is zero
; preserves: rsi, rdi
	mov	[destination_term],rdi
	call	get_numeric_term_value
	mov	rsi,rdx
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
	mov	ecx,[rsi]
	add	rcx,5			; zero becomes a byte
	lea	rdx,[value_workspace]
	call	reserve_workspace
	jnc	pointers_ready_for_bit_inversion
	mov	rdi,[destination_term]
	call	get_term_value
	mov	rsi,rdx
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
      pointers_ready_for_bit_inversion:
	mov	edx,[rsi]
	xor	ecx,ecx
	test	rdx,rdx
	jz	invert_zero
	and	edx,not 11b
	add	rsi,4
	add	rdi,4
      invert_bits_in_dwords:
	cmp	rcx,rdx
	je	bits_in_dwords_inverted
	mov	eax,[rsi+rcx]
	not	eax
	mov	[rdi+rcx],eax
	add	rcx,4
	jmp	invert_bits_in_dwords
      bits_in_dwords_inverted:
	mov	edx,[rsi-4]
      invert_bits_in_bytes:
	cmp	rcx,rdx
	je	bits_in_bytes_inverted
	mov	al,[rsi+rcx]
	not	al
	mov	[rdi+rcx],al
	inc	rcx
	jmp	invert_bits_in_bytes
      bits_in_bytes_inverted:
	sub	rdi,4
	mov	[rdi],ecx
	jmp	value_finished
      invert_zero:
	inc	rcx
	mov	[rdi],ecx
	mov	byte [rdi+4],-1
	jmp	value_finished

bitwise_add_term_values:
; in:
;  rsi - source ExpressionTerm
;  rdi - destination ExpressionTerm
; out:
;  zf set if result is zero
; preserves: rsi, rdi
	call	set_up_bitwise_operation
	jc	zero_product
      bitwise_add_dwords:
	cmp	rcx,rdx
	je	dwords_added_bitwise
	mov	eax,[rsi+rcx]
	xor	eax,[rbx+rcx]
	mov	[rdi+rcx],eax
	add	rcx,4
	jmp	bitwise_add_dwords
      dwords_added_bitwise:
	mov	edx,[rbx-4]
      bitwise_add_bytes:
	cmp	rcx,rdx
	je	bytes_added_bitwise
	mov	al,[rsi+rcx]
	xor	al,[rbx+rcx]
	mov	[rdi+rcx],al
	inc	rcx
	jmp	bitwise_add_bytes
      bytes_added_bitwise:
	movsx	ebx,byte [rbx+rcx-1]
	sar	ebx,8
	mov	edx,[rsi-4]
	sub	rdx,rcx
	and	edx,not 11b
	add	rdx,rcx
      bitwise_add_supernumerary_dwords:
	cmp	rcx,rdx
	je	supernumerary_dwords_added_bitwise
	mov	eax,[rsi+rcx]
	xor	eax,ebx
	mov	[rdi+rcx],eax
	add	rcx,4
	jmp	bitwise_add_supernumerary_dwords
      supernumerary_dwords_added_bitwise:
	mov	edx,[rsi-4]
      bitwise_add_supernumerary_bytes:
	cmp	rcx,rdx
	je	supernumerary_bytes_added_bitwise
	mov	al,[rsi+rcx]
	xor	al,bl
	mov	[rdi+rcx],al
	inc	rcx
	jmp	bitwise_add_supernumerary_bytes
      supernumerary_bytes_added_bitwise:
	dec	rcx
	mov	rsi,[source_term]
	jmp	value_calculated
    set_up_bitwise_operation:
	mov	[source_term],rsi
	mov	[destination_term],rdi
	call	get_numeric_term_value
	mov	ebx,[rdx]
	mov	rdi,rsi
	call	get_numeric_term_value
	mov	ecx,[rdx]
	mov	rax,rcx
	or	eax,ebx
	jz	bitwise_zero_with_zero
	cmp	rcx,rbx
	jae	bitwise_result_length_estimated
	mov	rcx,rbx
      bitwise_result_length_estimated:
	add	rcx,4
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
	lea	rdx,[value_workspace]
	call	reserve_workspace
	mov	rdi,[destination_term]
	call	get_term_value
	mov	rbx,rdx
	mov	rdi,rsi
	call	get_term_value
	mov	rsi,rdx
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
	mov	edx,[rbx]
	cmp	edx,[rsi]
	jb	shorter_value_selected
	mov	edx,[rsi]
	xchg	rbx,rsi
      shorter_value_selected:
	and	edx,not 11b
	add	rbx,4
	add	rsi,4
	add	rdi,4
	xor	al,al
	xor	ecx,ecx
	retn
      bitwise_zero_with_zero:
	stc
	retn

bitwise_multiply_term_values:
; in:
;  rsi - source ExpressionTerm
;  rdi - destination ExpressionTerm
; out:
;  zf set if result is zero
; preserves: rsi, rdi
	call	set_up_bitwise_operation
	jc	zero_product
      bitwise_multiply_dwords:
	cmp	rcx,rdx
	je	dwords_multiplied_bitwise
	mov	eax,[rsi+rcx]
	and	eax,[rbx+rcx]
	mov	[rdi+rcx],eax
	add	rcx,4
	jmp	bitwise_multiply_dwords
      dwords_multiplied_bitwise:
	mov	edx,[rbx-4]
      bitwise_multiply_bytes:
	cmp	rcx,rdx
	je	bytes_multiplied_bitwise
	mov	al,[rsi+rcx]
	and	al,[rbx+rcx]
	mov	[rdi+rcx],al
	inc	rcx
	jmp	bitwise_multiply_bytes
      bytes_multiplied_bitwise:
	movsx	ebx,byte [rbx+rcx-1]
	sar	ebx,8
	mov	edx,[rsi-4]
	sub	rdx,rcx
	and	edx,not 11b
	add	rdx,rcx
      bitwise_multiply_supernumerary_dwords:
	cmp	rcx,rdx
	je	supernumerary_dwords_multiplied_bitwise
	mov	eax,[rsi+rcx]
	and	eax,ebx
	mov	[rdi+rcx],eax
	add	rcx,4
	jmp	bitwise_multiply_supernumerary_dwords
      supernumerary_dwords_multiplied_bitwise:
	mov	edx,[rsi-4]
      bitwise_multiply_supernumerary_bytes:
	cmp	rcx,rdx
	je	supernumerary_bytes_multiplied_bitwise
	mov	al,[rsi+rcx]
	and	al,bl
	mov	[rdi+rcx],al
	inc	rcx
	jmp	bitwise_multiply_supernumerary_bytes
      supernumerary_bytes_multiplied_bitwise:
	dec	rcx
	mov	rsi,[source_term]
	jmp	value_calculated

bitwise_inclusive_or_of_term_values:
; in:
;  rsi - source ExpressionTerm
;  rdi - destination ExpressionTerm
; out:
;  zf set if result is zero
; preserves: rsi, rdi
	call	set_up_bitwise_operation
	jc	zero_product
      inclusive_or_of_dwords:
	cmp	rcx,rdx
	je	performed_inclusive_or_of_dwords
	mov	eax,[rsi+rcx]
	or	eax,[rbx+rcx]
	mov	[rdi+rcx],eax
	add	rcx,4
	jmp	inclusive_or_of_dwords
      performed_inclusive_or_of_dwords:
	mov	edx,[rbx-4]
      inclusive_or_of_bytes:
	cmp	rcx,rdx
	je	performed_inclusive_or_of_bytes
	mov	al,[rsi+rcx]
	or	al,[rbx+rcx]
	mov	[rdi+rcx],al
	inc	rcx
	jmp	inclusive_or_of_bytes
      performed_inclusive_or_of_bytes:
	movsx	ebx,byte [rbx+rcx-1]
	sar	ebx,8
	mov	edx,[rsi-4]
	sub	rdx,rcx
	and	edx,not 11b
	add	rdx,rcx
      inclusive_or_of_supernumerary_dwords:
	cmp	rcx,rdx
	je	performed_inclusive_or_of_supernumerary_dwords
	mov	eax,[rsi+rcx]
	or	eax,ebx
	mov	[rdi+rcx],eax
	add	rcx,4
	jmp	inclusive_or_of_supernumerary_dwords
      performed_inclusive_or_of_supernumerary_dwords:
	mov	edx,[rsi-4]
      inclusive_or_of_supernumerary_bytes:
	cmp	rcx,rdx
	je	performed_inclusive_or_of_supernumerary_bytes
	mov	al,[rsi+rcx]
	or	al,bl
	mov	[rdi+rcx],al
	inc	rcx
	jmp	inclusive_or_of_supernumerary_bytes
      performed_inclusive_or_of_supernumerary_bytes:
	dec	rcx
	mov	rsi,[source_term]
	jmp	value_calculated

shift_term_value_left:
; in:
;  rdi - ExpressionTerm
;  dl:eax = number of bits
; out:
;  zf set if result is zero
; preserves: rsi, rdi
	mov	rbx,rax
	and	al,8-1
	mov	[bit_shift],al
	shrd	ebx,edx,3
	shr	dl,3
	mov	[shift_overflow],dl
	mov	[destination_term],rdi
	call	get_numeric_term_value
	mov	eax,[rdx]
      check_for_shifted_zero:
	test	rax,rax
	jz	shift_left_ok
	cmp	byte [rdx+4+rax-1],0
	jne	reserve_memory_for_shift_left
	dec	rax
	jmp	check_for_shifted_zero
      reserve_memory_for_shift_left:
	cmp	[shift_overflow],0
	jne	out_of_memory
	push	rsi
	mov	rsi,rdx
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
	mov	ecx,[rsi]
	add	ecx,ebx
	jc	out_of_memory
	add	ecx,5
	jc	out_of_memory
	lea	rdx,[value_workspace]
	call	reserve_workspace
	jnc	pointers_ready_for_shift_left
	mov	rdi,[destination_term]
	call	get_term_value
	mov	rsi,rdx
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
      pointers_ready_for_shift_left:
	add	rdi,4
	mov	rcx,rbx
	push	rcx
	xor	al,al
	rep	stosb
	mov	cl,[bit_shift]
	mov	edx,[rsi]
	add	rsi,4
	xor	ebx,ebx
      shift_bytes_left:
	cmp	rbx,rdx
	je	bytes_shifted_left
	mov	ah,[rsi+rbx]
	shl	eax,cl
	mov	[rdi+rbx],ah
	mov	al,[rsi+rbx]
	inc	rbx
	jmp	shift_bytes_left
      bytes_shifted_left:
	movsx	eax,byte [rsi+rbx-1]
	shl	eax,cl
	mov	[rdi+rbx],ah
	pop	rcx
	sub	rdi,rcx
	add	rcx,rbx
	pop	rsi
	jmp	value_calculated
      shift_left_ok:
	retn

shift_term_value_right:
; in:
;  rdi - ExpressionTerm
;  dl:eax = number of bits
; out:
;  zf set if result is zero
; preserves: rsi, rdi
	push	rsi
	mov	rbx,rax
	and	al,8-1
	mov	[bit_shift],al
	shrd	ebx,edx,3
	shr	dl,3
	jz	byte_shift_ok
	or	ebx,-1
      byte_shift_ok:
	mov	[destination_term],rdi
	call	get_numeric_term_value
	mov	rsi,rdx
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
	mov	ecx,[rsi]
	sub	rcx,rbx
	jnc	size_of_shift_result_estimated
	xor	ecx,ecx
      size_of_shift_result_estimated:
	add	rcx,5
	lea	rdx,[value_workspace]
	call	reserve_workspace
	jnc	pointers_ready_for_shift_right
	mov	rdi,[destination_term]
	call	get_term_value
	mov	rsi,rdx
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
      pointers_ready_for_shift_right:
	add	rdi,4
	mov	cl,[bit_shift]
	mov	edx,[rsi]
	sub	rdx,rbx
	jbe	value_dissipated
	lea	rsi,[rsi+4+rbx]
	xor	ebx,ebx
      shift_bytes_right:
	inc	rbx
	cmp	rbx,rdx
	je	bytes_shifted_right
	mov	ax,[rsi+rbx-1]
	shr	ax,cl
	mov	[rdi+rbx-1],al
	jmp	shift_bytes_right
      bytes_shifted_right:
	dec	rbx
	movsx	eax,byte [rsi+rbx]
	shr	eax,cl
	mov	[rdi+rbx],al
	mov	rcx,rbx
	pop	rsi
	jmp	value_calculated
      value_dissipated:
	mov	edx,[rsi]
	movsx	eax,byte [rsi+4+rdx-1]
	mov	[rdi],ah
	xor	ecx,ecx
	pop	rsi
	jmp	value_calculated

find_first_set_bit_in_term_value:
; in:
;  rsi - ExpressionTerm
; out:
;  zf set when value is zero
;  when zf = 0:
;   dl:eax = index of first set bit
; preserves: rsi, rdi
	xchg	rdi,rsi
	call	get_numeric_term_value
	xchg	rdi,rsi
	mov	rbx,rdx
	mov	edx,[rbx]
	and	edx,not 11b
	xor	ecx,ecx
	add	rbx,4
      find_first_set_bit_in_dwords:
	cmp	rcx,rdx
	je	no_set_bit_found_in_dwords
	bsf	eax,[rbx+rcx]
	jnz	first_set_bit_found
	add	rcx,4
	jmp	find_first_set_bit_in_dwords
      no_set_bit_found_in_dwords:
	mov	edx,[rbx-4]
      find_first_set_bit_in_bytes:
	cmp	rcx,rdx
	je	no_set_bit_found
	movzx	eax,byte [rbx+rcx]
	bsf	eax,eax
	jnz	first_set_bit_found
	inc	rcx
	jmp	find_first_set_bit_in_bytes
      no_set_bit_found:
	retn
      first_set_bit_found:
	xor	dl,dl
	shld	edx,ecx,3
	shl	ecx,3
	add	eax,ecx
	adc	dl,0
	inc	dh
	retn

find_last_set_bit_in_term_value:
; in:
;  rsi - ExpressionTerm
; out:
;  cf set when value is zero or negative
;  when cf = 0:
;   dl:eax = index of last set bit
; preserves: rsi, rdi
	xchg	rdi,rsi
	call	get_numeric_term_value
	xchg	rdi,rsi
	mov	rbx,rdx
	mov	edx,[rbx]
	add	rbx,4
	test	byte [rbx+rdx-1],80h
	jnz	last_set_bit_unreachable
	mov	rcx,rdx
	and	edx,11b
      find_last_set_bit_in_dwords:
	cmp	rcx,rdx
	je	find_last_set_bit_in_bytes
	sub	rcx,4
	bsr	eax,[rbx+rcx]
	jnz	last_set_bit_found
	jmp	find_last_set_bit_in_dwords
      find_last_set_bit_in_bytes:
	jrcxz	last_set_bit_unreachable
	dec	rcx
	movzx	eax,byte [rbx+rcx]
	bsr	eax,eax
	jnz	last_set_bit_found
	jmp	find_last_set_bit_in_bytes
      last_set_bit_unreachable:
	stc
	retn
      last_set_bit_found:
	xor	dl,dl
	shld	edx,ecx,3
	shl	ecx,3
	add	eax,ecx
	adc	dl,0
       ; clc
	retn

truncate_term_value:
; in:
;  rdi - ExpressionTerm
; preserves: rdi
	cmp	byte [rdi+ExpressionTerm.attributes],EXPR_FLOAT
	jne	get_numeric_term_value
	mov	[destination_term],rdi
	call	get_term_value
	mov	ecx,[rdx+FloatData.exponent]
	cmp	ecx,0
	jl	no_integer_part
	mov	rsi,rdx
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
	shr	ecx,5
	lea	rcx,[4+(rcx+1)*4]
	lea	rdx,[value_workspace]
	call	reserve_workspace
	jnc	pointers_ready_for_truncation
	mov	rdi,[destination_term]
	call	get_term_value
	mov	rsi,rdx
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
      pointers_ready_for_truncation:
	add	rdi,4
	mov	ecx,32*MANTISSA_SEGMENTS
	sub	ecx,[rsi+FloatData.exponent]
	jbe	integer_precision_loss
	dec	rcx
	mov	rdx,rcx
	and	ecx,11111b
	shr	edx,5
	neg	edx
	add	edx,MANTISSA_SEGMENTS
	mov	ebx,[rsi+FloatData.mantissa+(rdx-1)*4]
      extract_integer_bits:
	mov	rax,rbx
	dec	rdx
	jz	extract_highest_integer_bits
	mov	ebx,[rsi+FloatData.mantissa+(rdx-1)*4]
	shrd	eax,ebx,cl
	stosd
	jmp	extract_integer_bits
      extract_highest_integer_bits:
	shr	eax,cl
	stosd
      integer_part_ready:
	and	byte [rdi],0
	dec	rcx
	sar	rcx,3
	neg	rcx
	add	rcx,rdi
	mov	rdi,[destination_term]
	mov	[rdi+ExpressionTerm.attributes],EXPR_NUMBER + EXPRF_VALUE_IN_WORKSPACE
	mov	rdx,[value_position]
	mov	[rdi+ExpressionTerm.value],rdx
	sub	rcx,[value_workspace.memory_start]
	mov	[value_position],rcx
	sub	rcx,rdx
	sub	rcx,4
	add	rdx,[value_workspace.memory_start]
	mov	[rdx],ecx
	test	[rsi+FloatData.attributes],FLOAT_NEGATIVE
	jnz	negate_term_value
	retn
      integer_precision_loss:
	neg	ecx
	inc	rcx
	mov	rdx,rcx
	shr	ecx,5
	xor	eax,eax
	rep	stosd
	mov	rcx,rdx
	and	ecx,11111b
	mov	edx,MANTISSA_SEGMENTS-1
	mov	eax,[rsi+FloatData.mantissa+rdx*4]
	shl	eax,cl
	stosd
      extract_significant_bits:
	mov	eax,[rsi+FloatData.mantissa+(rdx-1)*4]
	mov	ebx,[rsi+FloatData.mantissa+rdx*4]
	shld	eax,ebx,cl
	stosd
	dec	rdx
	jnz	extract_significant_bits
	mov	eax,[rsi+FloatData.mantissa+rdx*4]
	neg	ecx
	and	ecx,11111b
	jnz	extract_highest_integer_bits
	xor	eax,eax
	jmp	integer_part_ready
      no_integer_part:
	lea	r10,[zero_value]
	mov	[rdi+ExpressionTerm.value],r10
	mov	[rdi+ExpressionTerm.attributes],EXPR_NUMBER
	retn

reverse_term_value_bytes:
; in:
;  rdi - ExpressionTerm
;  ebx = number of bytes
; preserves: rsi, rdi
	push	rsi
	mov	[destination_term],rdi
	call	get_numeric_term_value
	mov	rdi,[value_position]
	add	rdi,[value_workspace.memory_start]
	mov	rcx,rbx
	add	rcx,4
	lea	rdx,[value_workspace]
	call	reserve_workspace
	mov	rdi,[destination_term]
	call	get_term_value
	mov	[rdi+ExpressionTerm.attributes],EXPR_STRING + EXPRF_VALUE_IN_WORKSPACE
	mov	rsi,[value_position]
	mov	[rdi+ExpressionTerm.value],rsi
	lea	rax,[rsi+4+rbx]
	mov	[value_position],rax
	add	rsi,[value_workspace.memory_start]
	mov	[rsi],ebx
	xor	ecx,ecx
	test	rbx,rbx
	jz	reversed_bytes_ready
     store_reversed_bytes:
	cmp	ecx,[rdx]
	jae	extend_reversed_bytes
	mov	al,[rdx+4+rcx]
	mov	[rsi+4+rbx-1],al
	inc	rcx
	dec	rbx
	jnz	store_reversed_bytes
     reversed_bytes_ready:
	cmp	ecx,[rdx]
	jae	reversed_bytes_ok
	mov	al,[rdx+4+rcx]
	cbw
	mov	al,ah
	lea	rdi,[rdx+4+rcx]
	neg	ecx
	add	ecx,[rdx]
	repe	scasb
	je	reversed_bytes_ok
	lea	rdx,[_value_out_of_range]
	call	register_error
	jmp	reversed_bytes_ok
     extend_reversed_bytes:
	mov	al,[rdx+4+rcx-1]
	cbw
	mov	al,ah
	lea	rdi,[rsi+4]
	mov	rcx,rbx
	rep	stosb
     reversed_bytes_ok:
	mov	rdi,[destination_term]
	pop	rsi
	retn
