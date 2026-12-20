; Plain console messages. The interface is described in ../docs/diagnostics.md.
; console_vt.inc is an alternative that adds a terminal renderer. The text
; produced here is stable, since editors and scripts parse it.

display_string_data:
; in:
;  rdx - 32-bit length followed by string data
; preserves: rsi
	test	[trace_mode],TRACE_DISPLAY
	jnz	bypass_display_buffer
	cmp	[next_pass_needed],0
	jne	display_ok
	mov	ecx,[rdx]
	call	reserve_display_buffer
	mov	rbx,rsi
	mov	rsi,rdx
	lodsd
	mov	rcx,rax
	rep	movsb
    string_displayed:
	mov	rsi,rbx
    display_ok:
	retn
    bypass_display_buffer:
	mov	rbx,rsi
	mov	rsi,rdx
	lodsd
	mov	rcx,rax
	jrcxz	string_displayed
	call	display_string
	jmp	string_displayed
    reserve_display_buffer:
	mov	edi,[display_data_length]
	add	ecx,edi
	jc	out_of_memory
	add	rdi,[display_buffer]
	mov	[display_data_length],ecx
	cmp	ecx,[display_buffer_length]
	jbe	display_buffer_reserve_ok
	mov	rax,[display_buffer]
	sub	rdi,rax
	push	rdx
	call	grow_stack
	pop	rdx
	add	rdi,rax
	mov	[display_buffer],rax
	mov	[display_buffer_length],ecx
      display_buffer_reserve_ok:
	retn

display_single_byte_data:
; in:
;  rdx - 32-bit length followed by numeric data
; preserves: rsi
	test	[trace_mode],TRACE_DISPLAY
	jnz	byte_bypassing_display_buffer
	cmp	[next_pass_needed],0
	jne	display_ok
	mov	ecx,1
	call	reserve_display_buffer
	mov	ecx,1
	call	fit_value
	jc	byte_out_of_range
	retn
    byte_bypassing_display_buffer:
	lea	rdi,[displayed_byte]
	mov	ecx,1
	call	fit_value
	jc	byte_out_of_range
	mov	rbx,rsi
	mov	rsi,rdi
	mov	ecx,1
	call	display_string
	jmp	string_displayed
     byte_out_of_range:
	lea	rdx,[_value_out_of_range]
	call	register_error
	retn

show_display_data:
	test	[trace_mode],TRACE_DISPLAY
	jnz	display_line_feed
	mov	ecx,[display_data_length]
	jrcxz	display_data_shown
	mov	rsi,[display_buffer]
	call	display_string
      display_line_feed:
	lea	rsi,[_new_line]
	xor	ecx,ecx
	call	display_string
      display_data_shown:
	retn

