COND_NEGATED = 1			; only with COND_EVALUATE
COND_TRUE = 1				; only with COND_DETERMINED
COND_EVALUATE = 2
COND_DETERMINED = 4

get_condition_value:
; in:
;  rsi = pointer into preprocessed line or the last embedded line
; out:
;  rsi = pointer advanced past the processed line
;  al = logical value
	mov	rbx,[condition_stack_base]
	mov	[condition_stack],rbx
	mov	byte [rbx],COND_EVALUATE
    get_logical_value:
	call	peek_at_component
	cmp	al,'~'
	jne	negation_registered
	and	[current_component],0
	mov	rbx,[condition_stack]
	mov	al,[rbx]
	test	byte [rbx],COND_EVALUATE
	jz	get_logical_value
	xor	byte [rbx],COND_NEGATED
	jmp	get_logical_value
    negation_registered:
	call	parse_logical_value
	setnc	dh
	mov	dl,al
	jrcxz	get_logical_operator
	mov	rbx,[condition_stack]
	lea	rax,[rbx+rcx+1]
	cmp	rax,[condition_stack_end]
	jbe	condition_stack_ready
	push	rcx rdx
	mov	rcx,rax
	mov	rax,[condition_stack_base]
	sub	rcx,rax
	sub	rbx,rax
	call	grow_stack
	mov	[condition_stack_base],rax
	add	rbx,rax
	mov	[condition_stack],rbx
	add	rax,rcx
	mov	[condition_stack_end],rax
	pop	rdx rcx
    condition_stack_ready:
	xor	al,al
	test	byte [rbx],COND_EVALUATE
	jz	store_opening_parentheses
	or	al,COND_EVALUATE
    store_opening_parentheses:
	inc	rbx
	mov	[rbx],al
	loop	store_opening_parentheses
	mov	[condition_stack],rbx
	cmp	dx,'~'
	je	get_logical_value
    get_logical_operator:
	call	peek_at_component
	jc	end_of_logical_expression
	cmp	al,')'
	je	close_logical_subexpression
	cmp	al,'|'
	je	logical_or
	cmp	al,'&'
	jne	end_of_logical_expression
    logical_and:
	and	[current_component],0
	mov	rbx,[condition_stack]
	mov	al,[rbx]
	test	al,COND_EVALUATE
	jnz	evaluate_logical_and
	test	al,COND_DETERMINED
	jz	get_logical_value
	test	al,COND_TRUE
	jz	determined_false
	jmp	continue_evaluation
    evaluate_logical_and:
	test	al,COND_NEGATED
	jnz	evaluate_negated_logical_and
	call	evaluate_logical_value
	mov	rbx,[condition_stack]
	test	al,al
	jnz	continue_evaluation
    determined_false:
	mov	byte [rbx],COND_DETERMINED
	jmp	get_logical_value
    evaluate_negated_logical_and:
	call	evaluate_logical_value
	mov	rbx,[condition_stack]
	test	al,al
	jnz	determined_false
    continue_evaluation:
	mov	byte [rbx],COND_EVALUATE
	jmp	get_logical_value
    logical_or:
	and	[current_component],0
	mov	rbx,[condition_stack]
	mov	al,[rbx]
	test	al,COND_EVALUATE
	jnz	evaluate_logical_or
	test	al,COND_DETERMINED
	jz	get_logical_value
	test	al,COND_TRUE
	jnz	determined_true
	jmp	continue_evaluation
    evaluate_logical_or:
	test	al,COND_NEGATED
	jnz	evaluate_negated_logical_or
	call	evaluate_logical_value
	mov	rbx,[condition_stack]
	test	al,al
	jnz	determined_true
	jmp	continue_evaluation
    evaluate_negated_logical_or:
	call	evaluate_logical_value
	mov	rbx,[condition_stack]
	test	al,al
	jnz	continue_evaluation
    determined_true:
	mov	byte [rbx],COND_DETERMINED + COND_TRUE
	jmp	get_logical_value
    close_logical_subexpression:
	and	[current_component],0
	mov	rbx,[condition_stack]
	cmp	rbx,[condition_stack_base]
	je	excess_parenthesis
	mov	al,[rbx]
	dec	rbx
	mov	[condition_stack],rbx
	test	al,COND_DETERMINED
	jnz	subexpression_determined
	cmp	al,COND_EVALUATE + COND_NEGATED
	jne	get_logical_operator
	test	byte [rbx],COND_EVALUATE
	jz	get_logical_operator
	xor	byte [rbx],COND_NEGATED
	jmp	get_logical_operator
    subexpression_determined:
	test	al,COND_TRUE
	jnz	subexpression_determined_true
	lea	r10,[evaluated_false]
	mov	[comparator],r10
	jmp	get_logical_operator
    subexpression_determined_true:
	lea	r10,[evaluated_true]
	mov	[comparator],r10
	jmp	get_logical_operator
    end_of_logical_expression:
	mov	rbx,[condition_stack]
	cmp	rbx,[condition_stack_base]
	jne	missing_parenthesis
	mov	al,[rbx]
	test	al,COND_DETERMINED
	jnz	condition_determined
	test	al,COND_NEGATED
	jz	evaluate_logical_value
	call	evaluate_logical_value
	test	al,al
	setz	al
	retn
    condition_determined:
	and	al,COND_TRUE
	retn
    excess_parenthesis:
	lea	rdx,[_excess_closing_parenthesis]
	call	register_error
	jmp	unknown_condition
    missing_parenthesis:
	lea	rdx,[_missing_closing_parenthesis]
	call	register_error
    unknown_condition:
	xor	al,al
	retn

