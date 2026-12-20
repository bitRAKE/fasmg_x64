; Error registry. The interface is described in ../docs/diagnostics.md.
; Errors are provisional until a pass ends without requesting another, so
; registration never prints or aborts. Presentation belongs to console.inc.

struct Error
	flags dd ?			 ; ERR_#
	message dq ?
	symbol dq ?
	preprocessed_data dq ?
	preprocessed_length dd ?
	position dd ?			 ; offset into preprocessed_data, -1 when unknown
	next dq ?			 ; pointer to another Error
      ; source SourceContext
ends

ERR_CUSTOM = 1

register_volatile_error:
; in:
;  rdx - 32-bit length followed by string data
;  rbx - data for message formatting (only relevant for non-custom messages that contain % character)
; out:
;  rdx - Error
; preserves: rax, rbx, rcx, rsi, rdi
	cmp	[next_pass_needed],0
	jne	error_ignored
	mov	r10d,[number_of_errors]
	cmp	r10d,[maximum_number_of_errors]
	jae	error_omitted
	push	rax rbx rcx rsi rdi
	or	[message_volatile],1
	jmp	get_error_line
register_delayed_error:
; in:
;  rdx - error message
;  rsi - SourceContext
;  rbx - data for message formatting (only relevant for non-custom messages that contain % character)
; out:
;  rdx - Error
; preserves: rax, rbx, rcx, rsi, rdi
	cmp	[next_pass_needed],0
	jne	error_ignored
	mov	r10d,[number_of_errors]
	cmp	r10d,[maximum_number_of_errors]
	jae	error_omitted
	push	rax rbx rcx rsi rdi
	and	[message_volatile],0
	and	[error_line_start],0
	and	[error_line_end],0
	and	[error_position],0
	jmp	add_error
register_error:
; in:
;  rdx - error message
;  rbx - data for message formatting (only relevant for non-custom messages that contain % character)
; out:
;  rdx - Error, null when error was not registered
; preserves: rax, rbx, rcx, rsi, rdi
	cmp	[next_pass_needed],0
	jne	error_ignored
	mov	r10d,[number_of_errors]
	cmp	r10d,[maximum_number_of_errors]
	jae	error_omitted
	push	rax rbx rcx rsi rdi
	and	[message_volatile],0
    get_error_line:
	mov	rax,[line_start]
	mov	[error_line_start],rax
	mov	rcx,[line_end]
	cmp	[number_of_line_embeddings],0
	je	error_line_end_ok
	mov	rax,[line_embeddings]
	mov	rcx,[rax+LineEmbedding.previous_end]
	mov	rsi,[rax+LineEmbedding.previous_pointer]
    error_line_end_ok:
	mov	[error_line_end],rcx
	mov	[error_position],rsi
	xor	esi,esi
    add_error:
	mov	[error_symbol],rbx
	mov	rbx,[last_error_link]
	cmp	[message_volatile],0
	jne	prepare_volatile_error
	test	rsi,rsi
	jnz	prepare_error
	mov	rsi,[source_context]
    prepare_error:
	mov	ecx,[rsi+SourceContext.number_of_entries]
	imul	ecx,sizeof.SourceEntry
	add	rcx,sizeof.SourceContext
	cmp	[rsi+rcx-sizeof.SourceEntry+SourceEntry.type],SOURCE_CALM
	jne	error_source_context_ready
	mov	eax,[calm_instruction_number]
	mov	[rsi+rcx-sizeof.SourceEntry+SourceEntry.line_number],eax
	call	error_calm_text
    error_source_context_ready:
	add	rcx,sizeof.Error
	add	rcx,[error_line_end]
	sub	rcx,[error_line_start]
	mov	rdi,rdx
	call	malloc
	mov	[rbx],rax
	mov	[rax+Error.message],rdi
	mov	rcx,[error_symbol]
	mov	[rax+Error.symbol],rcx
	xor	ecx,ecx
	mov	[rax+Error.flags],ecx
	mov	[rax+Error.next],rcx
	lea	rdi,[rax+sizeof.Error]
	push	rax
	call	clone_source_context
	pop	rdx
    store_preprocessed_data:
	lea	rax,[rdx+Error.next]
	mov	[last_error_link],rax
	inc	[number_of_errors]
	mov	[rdx+Error.preprocessed_data],rdi
	mov	rsi,[error_line_start]
	mov	rcx,[error_line_end]
	sub	rcx,rsi
	mov	[rdx+Error.preprocessed_length],ecx
	; Parsers usually keep their cursor in RSI. Evaluators do not, and
	; their pointers fall outside of the line.
	mov	rax,[error_position]
	sub	rax,rsi
	cmp	rax,rcx
	jbe	error_position_ok
	or	eax,-1
    error_position_ok:
	mov	[rdx+Error.position],eax
	rep	movsb
	pop	rdi rsi rcx rbx rax
	retn
    error_calm_text:
	mov	rax,[calm_preprocessed_source]
	mov	[error_line_start],rax
	mov	[error_line_end],rax
	test	rax,rax
	jz	error_calm_text_ready
	mov	rax,[preprocessing_workspace.memory_start]
	mov	r10d,[calm_preprocessed_source_offset]
	add	rax,r10
	add	[error_line_end],rax
	mov	[error_line_start],rax
    error_calm_text_ready:
	retn
    error_omitted:
	inc	[number_of_omitted_errors]
    error_ignored:
	xor	edx,edx
	retn
    prepare_volatile_error:
	mov	rsi,rdx
	mov	rax,[source_context]
	mov	ecx,[rax+SourceContext.number_of_entries]
	imul	ecx,sizeof.SourceEntry
	add	rcx,sizeof.SourceContext
	cmp	[rax+rcx-sizeof.SourceEntry+SourceEntry.type],SOURCE_CALM
	jne	volatile_error_source_context_ready
	mov	edx,[calm_instruction_number]
	mov	[rax+rcx-sizeof.SourceEntry+SourceEntry.line_number],edx
	call	error_calm_text
    volatile_error_source_context_ready:
	add	rcx,sizeof.Error
	add	rcx,[error_line_end]
	sub	rcx,[error_line_start]
	mov	rdi,rcx
	mov	r10d,[rsi]
	add	rcx,r10
	inc	rcx
	call	malloc
	add	rdi,rax
	mov	[rbx],rax
	mov	rdx,rax
	mov	[rdx+Error.message],rdi
	xor	eax,eax
	mov	[rdx+Error.next],rax
	mov	[rdx+Error.flags],eax
	lodsd
	mov	rcx,rax
	rep	movsb
	xor	al,al
	stosb
	mov	rsi,[source_context]
	lea	rdi,[rdx+sizeof.Error]
	push	rdx
	call	clone_source_context
	pop	rdx
	jmp	store_preprocessed_data

discard_errors:
; Also prepares an empty registry. Call before every pass.
	lea	rax,[first_error]
	mov	[last_error_link],rax
	xor	eax,eax
	mov	[number_of_errors],eax
	mov	[number_of_omitted_errors],eax
	mov	rax,[first_error]
	test	rax,rax
	jnz	discard_error
	retn
    discard_error:
	add	rax,sizeof.Error
	call	release_source_context
	sub	rax,sizeof.Error
	mov	rbx,[rax+Error.next]
	call	mfree
	mov	rax,rbx
	test	rax,rax
	jnz	discard_error
	mov	[first_error],rax
	retn