show_errors:
	mov	rsi,[first_error]
    display_error:
	test	rsi,rsi
	jz	display_data_shown
	push	rsi
	mov	eax,[rsi+sizeof.Error+SourceContext.number_of_entries]
	test	rax,rax
	jz	display_error_message
	lea	rbx,[rsi+sizeof.Error+sizeof.SourceContext]
	dec	rax
	imul	eax,sizeof.SourceEntry
	lea	rax,[rbx+rax]
	mov	[last_source_entry],rax
	test	[trace_mode],TRACE_ERROR_STACK
	jnz	show_source_context
	and	[last_file_source_entry],0
    find_last_file_entry:
	cmp	[rax+SourceEntry.type],SOURCE_FILE
	je	last_file_entry_found
	cmp	rax,rbx
	je	show_source_context
	sub	rax,sizeof.SourceEntry
	jmp	find_last_file_entry
    last_file_entry_found:
	mov	[last_file_source_entry],rax
    show_source_context:
	push	rbx
	cmp	[rbx+SourceEntry.type],SOURCE_MEMORY
	je	display_memory_source
	cmp	[rbx+SourceEntry.type],SOURCE_MACRO
	jne	display_source_name
	lea	rsi,[_macro_source]
	test	[rbx+SourceEntry.flags],SRCF_PREPROCESSED
	jz	display_source_type
	lea	rsi,[_preprocessed_source]
      display_source_type:
	xor	ecx,ecx
	call	put_error_text
      display_source_name:
	mov	rsi,[rbx+SourceEntry.name]
	test	rsi,rsi
	jz	unnamed_source
	mov	ecx,[rbx+SourceEntry.name_length]
	cmp	ecx,-1
	je	display_source_symbol
	call	put_error_text
	jmp	display_line_number
      display_source_symbol:
	xchg	rbx,rsi
	call	show_symbol_name
	mov	rbx,rsi
	jmp	display_line_number
      unnamed_source:
	lea	rsi,[_unnamed_source]
	xor	ecx,ecx
	call	put_error_text
	jmp	display_line_number
      display_memory_source:
	lea	rsi,[_memory_source]
	xor	ecx,ecx
	call	put_error_text
      display_line_number:
	lea	rsi,[_line_number_prefix]
	xor	ecx,ecx
	call	put_error_text
	mov	eax,[rbx+SourceEntry.line_number]
	xor	edx,edx
	call	itoa
	call	put_error_text
	lea	rsi,[_line_number_suffix]
	xor	ecx,ecx
	call	put_error_text
	pop	rbx
	mov	rsi,[rsp]
	push	rbx
	cmp	[rbx+SourceEntry.line_number],0
	je	skip_line_content
	test	[trace_mode],TRACE_ERROR_STACK
	jnz	show_source_line
	cmp	rbx,[last_source_entry]
	je	last_source_entry_line_content
	cmp	rbx,[last_file_source_entry]
	je	show_source_line
      skip_line_content:
	lea	rsi,[_space]
      next_source_entry:
	pop	rbx
      find_next_source_entry:
	cmp	rbx,[last_source_entry]
	je	source_context_shown
	add	rbx,sizeof.SourceEntry
	test	[trace_mode],TRACE_ERROR_STACK
	jnz	show_source_entry
	test	[rbx+SourceEntry.flags],SRCF_PREPROCESSED
	jnz	find_next_source_entry
      show_source_entry:
	xor	ecx,ecx
	call	put_error_text
	jmp	show_source_context
      last_source_entry_line_content:
	test	[rsi+Error.flags],ERR_CUSTOM
	jnz	skip_line_content
      show_source_line:
	cmp	[rbx+SourceEntry.type],SOURCE_CALM
	je	show_calm_source
	lea	rsi,[_line_content_prefix]
	xor	ecx,ecx
	call	put_error_text
	call	show_line_content
	lea	rsi,[_new_line]
	jmp	next_source_entry
      show_calm_source:
	lea	rsi,[_calm_source]
	xor	ecx,ecx
	call	put_error_text
	lea	rsi,[_new_line]
	jmp	next_source_entry
      source_context_shown:
	lea	rsi,[_new_line]
	xor	ecx,ecx
	call	put_error_text
	cmp	[rbx+SourceEntry.type],SOURCE_CALM
	mov	rbx,[rsp]
	je	show_preprocessed_source
	test	[rbx+Error.flags],ERR_CUSTOM
	jnz	display_error_message
      show_preprocessed_source:
	cmp	[rbx+Error.preprocessed_length],0
	je	display_error_message
	lea	rsi,[_preprocessed_text_prefix]
	xor	ecx,ecx
	call	put_error_text
	mov	rsi,[rbx+Error.preprocessed_data]
	mov	ecx,[rbx+Error.preprocessed_length]
	call	show_preprocessed_line
	lea	rsi,[_new_line]
	xor	ecx,ecx
	call	put_error_text
    display_error_message:
	pop	rbx
	call	show_error_message
	mov	rsi,rbx
	call	flush_error_text
    next_error:
	mov	rsi,[rsi+Error.next]
	jmp	display_error