parse_logical_value:
; in:
;  rsi = pointer into preprocessed line or the last embedded line
; out:
;  [comparator] - evaluating routine
;  [expression_workspace.memory_start] - parsed argument sequences
;  [expression_end] - end of the parsed argument sequences
;  rsi = pointer advanced past the parsed value
;  al = special character that follows parsed value, zero if no more symbols in line
;  ecx = number of parentheses opened before the value that did not get closed
;  cf set if value was empty
	mov	rdi,[expression_workspace.memory_start]
	xor	eax,eax
	mov	[comparator],rax
	or	[leave_opening_parentheses],1
	call	parse_expression
	mov	[initial_parentheses],ecx
	mov	[expression_end],rdi
	call	peek_at_component
	jc	end_of_line
	cmp	al,'&'
	je	end_of_logical_value
	cmp	al,'|'
	je	end_of_logical_value
	cmp	al,'~'
	je	end_of_logical_value
	cmp	al,')'
	je	end_of_logical_value
	cmp	al,1Ah
	je	identify_comparator
	cmp	al,'='
	je	parse_equal
	cmp	al,'<'
	je	parse_less
	cmp	al,'>'
	je	parse_greater
	jmp	end_of_logical_value
    identify_comparator:
	test	rdx,rdx
	jz	end_of_logical_value
	cmp	[rdx+ValueDefinition.type],VALTYPE_NATIVE_COMPARATOR
	jne	end_of_logical_value
	and	[current_component],0
	mov	rax,[rdx+ValueDefinition.value]
	jmp	set_comparator
    parse_less:
	and	[current_component],0
	call	warp_to_next_symbol
	jc	parse_less_than
	test	rcx,rcx
	jnz	parse_less_than
	call	peek_at_component
	jc	parse_less_than
	cmp	al,'='
	je	parse_less_or_equal
	cmp	al,'>'
	je	parse_not_equal
    parse_less_than:
	lea	rax,[check_if_less]
	jmp	set_comparator
    parse_less_or_equal:
	and	[current_component],0
	lea	rax,[check_if_not_greater]
	jmp	set_comparator
    parse_not_equal:
	and	[current_component],0
	lea	rax,[check_if_not_equal]
	jmp	set_comparator
    parse_greater:
	and	[current_component],0
	call	warp_to_next_symbol
	jc	parse_greater_than
	test	rcx,rcx
	jnz	parse_greater_than
	call	peek_at_component
	jc	parse_greater_than
	cmp	al,'='
	je	parse_greater_or_equal
    parse_greater_than:
	lea	rax,[check_if_greater]
	jmp	set_comparator
    parse_greater_or_equal:
	and	[current_component],0
	lea	rax,[check_if_not_less]
	jmp	set_comparator
    parse_equal:
	and	[current_component],0
	lea	rax,[check_if_equal]
    set_comparator:
	mov	rdi,[expression_end]
	mov	[comparator],rax
	and	[leave_opening_parentheses],0
	call	parse_expression
	mov	[expression_end],rdi
	call	peek_at_component
	jnc	end_of_logical_value
    end_of_line:
	xor	al,al
    end_of_logical_value:
	mov	ecx,[initial_parentheses]
	cmp	[comparator],0
	jnz	logical_value_not_empty
	lea	r10,[check_if_not_zero]
	mov	[comparator],r10
	mov	rbx,[expression_workspace.memory_start]
	cmp	dword [rbx],0
	jne	logical_value_not_empty
	stc
	retn
    logical_value_not_empty:
	clc
	retn

evaluate_logical_value:
; in:
;  [comparator] - evaluating routine
;  [expression_workspace.memory_start] - parsed argument sequences
; out: al = logical value
; note: evaluates value prepared by previous call to parse_logical_value
; preserves: rsi
	push	rsi
	mov	rsi,[expression_workspace.memory_start]
	jmp	[comparator]
    evaluated_false:
	pop	rsi
	xor	al,al
	retn
    evaluated_true:
	pop	rsi
	mov	al,1
	retn

evaluate_stored_logical_value:
; in: rsi - pointer to evaluating routine followed by parsed argument sequences
; out: al = logical value
; preserves: rsi
	push	rsi
	lodsq
	jmp	rax

invalid_logical_value:
	lea	rdx,[_invalid_expression]
	call	register_error
	jmp	evaluated_false

check_if_equal:
	call	get_difference_signum
	test	al,al
	jz	evaluated_true
	jmp	evaluated_false
check_if_not_equal:
	call	get_difference_signum
	test	al,al
	jnz	evaluated_true
	jmp	evaluated_false
check_if_less:
	call	get_difference_signum
	cmp	al,0
	jl	evaluated_true
	jmp	evaluated_false
check_if_not_less:
	call	get_difference_signum
	cmp	al,0
	jnl	evaluated_true
	jmp	evaluated_false
check_if_greater:
	call	get_difference_signum
	cmp	al,0
	jg	evaluated_true
	jmp	evaluated_false
check_if_not_greater:
	call	get_difference_signum
	cmp	al,0
	jng	evaluated_true
	jmp	evaluated_false
    get_difference_signum:
	mov	rdi,[calculation_workspace.memory_start]
	call	calculate_parsed_expression
	jc	signum_error
	call	calculate_parsed_expression
	jc	signum_error
	lea	rsi,[subtraction_operator]
	call	calculate_parsed_expression
	call	pop_terms
	mov	rax,rdi
	jnc	check_difference_for_variable_terms
      signum_error:
	xor	al,al
	retn
      check_difference_for_variable_terms:
	add	rax,sizeof.ExpressionTerm
	cmp	[rax+ExpressionTerm.attributes],0
	je	difference_terms_ok
	cmp	[rax+ExpressionTerm.metadata],0
	je	check_difference_for_variable_terms
	lea	rdx,[_values_not_comparable]
	call	register_error
      difference_terms_ok:
	cmp	byte [rdi+ExpressionTerm.attributes],EXPR_FLOAT
	je	get_float_signum
	call	get_numeric_term_value
	mov	ecx,1
	call	fit_value
	js	signum_negative
	jc	signum_positive
	xor	al,al
	cmp	[rdi],al
	jne	signum_positive
	retn
      get_float_signum:
	call	get_term_value
	mov	rsi,rdx
	call	get_float_exponent
	jz	signum_zero
	test	[rsi+FloatData.attributes],FLOAT_NEGATIVE
	jnz	signum_negative
      signum_positive:
	mov	al,1
	retn
      signum_negative:
	or	al,-1
	retn
      signum_zero:
	xor	al,al
	retn

check_if_not_zero:
	mov	rdi,[calculation_workspace.memory_start]
	call	calculate_parsed_expression
	jc	evaluated_false
	call	pop_terms
	jc	evaluated_false
	cmp	byte [rdi+ExpressionTerm.attributes],EXPR_FLOAT
	je	check_if_not_zero_float
	call	get_numeric_term_value
	mov	ecx,1
	call	fit_value
	js	evaluated_true
	jc	evaluated_true
	cmp	byte [rdi],0
	jne	evaluated_true
    check_if_has_variable_terms:
	add	rdi,sizeof.ExpressionTerm
	cmp	[rdi+ExpressionTerm.attributes],0
	je	evaluated_false
	cmp	[rdi+ExpressionTerm.metadata],0
	je	check_if_has_variable_terms
	jmp	evaluated_true
    check_if_not_zero_float:
	call	get_term_value
	mov	rsi,rdx
	call	get_float_exponent
	jz	check_if_has_variable_terms
	jmp	evaluated_true