show_fatal_error:
; in:
;  rbx - ASCIIZ message
; note:
;  may be called before assembly_init, or after a failure in any routine
	lea	rsi,[_error_prefix]
	xor	ecx,ecx
	call	put_error_text
	mov	rsi,rbx
	xor	ecx,ecx
	call	put_error_text
	lea	rsi,[_message_suffix]
	xor	ecx,ecx
	call	put_error_text
flush_error_text:
; Write out the text gathered by put_error_text.
; preserves: rbx, rsi
	mov	ecx,[error_text_length]
	jrcxz	error_text_flushed
	and	[error_text_length],0
	push	rsi
	lea	rsi,[error_text]
	call	display_error_string
	pop	rsi
    error_text_flushed:
	retn
put_error_text:
; in:
;  rsi - text
;  ecx = length of text, zero when it is ASCIIZ
; preserves: rbx, rsi
	test	ecx,ecx
	jnz	error_text_measured
	dec	rcx
      measure_error_text:
	inc	rcx
	cmp	byte [rsi+rcx],0
	jne	measure_error_text
	jrcxz	error_text_flushed
      error_text_measured:
	mov	edi,[error_text_length]
	lea	rax,[rdi+rcx]
	cmp	rax,ERROR_TEXT_CAPACITY
	ja	error_text_overflow
	mov	[error_text_length],eax
	lea	rax,[error_text]
	add	rdi,rax
	mov	rax,rsi
	rep	movsb
	mov	rsi,rax
	retn
      error_text_overflow:
	push	rcx
	call	flush_error_text
	pop	rcx
	cmp	ecx,ERROR_TEXT_CAPACITY
	jbe	error_text_measured
	push	rsi
	call	display_error_string
	pop	rsi
	retn

show_error_message:
; in:
;  rbx - Error
; preserves: rbx
	lea	rsi,[_error_prefix]
	test	[rbx+Error.flags],ERR_CUSTOM
	jz	display_error_prefix
	lea	rsi,[_custom_error_prefix]
    display_error_prefix:
	xor	ecx,ecx
	call	put_error_text
	mov	rsi,[rbx+Error.message]
	test	[rbx+Error.flags],ERR_CUSTOM
	jz	format_error_message
	xor	ecx,ecx
	call	put_error_text
    finish_error_message:
	lea	rsi,[_message_suffix]
	xor	ecx,ecx
	call	put_error_text
	retn
    format_error_message:
	mov	rdx,rsi
      cut_error_message:
	lodsb
	test	al,al
	jz	show_error_message_segment
	cmp	al,'%'
	jne	cut_error_message
      show_error_message_segment:
	dec	rsi
	push	rsi
	xchg	rcx,rsi
	sub	rcx,rdx
	mov	rsi,rdx
	call	put_error_text
	pop	rsi
	lodsb
	test	al,al
	jz	finish_error_message
	lodsb
	cmp	al,'s'
	je	insert_string_into_error_message
	cmp	al,'i'
	jne	format_error_message
	push	rbx
	mov	rbx,[rbx+Error.symbol]
	mov	rbx,[rbx+SymbolTree_Leaf.branch]
	call	show_symbol_name
	pop	rbx
	jmp	format_error_message
      insert_string_into_error_message:
	push	rsi
	mov	rsi,[rbx+Error.symbol]
	xor	ecx,ecx
	call	put_error_text
	pop	rsi
	jmp	format_error_message

show_symbol_name:
; in:
;  rbx - SymbolTree_Foliage, may be null
; preserves: rsi
	push	rsi
	call	get_symbol_name
	test	ecx,ecx
	jz	symbol_name_shown
	call	put_error_text
      symbol_name_shown:
	pop	rsi
	retn

get_symbol_name:
; in:
;  rbx - SymbolTree_Foliage, may be null
; out:
;  rsi - name in temporary storage
;  ecx = length of name, zero when there is none
	xor	ecx,ecx
	test	rbx,rbx
	jz	symbol_name_composed
	mov	rdi,[identifier_workspace.memory_start]
	cmp	[rbx+SymbolTree_Foliage.name_kind],NAME_NUMERIC
	je	next_name_segment
      compose_symbol_name:
	mov	rcx,[rbx+SymbolTree_Foliage.name_length]
	lea	rdx,[identifier_workspace]
	mov	al,[rbx+SymbolTree_Foliage.name_kind]
	cmp	al,NAME_CASESENSITIVE
	je	name_segment_to_copy
	cmp	al,NAME_ABSTRACT
	je	name_segment_copied
	cmp	al,NAME_NUMERIC
	je	dot_label_name
	mov	al,'?'
	stosb
      name_segment_to_copy:
	push	rcx
	add	rcx,2
	call	reserve_workspace
	pop	rcx
	mov	rdx,[rbx+SymbolTree_Foliage.name_data]
      copy_name_segment:
	jrcxz	name_segment_copied
	dec	rcx
	mov	al,[rdx+rcx]
	stosb
	jmp	copy_name_segment
      dot_label_name:
	push	rsi
	mov	rsi,[rbx+SymbolTree_Foliage.name_data]
	xor	eax,eax
      read_dot_count:
	jrcxz	dot_count_read
	dec	rcx
	shl	eax,8
	mov	al,[rsi+rcx]
	jmp	read_dot_count
      dot_count_read:
	pop	rsi
	push	rax
	lea	rcx,[rax+2]
	call	reserve_workspace
	pop	rcx
	mov	al,'.'
	rep	stosb
      name_segment_copied:
	mov	rdx,[rbx+SymbolTree_Foliage.root]
	mov	rbx,[rdx+SymbolTree_Root.parent_branch]
	test	[rdx+SymbolTree_Root.flags],NAMESPACE_LOCAL or NAMESPACE_CALM
	jnz	mark_local_symbol_name
	test	rbx,rbx
	jz	symbol_name_ready
      next_name_segment:
	mov	al,'.'
	stosb
	jmp	compose_symbol_name
      mark_local_symbol_name:
	mov	al,':'
	stosb
	test	[rdx+SymbolTree_Root.flags],NAMESPACE_CALM
	jz	symbol_name_ready
	mov	rax,[rbx+SymbolTree_Foliage.name_data]
	mov	rbx,[rax+SymbolTree_Leaf.branch]
	test	rbx,rbx
	jnz	compose_symbol_name
      symbol_name_ready:
	mov	rbx,[identifier_workspace.memory_start]
	mov	rcx,rdi
	sub	rcx,rbx
	jz	symbol_name_composed
	mov	rsi,rbx
      reverse_composed_name:
	dec	rdi
	cmp	rbx,rdi
	jae	symbol_name_composed
	mov	al,[rbx]
	mov	r11b,[rdi]
	mov	[rdi],al
	mov	al,r11b
	mov	[rbx],al
	inc	rbx
	jmp	reverse_composed_name
      symbol_name_composed:
	retn