check_if_relative:
	mov	rdi,[calculation_workspace.memory_start]
	call	calculate_parsed_expression
	jc	evaluated_false
	call	calculate_parsed_expression
	jc	evaluated_false
	mov	rbx,rdi
	call	pop_terms
	jc	evaluated_false
	mov	rdx,rdi
	call	pop_terms
	jc	evaluated_false
	cmp	[rdx+sizeof.ExpressionTerm+ExpressionTerm.attributes],0
	je	check_difference_terms
	xchg	rdi,rdx
	cmp	[rdx+sizeof.ExpressionTerm+ExpressionTerm.attributes],0
	je	check_difference_terms
	lea	rsi,[subtraction_operator]
	mov	rdi,rbx
	call	calculate_parsed_expression
	call	pop_terms
	jc	evaluated_false
    check_difference_terms:
	add	rdi,sizeof.ExpressionTerm
	cmp	[rdi+ExpressionTerm.attributes],0
	je	evaluated_true
	cmp	[rdi+ExpressionTerm.metadata],0
	je	check_difference_terms
	jmp	evaluated_false
    undefined_condition:
	lea	rdx,[_invalid_value]
	call	register_error
	jmp	evaluated_false

check_if_type_equal:
	mov	rdi,[calculation_workspace.memory_start]
	call	calculate_parsed_expression
	jc	evaluated_false
	call	pop_terms
	jc	evaluated_false
	mov	eax,[rdi+ExpressionTerm.attributes]
	mov	[result_type],al
	call	calculate_parsed_expression
	jc	evaluated_false
	call	pop_terms
	jc	evaluated_false
	mov	eax,[rdi+ExpressionTerm.attributes]
	cmp	al,[result_type]
	je	evaluated_true
	jmp	evaluated_false

check_if_value_equal:
	mov	rdi,[calculation_workspace.memory_start]
	call	calculate_parsed_expression
	jc	evaluated_false
	mov	rbx,rdi
	call	pop_terms
	jc	evaluated_false
	mov	eax,[rdi+ExpressionTerm.attributes]
	mov	[result_type],al
	mov	rdi,rbx
	call	calculate_parsed_expression
	jc	evaluated_false
	mov	rbx,rdi
	call	pop_terms
	jc	evaluated_false
	mov	eax,[rdi+ExpressionTerm.attributes]
	cmp	al,[result_type]
	jne	evaluated_false
	cmp	al,EXPR_STRING
	jne	compare_values_numerically
	call	get_term_value
	mov	ecx,[rdx]
	call	pop_terms
	call	get_term_value
	cmp	ecx,[rdx]
	jne	evaluated_false
      compare_values_numerically:
	lea	rsi,[subtraction_operator]
	mov	rdi,rbx
	call	calculate_parsed_expression
	call	pop_terms
	jc	evaluated_false
	mov	rax,rdi
      check_if_terms_equal:
	add	rax,sizeof.ExpressionTerm
	cmp	[rax+ExpressionTerm.attributes],0
	je	check_if_constant_term_equal
	cmp	[rax+ExpressionTerm.metadata],0
	je	check_if_terms_equal
	jmp	evaluated_false
      check_if_constant_term_equal:
	cmp	byte [rdi+ExpressionTerm.attributes],EXPR_FLOAT
	je	check_if_float_equal
	call	get_numeric_term_value
	xor	ecx,ecx
	xor	edi,edi
	call	fit_value
	jc	evaluated_false
	jmp	evaluated_true
      check_if_float_equal:
	call	get_term_value
	mov	rsi,rdx
	call	get_float_exponent
	jnz	evaluated_false
	jmp	evaluated_true

check_if_defined:
	xor	ecx,ecx
	jmp	check_if_expression_defined
check_if_defined_earlier:
	mov	ecx,[current_pass]
    check_if_expression_defined:
	and	[outer_expression],0
	and	[defined_element],0
	lodsd
	test	rax,rax
	jnz	checked_expression_invalid
    check_expression_element:
	lodsd
	test	rax,rax
	jz	check_expression_end
	cmp	al,EXPR_SYMBOL
	je	check_if_subexpression_defined
	cmp	al,EXPR_SYMBOL_VALUE
	je	check_if_symbol_defined
	or	[defined_element],1
	add	rsi,8
	cmp	al,EXPR_NUMBER
	je	check_expression_element
	cmp	al,EXPR_STRING
	je	check_expression_element
	cmp	al,EXPR_FLOAT
	je	check_expression_element
	cmp	al,EXPR_OPERATOR
	je	check_expression_element
	cmp	al,EXPR_POLYNOMIAL
	je	check_expression_element
    checked_expression_invalid:
	jmp	invalid_logical_value
    check_expression_end:
	xor	esi,esi
	mov	r11,[outer_expression]
	mov	[outer_expression],rsi
	mov	rsi,r11
	test	rsi,rsi
	jnz	check_expression_element
	jrcxz	checked_expression_defined
	cmp	[defined_element],0
	je	checked_expression_invalid
    checked_expression_defined:
	jmp	evaluated_true
    check_if_symbol_defined:
	lodsq
	test	rax,rax
	jz	evaluated_false
	lodsq
	test	rax,rax
	jz	evaluated_false
    check_symbol_value:
	or	[defined_element],1
	jrcxz	check_expression_element
	test	[rax+ValueDefinition.flags],VAL_INTERNAL
	jnz	check_expression_element
	cmp	[rax+ValueDefinition.pass],ecx
	jne	evaluated_false
	jmp	check_expression_element
    check_if_subexpression_defined:
	mov	rbx,[rsi]
	test	rbx,rbx
	jz	evaluated_false
	add	rsi,8
	call	get_available_value
	mov	rax,rdx
	test	rax,rax
	jz	evaluated_false
	cmp	[rax+ValueDefinition.type],VALTYPE_SYMBOLIC
	jne	check_symbol_value
	mov	[outer_expression],rsi
	push	rcx
	call	get_subexpression
	pop	rcx
	jnc	invalid_logical_value
	jmp	check_expression_element
    get_subexpression:
	call	clear_line_embeddings
	xor	esi,esi
	xor	ecx,ecx
	call	embed_symbolic_value
	mov	rdi,[expression_workspace.memory_start]
	and	[leave_opening_parentheses],0
	call	parse_expression
	call	get_component
	mov	rsi,[expression_workspace.memory_start]
	retn

check_if_used:
	lodsd
	test	rax,rax
	jnz	invalid_logical_value
   check_if_expression_is_used_symbol:
	lodsd
	cmp	al,EXPR_SYMBOL
	je	check_for_indirect_symbol
	cmp	al,EXPR_SYMBOL_VALUE
	jne	invalid_logical_value
	lodsq
	mov	rbx,rax
	lodsq
   check_if_used_symbol:
	lodsd
	test	rax,rax
	jnz	invalid_logical_value
	test	rbx,rbx
	jz	evaluated_false
	mov	ecx,[rbx+SymbolTree_Leaf.last_use_pass]
	jrcxz	symbol_predicted_unused
	mov	eax,[current_pass]
	sub	rax,rcx
	jz	evaluated_true
	cmp	eax,1
	ja	symbol_predicted_unused
   symbol_predicted_used:
	or	[rbx+SymbolTree_Leaf.flags],SYM_USAGE_PREDICTED + SYM_PREDICTED_USED
	jmp	evaluated_true
   symbol_predicted_unused:
	mov	al,[rbx+SymbolTree_Leaf.flags]
	or	al,SYM_USAGE_PREDICTED
	and	al,not SYM_PREDICTED_USED
	mov	[rbx+SymbolTree_Leaf.flags],al
	jmp	evaluated_false
   check_for_indirect_symbol:
	lodsq
	mov	rbx,rax
	call	get_available_value
	test	rdx,rdx
	jz	check_if_used_symbol
	cmp	[rdx+ValueDefinition.type],VALTYPE_SYMBOLIC
	jne	check_if_used_symbol
	call	get_subexpression
	jnc	invalid_logical_value
	jmp	check_if_expression_is_used_symbol