show_line_content:
; in:
;  rbx - SourceEntry
	cmp	[rbx+SourceEntry.type],SOURCE_MACRO
	je	show_line_from_macro
	mov	rsi,[rbx+SourceEntry.text]
	mov	r10d,[rbx+SourceEntry.line_offset]
	add	rsi,r10
	mov	ecx,[rbx+SourceEntry.number_of_attached_lines]
	inc	rcx
	mov	[number_of_lines],ecx
    show_token:
	mov	al,[rsi]
	test	al,al
	jz	line_content_shown
	cmp	al,0Ah
	je	line_content_shown
	cmp	al,1Ah
	je	show_name_token
	cmp	al,22h
	je	show_string_token
	cmp	al,27h
	je	show_string_token
	cmp	al,'\'
	jne	show_basic_token
	cmp	byte [rsi+1],0Ah
	jne	show_basic_token
	dec	[number_of_lines]
	jnz	show_attached_line
    show_basic_token:
	mov	ecx,1
	call	put_error_text
	inc	rsi
	jmp	show_token
    show_name_token:
	add	rsi,1+4
	mov	ecx,[rsi-4]
	call	put_error_text
	mov	r10d,[rsi-4]
	add	rsi,r10
	add	rsi,16
	jmp	show_token
    show_string_token:
	mov	rbx,rsi
	inc	rsi
	call	show_string_token_content
	lea	rsi,[rbx+1]
	lodsd
	add	rsi,rax
	jmp	show_token
    show_string_token_content:
	lea	rdi,[rsi+4]
	mov	ecx,[rsi]
    show_string_segment:
	push	rcx rdi
	lea	rsi,[_single_quote]
	mov	ecx,1
	call	put_error_text
	pop	rdi rcx
	jrcxz	show_end_quote
	mov	rdx,rcx
	mov	al,27h
	repne	scasb
	sub	rdx,rcx
	mov	rsi,rdi
	sub	rsi,rdx
	push	rcx rdi
	mov	rcx,rdx
	call	put_error_text
	pop	rdi rcx
	test	rcx,rcx
	jnz	show_string_segment
    show_end_quote:
	cmp	byte [rbx],27h
	je	string_token_shown
	lea	rsi,[_single_quote]
	mov	ecx,1
	call	put_error_text
    string_token_shown:
	retn
    show_attached_line:
	mov	ecx,1
	call	put_error_text
	lea	rbx,[rsi+2]
	lea	rsi,[_line_segment_prefix]
	xor	ecx,ecx
	call	put_error_text
	mov	rsi,rbx
	jmp	show_token
    show_line_from_macro:
	mov	rdx,[rbx+SourceEntry.text]
	mov	rsi,[rdx+ValueDefinition.value]
	mov	ecx,[rdx+ValueDefinition.value_length]
	mov	eax,[rbx+SourceEntry.line_offset]
	add	rsi,rax
	sub	rcx,rax
	jbe	line_content_shown
	call	show_preprocessed_line
    line_content_shown:
	retn

show_preprocessed_line:
; in:
;  rsi - preprocessed tokens
;  ecx = total length of preprocessed tokens
	lea	rax,[rsi+rcx]
	mov	[preprocessed_text_end],rax
    show_preprocessed_token:
	cmp	rsi,[preprocessed_text_end]
	jae	preprocessed_line_shown
	mov	al,[rsi]
	test	al,al
	jz	preprocessed_line_shown
	cmp	al,1Ah
	je	show_preprocessed_name_token
	cmp	al,22h
	je	show_preprocessed_string_token
	cmp	al,27h
	je	show_preprocessed_string_token
	cmp	al,30h
	je	show_internal_number
	cmp	al,40h
	je	show_context_token
	mov	ecx,1
	call	put_error_text
	inc	rsi
	jmp	show_preprocessed_token
    show_preprocessed_name_token:
	inc	rsi
	lodsq
	mov	rbx,rsi
	mov	rsi,rax
	lodsd
	mov	rcx,rax
	call	put_error_text
	mov	rsi,rbx
	jmp	show_preprocessed_token
    show_preprocessed_string_token:
	mov	rbx,rsi
	mov	rsi,[rsi+1]
	call	show_string_token_content
	lea	rsi,[rbx+1+8]
	jmp	show_preprocessed_token
    show_internal_number:
	inc	rsi
	mov	rdx,rsi
	push	rsi
	call	convert_number_back
	lea	rsi,[rdx+4]
	mov	ecx,[rdx]
	call	put_error_text
	pop	rsi
	mov	r10d,[rsi]
	add	rsi,r10
	add	rsi,4
	jmp	show_preprocessed_token
    show_context_token:
	add	rsi,1+sizeof.RecognitionContext
	jmp	show_preprocessed_token
    preprocessed_line_shown:
	retn

itoa:
; in:
;  edx:eax = unsigned number
; out:
;  rsi - temporary buffer containing decimal digits
;  ecx = length of string (number of digits)
	lea	rdi,[temporary_value+4]
	stosd
	mov	rax,rdx
	stosd
	lea	rdx,[temporary_value]
	mov	dword [rdx],8
	call	convert_number_back
	lea	rsi,[rdx+4]
	mov	ecx,[rdx]
	retn
