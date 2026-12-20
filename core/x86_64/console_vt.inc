
; Console messages with a renderer for terminals, an alternative to
; console.inc. The interface is described in ../docs/diagnostics.md.
; The plain renderer stays in place for redirected output.

namespace plain
	include 'console.inc'
end namespace

display_string_data = plain.display_string_data
display_single_byte_data = plain.display_single_byte_data
show_display_data = plain.show_display_data
itoa = plain.itoa

; A line is walked once for every mode. All of the walks count columns in the
; same way, so marks stay aligned without a copy of the line.
PAINT_TEXT = 0			; write columns within the window
PAINT_MARKS = 1			; write carets below marked tokens
PAINT_MEASURE = 2		; find the column of first marked token
PAINT_HASH = 3			; compute digest of visible text

TEXT_SOURCE = 0			; tokenized source
TEXT_PROCESSED = 1		; preprocessed tokens

MAXIMUM_WHOLE_STACK = 9
LEADING_FRAMES = 4
TRAILING_FRAMES = 4
MAXIMUM_ATTACHED_LINES = 8
MINIMUM_WINDOW = 24

show_errors:
	mov	rbx,[first_error]
	test	rbx,rbx
	jz	plain.show_errors
	call	terminal_open
	jc	plain.show_errors
    show_next_error:
	mov	[shown_error],rbx
	call	paint_error
	call	flush_paint
	mov	rbx,[shown_error]
	mov	rbx,[rbx+Error.next]
	test	rbx,rbx
	jnz	show_next_error
	mov	eax,[number_of_omitted_errors]
	test	eax,eax
	jz	finish_terminal_output
	call	paint_number
	lea	rsi,[_vt_omitted_errors]
	mov	dl,STYLE_NORMAL
	call	put_label
	call	end_row
    finish_terminal_output:
	mov	dl,STYLE_NORMAL
	call	select_style
	call	flush_paint
	jmp	terminal_close

show_fatal_error:
; in:
;  rbx - ASCIIZ message
	call	terminal_open
	jc	plain.show_fatal_error
	lea	rsi,[_vt_error]
	call	paint_severity
	mov	rsi,rbx
	mov	dl,STYLE_MESSAGE
	call	put_label
	call	end_row
	mov	rdx,rbx
	call	find_message_details
	jz	finish_terminal_output
	push	rsi
	mov	[gutter_width],1
	call	begin_note
	lea	rsi,[_vt_help]
	mov	dl,STYLE_HELP
	call	put_label
	pop	rsi
	mov	dl,STYLE_NORMAL
	call	put_label
	call	end_row
	jmp	finish_terminal_output

paint_error:
; in:
;  rbx - Error
	xor	eax,eax
	mov	[processed_shown],al
	mov	[blank_pending],al
	mov	[number_of_hidden_frames],eax
	mov	[frame_index],eax
	mov	[gutter_width],1
	lea	rsi,[_vt_error]
	test	[rbx+Error.flags],ERR_CUSTOM
	jz	paint_headline
	lea	rsi,[_vt_custom_error]
      paint_headline:
	call	paint_severity
	call	paint_error_message
	call	end_row
	mov	rbx,[shown_error]
	mov	eax,[rbx+sizeof.Error+SourceContext.number_of_entries]
	test	eax,eax
	jnz	paint_source_context
	jmp	end_row
    paint_source_context:
	add	rbx,sizeof.Error+sizeof.SourceContext
	mov	[first_source_entry],rbx
	dec	eax
	imul	eax,sizeof.SourceEntry
	add	rax,rbx
	mov	[last_source_entry],rax
	and	[last_file_source_entry],0
      find_file_entry:
	cmp	[rax+SourceEntry.type],SOURCE_FILE
	je	file_entry_found
	sub	rax,sizeof.SourceEntry
	cmp	rax,rbx
	jae	find_file_entry
	jmp	survey_frames
      file_entry_found:
	mov	[last_file_source_entry],rax
      survey_frames:
	and	[number_of_frames],0
      survey_next_frame:
	call	is_frame_visible
	jz	frame_surveyed
	inc	[number_of_frames]
	call	has_frame_content
	jz	frame_surveyed
	mov	eax,[rbx+SourceEntry.line_number]
	add	eax,[rbx+SourceEntry.number_of_attached_lines]
	mov	ecx,10
	xor	r8d,r8d
	count_digits:
	inc	r8d
	xor	edx,edx
	div	ecx
	test	eax,eax
	jnz	count_digits
	cmp	r8d,[gutter_width]
	jbe	frame_surveyed
	mov	[gutter_width],r8d
      frame_surveyed:
	add	rbx,sizeof.SourceEntry
	cmp	rbx,[last_source_entry]
	jbe	survey_next_frame

	mov	rbx,[first_source_entry]
      paint_next_frame:
	mov	[shown_entry],rbx
	call	is_frame_visible
	jz	frame_finished
	mov	ecx,[frame_index]
	inc	[frame_index]
	test	[trace_mode],TRACE_ERROR_STACK
	jnz	frame_selected
	mov	eax,[number_of_frames]
	cmp	eax,MAXIMUM_WHOLE_STACK
	jbe	frame_selected
	cmp	ecx,LEADING_FRAMES
	jb	frame_selected
	sub	eax,TRAILING_FRAMES
	cmp	ecx,eax
	jae	frame_selected
	call	has_frame_content
	jnz	frame_selected
	inc	[number_of_hidden_frames]
	jmp	frame_finished
      frame_selected:
	call	paint_hidden_frames
	call	paint_frame
	mov	rbx,[shown_entry]
	call	has_frame_content
	jz	frame_finished
	call	paint_frame_content
      frame_finished:
	mov	rbx,[shown_entry]
	add	rbx,sizeof.SourceEntry
	cmp	rbx,[last_source_entry]
	jbe	paint_next_frame

	mov	rbx,[shown_error]
	call	is_processed_line_relevant
	jz	processed_line_finished
	cmp	[processed_shown],0
	jne	processed_line_finished
	call	begin_note
	lea	rsi,[_vt_processed]
	mov	dl,STYLE_NORMAL
	call	put_label
	call	end_row
	call	paint_blank_row
	call	measure_processed_line
	call	begin_bar
	mov	al,PAINT_TEXT
	call	start_walk
	call	walk_processed_line
	call	end_row
	call	paint_marks
      processed_line_finished:
	mov	rbx,[shown_error]
	test	[rbx+Error.flags],ERR_CUSTOM
	jnz	error_painted
	mov	rdx,[rbx+Error.message]
	call	find_message_details
	jz	error_painted
	push	rsi
	call	begin_note
	lea	rsi,[_vt_help]
	mov	dl,STYLE_HELP
	call	put_label
	pop	rsi
	mov	dl,STYLE_NORMAL
	call	put_label
	call	end_row
      error_painted:
	jmp	end_row

find_message_details:
; in:
;  rdx - message
; out:
;  rsi - ASCIIZ hint, null and zf set when there is none
;  cl = MARK_#
	lea	rax,[message_details]
	mov	cl,MARK_ARGUMENT
      find_message:
	mov	rsi,[rax]
	test	rsi,rsi
	jz	message_details_found
	add	rax,8+8+1
	cmp	rsi,rdx
	jne	find_message
	mov	cl,[rax-1]
	mov	rsi,[rax-1-8]
	test	rsi,rsi
      message_details_found:
	retn

is_frame_visible:
; in:
;  rbx - SourceEntry
; out:
;  zf set when entry should be skipped
; preserves: rbx
	test	[trace_mode],TRACE_ERROR_STACK
	jnz	frame_visibility_known
	cmp	rbx,[first_source_entry]
	je	visible_frame
	test	[rbx+SourceEntry.flags],SRCF_PREPROCESSED
	setz	al
	test	al,al
	retn
      visible_frame:
	or	al,1
      frame_visibility_known:
	retn

has_frame_content:
; in:
;  rbx - SourceEntry
; out:
;  zf set when there is no line to show
; preserves: rbx, rcx
	cmp	[rbx+SourceEntry.type],SOURCE_CALM
	je	frame_content_known
	cmp	[rbx+SourceEntry.line_number],0
	je	frame_content_known
	test	[trace_mode],TRACE_ERROR_STACK
	jnz	frame_content_known
	; The text of a custom error takes the place of the line with ERR,
	; even when that line is directly in a file.
	cmp	rbx,[last_source_entry]
	je	last_frame_content
	cmp	rbx,[last_file_source_entry]
	jne	frame_without_content
	or	al,1
	retn
      last_frame_content:
	mov	rax,[shown_error]
	test	[rax+Error.flags],ERR_CUSTOM
	jnz	frame_without_content
      frame_with_content:
	or	al,1
      frame_content_known:
	retn
      frame_without_content:
	xor	eax,eax
	retn

is_processed_line_relevant:
; in:
;  rbx - Error
; out:
;  zf set when preprocessed line should not be shown
; preserves: rbx
	cmp	[rbx+Error.preprocessed_length],0
	je	processed_line_relevance_known
	mov	rax,[last_source_entry]
	cmp	[rax+SourceEntry.type],SOURCE_CALM
	je	frame_with_content
	test	[rbx+Error.flags],ERR_CUSTOM
	jnz	frame_without_content
	or	al,1
      processed_line_relevance_known:
	retn

paint_hidden_frames:
	mov	eax,[number_of_hidden_frames]
	test	eax,eax
	jz	hidden_frames_painted
	and	[number_of_hidden_frames],0
	push	rax
	call	begin_note
	pop	rax
	call	paint_number
	lea	rsi,[_vt_hidden_frames]
	mov	dl,STYLE_NORMAL
	call	put_label
	jmp	end_row
      hidden_frames_painted:
	retn

paint_frame:
; Write a row with the location of [shown_entry].
	mov	rbx,[shown_entry]
	mov	rax,[last_file_source_entry]
	test	rax,rax
	jnz	primary_frame_known
	mov	rax,[first_source_entry]
      primary_frame_known:
	cmp	rax,rbx
	jne	secondary_frame
	call	settle_blank_row
	mov	rbx,[shown_entry]
	mov	ecx,[gutter_width]
	call	put_spaces
	lea	rsi,[_vt_arrow]
	mov	dl,STYLE_GUTTER
	call	put_label
	cmp	[rbx+SourceEntry.type],SOURCE_FILE
	je	paint_file_location
	jmp	paint_frame_type
      secondary_frame:
	call	begin_note
	mov	rbx,[shown_entry]
	lea	rsi,[_vt_included_from]
	cmp	[rbx+SourceEntry.type],SOURCE_FILE
	jne	paint_frame_type
	mov	dl,STYLE_NORMAL
	call	put_label
      paint_file_location:
	mov	dl,STYLE_LOCATION
	call	paint_frame_name
	lea	rsi,[_vt_colon]
	mov	ecx,1
	mov	dl,STYLE_LOCATION
	call	put_label_portion
	mov	eax,[rbx+SourceEntry.line_number]
	mov	dl,STYLE_LOCATION
	call	paint_styled_number
	jmp	end_row
      paint_frame_type:
	lea	rsi,[_vt_in_eval]
	cmp	[rbx+SourceEntry.type],SOURCE_MEMORY
	je	frame_type_selected
	lea	rsi,[_vt_in_calm]
	cmp	[rbx+SourceEntry.type],SOURCE_CALM
	je	frame_type_selected
	lea	rsi,[_vt_in_macro]
	test	[rbx+SourceEntry.flags],SRCF_PREPROCESSED
	jz	frame_type_selected
	lea	rsi,[_vt_in_assemble]
      frame_type_selected:
	mov	dl,STYLE_NORMAL
	call	put_label
	cmp	[rbx+SourceEntry.type],SOURCE_MEMORY
	je	paint_frame_line_number
	mov	dl,STYLE_LOCATION
	call	paint_frame_name
      paint_frame_line_number:
	lea	rsi,[_line_number_prefix]
	mov	dl,STYLE_NORMAL
	call	put_label
	mov	eax,[rbx+SourceEntry.line_number]
	call	paint_number
	lea	rsi,[_line_number_suffix]
	mov	dl,STYLE_NORMAL
	call	put_label
	jmp	end_row

paint_frame_name:
; in:
;  rbx - SourceEntry
;  dl = STYLE_#
; preserves: rbx
	mov	rsi,[rbx+SourceEntry.name]
	test	rsi,rsi
	jz	unnamed_frame
	mov	ecx,[rbx+SourceEntry.name_length]
	cmp	ecx,-1
	je	paint_frame_symbol
	test	ecx,ecx
	jnz	paint_name
	call	measure_string
	jmp	paint_name
      unnamed_frame:
	lea	rsi,[_unnamed_source]
	mov	ecx,1
	jmp	paint_name
      paint_frame_symbol:
	push	rbx
	mov	rbx,rsi
	call	paint_symbol_name
	pop	rbx
	retn

paint_symbol_name:
; in:
;  rbx - SymbolTree_Foliage, may be null
;  dl = STYLE_#
	push	rdx
	call	plain.get_symbol_name
	pop	rdx
	test	ecx,ecx
	jnz	paint_name
	retn
paint_name:
; Write external text of any length, replacing control characters.
; in:
;  rsi - text
;  ecx = length of text
;  dl = STYLE_#
; preserves: rbx
	push	rcx rdx
	xor	eax,eax
	mov	[window_first],eax
	mov	[window_last],-1
	mov	al,PAINT_TEXT
	call	start_walk
	pop	rdx rcx
	jmp	paint_text

measure_string:
; in: rsi - ASCIIZ string
; out: ecx = length
	or	rcx,-1
      measure_string_character:
	inc	rcx
	cmp	byte [rsi+rcx],0
	jne	measure_string_character
	retn

paint_error_message:
; in:
;  rbx - Error
	mov	rsi,[rbx+Error.message]
	test	[rbx+Error.flags],ERR_CUSTOM
	jnz	paint_custom_message
      paint_message_segment:
	mov	rcx,rsi
      cut_message:
	mov	al,[rcx]
	test	al,al
	jz	message_segment_cut
	cmp	al,'%'
	je	message_segment_cut
	inc	rcx
	jmp	cut_message
      message_segment_cut:
	push	rcx
	sub	rcx,rsi
	mov	dl,STYLE_MESSAGE
	call	put_label_portion
	pop	rsi
	lodsb
	test	al,al
	jz	message_painted
	lodsb
	push	rsi
	mov	rbx,[shown_error]
	mov	rsi,[rbx+Error.symbol]
	mov	dl,STYLE_MESSAGE
	cmp	al,'s'
	je	insert_string_into_message
	mov	rbx,[rsi+SymbolTree_Leaf.branch]
	call	paint_symbol_name
	pop	rsi
	jmp	paint_message_segment
      insert_string_into_message:
	call	measure_string
	call	paint_name
	pop	rsi
	jmp	paint_message_segment
      paint_custom_message:
	; The text may have several lines.
	mov	rcx,rsi
      cut_custom_message:
	mov	al,[rcx]
	test	al,al
	jz	custom_message_cut
	cmp	al,0Dh
	je	custom_message_cut
	cmp	al,0Ah
	je	custom_message_cut
	inc	rcx
	jmp	cut_custom_message
      custom_message_cut:
	push	rcx
	sub	rcx,rsi
	mov	dl,STYLE_MESSAGE
	call	paint_name
	pop	rsi
      custom_message_line_end:
	lodsb
	test	al,al
	jz	message_painted
	cmp	al,0Ah
	jne	skip_message_cr
	cmp	byte [rsi],0
	je	message_painted
	call	end_row
	jmp	paint_custom_message
      skip_message_cr:
	cmp	byte [rsi],0Ah
	je	custom_message_line_end
	cmp	byte [rsi],0
	je	message_painted
	call	end_row
	jmp	paint_custom_message
      message_painted:
	retn

paint_frame_content:
; Write the source line of [shown_entry] with marks when they are known.
	mov	rbx,[shown_entry]
	call	locate_frame_text
	mov	[mark_column],-1
	call	choose_window

	; When preprocessing changed nothing, the marks may go directly
	; below the source and there is no need to repeat the line.
	cmp	[processed_shown],0
	jne	paint_line_content
	mov	rbx,[shown_entry]
	cmp	[rbx+SourceEntry.number_of_attached_lines],0
	jne	paint_line_content
	mov	rax,[last_source_entry]
	cmp	rax,rbx
	je	compare_with_processed_line
	cmp	[rax+SourceEntry.type],SOURCE_CALM
	jne	paint_line_content
      compare_with_processed_line:
	mov	rbx,[shown_error]
	call	is_processed_line_relevant
	jz	paint_line_content
	mov	al,PAINT_HASH
	call	start_walk
	call	walk_frame_text
	push	[text_hash]
	mov	al,PAINT_HASH
	call	start_walk
	call	walk_processed_line
	pop	rax
	cmp	rax,[text_hash]
	jne	paint_line_content
	or	[processed_shown],1
	call	measure_processed_line

      paint_line_content:
	call	paint_blank_row
	mov	rbx,[shown_entry]
	mov	eax,[rbx+SourceEntry.line_number]
	call	begin_numbered_bar
	mov	al,PAINT_TEXT
	call	start_walk
	call	walk_frame_text
	call	end_row
	mov	rbx,[shown_entry]
	mov	ecx,[rbx+SourceEntry.number_of_attached_lines]
	jrcxz	content_painted
	cmp	[text_format],TEXT_SOURCE
	jne	content_painted
	xor	edx,edx
      paint_attached_line:
	inc	edx
	push	rcx rdx
	call	skip_source_line
	pop	rdx
	push	rdx
	cmp	edx,MAXIMUM_ATTACHED_LINES
	je	cut_attached_lines
	mov	rbx,[shown_entry]
	mov	eax,[rbx+SourceEntry.line_number]
	add	eax,edx
	call	begin_numbered_bar
	mov	al,PAINT_TEXT
	call	start_walk
	call	walk_frame_text
	call	end_row
	pop	rdx rcx
	dec	ecx
	jnz	paint_attached_line
	jmp	content_painted
      cut_attached_lines:
	pop	rdx rcx
	call	begin_bar
	lea	rsi,[_vt_more_lines]
	mov	dl,STYLE_GUTTER
	call	put_label
	call	end_row
      content_painted:
	cmp	[mark_column],-1
	jne	paint_marks
	or	[blank_pending],1
	retn

paint_marks:
; Write carets below a line, in the same window.
	cmp	[mark_column],-1
	je	marks_painted
	call	begin_bar
	mov	al,PAINT_MARKS
	call	start_walk
	call	walk_processed_line
	call	end_row
      marks_painted:
	retn

measure_processed_line:
; Select tokens to mark and a window around the first of them.
	mov	rbx,[shown_error]
	xor	eax,eax
	mov	[mark_symbol],rax
	mov	[mark_start],rax
	mov	[mark_end],rax
	mov	[mark_column],-1
	test	[rbx+Error.flags],ERR_CUSTOM
	jnz	choose_window
	mov	rsi,[rbx+Error.message]
      find_symbol_in_message:
	lodsb
	test	al,al
	jz	mark_position
	cmp	al,'%'
	jne	find_symbol_in_message
	cmp	byte [rsi],'i'
	jne	mark_position
	mov	rax,[rbx+Error.symbol]
	mov	rax,[rax+SymbolTree_Leaf.branch]
	test	rax,rax
	jz	mark_position
	assert	NAME_CASESENSITIVE < NAME_NUMERIC & NAME_CASEINSENSITIVE < NAME_NUMERIC
	cmp	[rax+SymbolTree_Foliage.name_kind],NAME_NUMERIC
	jae	mark_position
	mov	[mark_symbol],rax
	mov	al,PAINT_MEASURE
	call	start_walk
	call	walk_processed_line
	cmp	[mark_column],-1
	jne	choose_window
	and	[mark_symbol],0
	mov	rbx,[shown_error]
      mark_position:
	call	locate_mark
	cmp	[mark_start],0
	je	choose_window
	mov	al,PAINT_MEASURE
	call	start_walk
	call	walk_processed_line
	jmp	choose_window

locate_mark:
; Convert position of a parser to a range of tokens.
; in:
;  rbx - Error
; out:
;  [mark_start], [mark_end] - range to mark, a place when both are equal
; note:
;  The position is the end of what has been read, which is usually past the
;  source of trouble and sometimes past the following comma. Mark the whole
;  argument which ended there, since that much is certain.
	mov	rdx,[rbx+Error.message]
	call	find_message_details
	mov	[mark_class],cl
	mov	rsi,[rbx+Error.preprocessed_data]
	mov	ecx,[rbx+Error.preprocessed_length]
	lea	rax,[rsi+rcx]
	mov	[processed_end],rax
	mov	eax,[rbx+Error.position]
	cmp	[mark_class],MARK_NAME
	je	scan_for_mark
	cmp	eax,-1
	je	mark_located
	add	rax,rsi
	cmp	[mark_class],MARK_PLACE
	je	mark_place
	mov	[processed_end],rax
      scan_for_mark:
	; R8, R9 - instruction name, R10, R11 - current argument
	; RDX, RCX - argument before the most recent comma, RBX = depth
	xor	r8d,r8d
	xor	r9d,r9d
	xor	r10d,r10d
	xor	r11d,r11d
	xor	edx,edx
	xor	ecx,ecx
	xor	ebx,ebx
      scan_token:
	cmp	rsi,[processed_end]
	jae	tokens_scanned
	mov	al,[rsi]
	lea	rdi,[rsi+1]
	test	al,al
	jz	tokens_scanned
	cmp	al,20h
	je	scan_next_token
	cmp	al,40h
	je	scan_context
	cmp	al,1Ah
	je	scan_name
	cmp	al,22h
	je	scan_string
	cmp	al,27h
	je	scan_string
	cmp	al,30h
	je	scan_number
	cmp	al,','
	je	scan_comma
	cmp	al,':'
	je	scan_colon
	cmp	al,'('
	je	scan_opening
	cmp	al,')'
	jne	scan_argument
	dec	ebx
	jmp	scan_argument
      scan_opening:
	inc	ebx
	jmp	scan_argument
      scan_colon:
	; With nothing but a name before it, this is a label.
	test	r10,r10
	jnz	scan_argument
	cmp	[mark_class],MARK_LINE
	je	scan_argument
	xor	r8d,r8d
	jmp	scan_next_token
      scan_comma:
	test	ebx,ebx
	jnz	scan_argument
	mov	rdx,r10
	mov	rcx,r11
	xor	r10d,r10d
	jmp	scan_next_token
      scan_context:
	add	rdi,sizeof.RecognitionContext
	jmp	scan_next_token
      scan_number:
	mov	eax,[rsi+1]
	lea	rdi,[rdi+4+rax]
	jmp	scan_argument
      scan_string:
	add	rdi,8
	jmp	scan_argument
      scan_name:
	add	rdi,8
	test	r8,r8
	jnz	scan_argument
	mov	r8,rsi
	mov	r9,rdi
	jmp	scan_next_token
      scan_argument:
	test	r10,r10
	jnz	argument_started
	mov	r10,rsi
      argument_started:
	mov	r11,rdi
      scan_next_token:
	mov	rsi,rdi
	jmp	scan_token
      tokens_scanned:
	cmp	[mark_class],MARK_NAME
	je	mark_name
	test	r10,r10
	jnz	argument_found
	mov	r10,rdx
	mov	r11,rcx
	test	r10,r10
	jnz	argument_found
      mark_name:
	mov	r10,r8
	mov	r11,r9
      argument_found:
	cmp	[mark_class],MARK_LINE
	jne	store_mark
	test	r8,r8
	cmovnz	r10,r8
      store_mark:
	mov	[mark_start],r10
	mov	[mark_end],r11
      mark_located:
	retn
      mark_place:
	mov	[mark_start],rax
	mov	[mark_end],rax
	retn

choose_window:
; Select columns to show, so that the first mark is among them.
	mov	ecx,[terminal_columns]
	sub	ecx,[gutter_width]
	sub	ecx,3+1			; keep the last column free
	jc	window_too_small
	cmp	ecx,MINIMUM_WINDOW
	jae	window_size_ok
      window_too_small:
	mov	ecx,MINIMUM_WINDOW
      window_size_ok:
	sub	ecx,3			; ellipsis on the right
	xor	eax,eax
	mov	edx,[mark_column]
	cmp	edx,-1
	je	window_chosen
	lea	r8d,[rdx+8]
	cmp	r8d,ecx
	jbe	window_chosen
	sub	ecx,3			; ellipsis on the left
	mov	r8d,ecx
	shr	r8d,1
	mov	eax,edx
	sub	eax,r8d
	add	ecx,eax
      window_chosen:
	mov	[window_first],eax
	mov	[window_last],ecx
	retn

locate_frame_text:
; in:
;  rbx - SourceEntry
; out:
;  [text_start], [text_length], [text_format] - line for walk_frame_text
	mov	eax,[rbx+SourceEntry.line_offset]
	cmp	[rbx+SourceEntry.type],SOURCE_MACRO
	je	locate_macro_text
	add	rax,[rbx+SourceEntry.text]
	mov	[text_start],rax
	mov	[text_format],TEXT_SOURCE
	retn
      locate_macro_text:
	mov	rdx,[rbx+SourceEntry.text]
	mov	ecx,[rdx+ValueDefinition.value_length]
	mov	rsi,[rdx+ValueDefinition.value]
	add	rsi,rax
	sub	ecx,eax
	jae	macro_text_located
	xor	ecx,ecx
      macro_text_located:
	mov	[text_start],rsi
	mov	[text_length],ecx
	mov	[text_format],TEXT_PROCESSED
	retn

walk_processed_line:
	mov	rbx,[shown_error]
	mov	rsi,[rbx+Error.preprocessed_data]
	mov	ecx,[rbx+Error.preprocessed_length]
	jmp	walk_preprocessed_tokens
walk_frame_text:
	; Carets are always placed by walking the preprocessed line, never
	; by walking this text.
	mov	rsi,[text_start]
	cmp	[text_format],TEXT_SOURCE
	je	walk_source_tokens
	mov	ecx,[text_length]
walk_preprocessed_tokens:
; in:
;  rsi - preprocessed tokens
;  ecx = length
	lea	rax,[rsi+rcx]
	mov	[processed_end],rax
      walk_preprocessed_token:
	mov	[token_marked],0
	cmp	[paint_done],0
	jne	preprocessed_tokens_walked
	cmp	rsi,[processed_end]
	jae	mark_preprocessed_end
	mov	al,[rsi]
	test	al,al
	jz	mark_preprocessed_end
	cmp	al,1Ah
	je	walk_preprocessed_name
	cmp	al,22h
	je	walk_preprocessed_string
	cmp	al,27h
	je	walk_preprocessed_string
	cmp	al,30h
	je	walk_internal_number
	cmp	al,40h
	je	walk_context
	lea	rdi,[rsi+1]
	call	mark_token_by_position
	mov	ecx,1
	mov	dl,STYLE_NORMAL
	call	paint_text
	jmp	walk_preprocessed_token
      walk_preprocessed_name:
	lea	rdi,[rsi+1+8]
	push	rdi
	call	mark_token_by_position
	mov	rsi,[rsi+1]
	mov	ecx,[rsi]
	add	rsi,4
	call	mark_token_by_name
	call	select_name_style
	call	paint_text
	pop	rsi
	jmp	walk_preprocessed_token
      walk_preprocessed_string:
	lea	rdi,[rsi+1+8]
	push	rdi
	call	mark_token_by_position
	mov	al,[rsi]
	mov	rsi,[rsi+1]
	call	paint_string
	pop	rsi
	jmp	walk_preprocessed_token
      walk_internal_number:
	mov	ecx,[rsi+1]
	lea	rdi,[rsi+1+4+rcx]
	push	rdi
	call	mark_token_by_position
	lea	rdx,[rsi+1]
	call	convert_number_back
	lea	rsi,[rdx+4]
	mov	ecx,[rdx]
	mov	dl,STYLE_NUMBER
	call	paint_text
	pop	rsi
	jmp	walk_preprocessed_token
      walk_context:
	add	rsi,1+sizeof.RecognitionContext
	jmp	walk_preprocessed_token
      mark_preprocessed_end:
	; Something was expected after the last token.
	mov	rax,[mark_start]
	test	rax,rax
	jz	preprocessed_tokens_walked
	cmp	rax,[mark_end]
	jne	preprocessed_tokens_walked
	cmp	[mark_seen],0
	jne	preprocessed_tokens_walked
	or	[token_marked],1
	lea	rsi,[_space]
	mov	ecx,1
	mov	dl,STYLE_NORMAL
	call	paint_text
      preprocessed_tokens_walked:
	retn

mark_token_by_position:
; in:
;  rsi - token
;  rdi - end of token
; preserves: rax, rcx, rsi, rdi
	mov	rdx,[mark_start]
	test	rdx,rdx
	jz	token_not_marked
	cmp	rdx,[mark_end]
	je	mark_token_at_place
	cmp	rsi,rdx
	jb	token_not_marked
	cmp	rsi,[mark_end]
	jae	token_not_marked
	or	[token_marked],1
      token_not_marked:
	retn
      mark_token_at_place:
	; The first visible token which ends after it.
	cmp	[mark_seen],0
	jne	token_not_marked
	cmp	rdi,rdx
	jbe	token_not_marked
	cmp	byte [rsi],20h
	je	token_not_marked
	or	[mark_seen],1
	or	[token_marked],1
	retn

mark_token_by_name:
; in:
;  rsi - name
;  ecx = length of name
; preserves: rcx, rsi
	mov	rdx,[mark_symbol]
	test	rdx,rdx
	jz	token_not_marked
	cmp	rcx,[rdx+SymbolTree_Foliage.name_length]
	jne	token_not_marked
	mov	rdi,[rdx+SymbolTree_Foliage.name_data]
	mov	r8d,ecx
      compare_name_character:
	dec	r8d
	js	name_matched
	movzx	eax,byte [rsi+r8]
	movzx	r9d,byte [rdi+r8]
	cmp	al,r9b
	je	compare_name_character
	cmp	[rdx+SymbolTree_Foliage.name_kind],NAME_CASEINSENSITIVE
	jne	token_not_marked
	mov	al,[rbp+rax]
	cmp	al,[rbp+r9]
	je	compare_name_character
	retn
      name_matched:
	or	[token_marked],1
	retn

select_name_style:
; in:
;  rsi - name
;  ecx = length of name
; out:
;  dl = STYLE_#
; preserves: rcx, rsi
	mov	dl,STYLE_NORMAL
	mov	al,[rsi]
	cmp	al,'$'
	jne	check_for_digit
	cmp	ecx,1
	je	name_style_selected
	mov	dl,STYLE_NUMBER
	retn
      check_for_digit:
	sub	al,'0'
	cmp	al,9
	ja	name_style_selected
	mov	dl,STYLE_NUMBER
      name_style_selected:
	retn

walk_source_tokens:
; in:
;  rsi - tokenized source
	xor	ebx,ebx			; set to 1 inside a comment
      walk_source_token:
	cmp	[paint_done],0
	jne	source_tokens_walked
	mov	al,[rsi]
	test	al,al
	jz	source_tokens_walked
	cmp	al,0Ah
	je	source_tokens_walked
	cmp	al,1Ah
	je	walk_source_name
	cmp	al,22h
	je	walk_source_string
	cmp	al,27h
	je	walk_source_string
	cmp	al,';'
	jne	source_character
	cmp	[paint_mode],PAINT_HASH
	je	source_tokens_walked
	or	ebx,1
      source_character:
	mov	ecx,1
	mov	dl,STYLE_NORMAL
	call	select_comment_style
	call	paint_text
	jmp	walk_source_token
      walk_source_name:
	mov	ecx,[rsi+1]
	add	rsi,1+4
	lea	rax,[rsi+rcx+16]
	push	rax
	call	select_name_style
	call	select_comment_style
	call	paint_text
	pop	rsi
	jmp	walk_source_token
      walk_source_string:
	inc	rsi
	mov	ecx,[rsi]
	lea	rcx,[rsi+4+rcx]
	push	rcx
	mov	dl,STYLE_STRING
	call	select_comment_style
	call	paint_styled_string
	pop	rsi
	jmp	walk_source_token
      source_tokens_walked:
	retn
      select_comment_style:
	test	ebx,ebx
	jz	comment_style_selected
	mov	dl,STYLE_COMMENT
      comment_style_selected:
	retn

skip_source_line:
; Advance [text_start] to the next line of tokenized source.
	mov	rsi,[text_start]
      skip_source_token:
	lodsb
	test	al,al
	jz	source_line_unfinished
	cmp	al,0Ah
	je	source_line_skipped
	cmp	al,1Ah
	je	skip_source_name
	cmp	al,22h
	je	skip_source_string
	cmp	al,27h
	jne	skip_source_token
      skip_source_string:
	lodsd
	add	rsi,rax
	jmp	skip_source_token
      skip_source_name:
	lodsd
	lea	rsi,[rsi+rax+16]
	jmp	skip_source_token
      source_line_unfinished:
	dec	rsi
      source_line_skipped:
	mov	[text_start],rsi
	retn

paint_string:
; in:
;  rsi - 32-bit length followed by string data
;  al = 22h or 27h, the latter when end quote is missing
; preserves: rbx
	mov	dl,STYLE_STRING
paint_styled_string:
	mov	[string_type],al
	mov	ecx,[rsi]
	add	rsi,4
	call	paint_quote
      paint_string_segment:
	test	ecx,ecx
	jz	paint_end_quote
	cmp	[paint_done],0
	jne	string_painted
	mov	rdi,rsi
	mov	r8d,ecx
	mov	al,27h
	repne	scasb
	sete	al
	push	rcx rdi rdx rax
	sub	r8d,ecx
	mov	ecx,r8d
	call	paint_text
	pop	rax rdx rsi rcx
	test	al,al
	jz	paint_string_segment
	call	paint_quote
	jmp	paint_string_segment
      paint_end_quote:
	cmp	[string_type],27h
	je	string_painted
      paint_quote:
	push	rcx rdx rsi
	lea	rsi,[_single_quote]
	mov	ecx,1
	call	paint_text
	pop	rsi rdx rcx
      string_painted:
	retn

start_walk:
; in:
;  al = PAINT_#
	mov	[paint_mode],al
	xor	eax,eax
	mov	[paint_column],eax
	mov	[pending_spaces],eax
	mov	[paint_done],al
	mov	[token_marked],al
	mov	[mark_seen],al
	mov	[continuation_bytes],al
	mov	[column_visible],al
	mov	[measure_limit],1 shl 20
	mov	rax,0CBF29CE484222325h
	mov	[text_hash],rax
	cmp	[window_first],0
	je	walk_started
	cmp	[paint_mode],PAINT_MARKS
	ja	walk_started
	mov	[pending_spaces],3
	je	walk_started
	lea	rsi,[_vt_ellipsis]
	mov	dl,STYLE_GUTTER
	jmp	put_label
      walk_started:
	retn

paint_text:
; in:
;  rsi - text
;  ecx = length of text
;  dl = STYLE_#
;  [paint_mode] = what to do with it
; out:
;  rsi - end of text, unless [paint_done] is set
; preserves: rbx
	mov	[token_style],dl
      paint_character:
	test	ecx,ecx
	jz	text_painted
	cmp	[paint_done],0
	jne	text_painted
	lodsb
	dec	ecx
	mov	dl,[token_style]
	cmp	al,20h
	jb	replace_character
	cmp	al,7Fh
	jb	paint_single_byte
	je	replace_character
	cmp	al,0C0h
	jb	paint_continuation
	cmp	al,0C2h
	jne	paint_leading_byte
	test	ecx,ecx
	jz	paint_leading_byte
	cmp	byte [rsi],0A0h		; C1 control in UTF-8
	jae	paint_leading_byte
	inc	rsi
	dec	ecx
      replace_character:
	; Source text must not be able to send commands to the terminal.
	mov	dl,STYLE_CONTROL
	cmp	al,9
	mov	al,'?'
	jne	paint_single_byte
	mov	al,20h
      paint_single_byte:
	mov	[continuation_bytes],0
	jmp	paint_next_column
      paint_leading_byte:
	mov	ah,1
	cmp	al,0E0h
	jb	continuation_expected
	inc	ah
	cmp	al,0F0h
	jb	continuation_expected
	inc	ah
      continuation_expected:
	mov	[continuation_bytes],ah
      paint_next_column:
	mov	r8d,[paint_column]
	inc	[paint_column]
	cmp	[paint_mode],PAINT_MARKS
	jb	paint_visible_column
	je	paint_mark
	cmp	[paint_mode],PAINT_HASH
	je	hash_character
	; PAINT_MEASURE
	cmp	[token_marked],0
	je	check_measure_limit
	cmp	[mark_column],-1
	jne	check_measure_limit
	mov	[mark_column],r8d
	mov	eax,r8d
	add	eax,[terminal_columns]
	mov	[measure_limit],eax
      check_measure_limit:
	cmp	r8d,[measure_limit]
	jb	paint_character
	or	[paint_done],1
	retn
      paint_continuation:
	cmp	[continuation_bytes],0
	je	replace_character
	dec	[continuation_bytes]
	cmp	[paint_mode],PAINT_HASH
	je	hash_byte
	cmp	[column_visible],0
	je	paint_character
	call	put_byte
	jmp	paint_character

      paint_visible_column:
	mov	[column_visible],0
	cmp	r8d,[window_first]
	jb	paint_character
	cmp	r8d,[window_last]
	jae	cut_text
	mov	[column_visible],1
	call	select_style
	call	put_byte
	jmp	paint_character
      cut_text:
	or	[paint_done],1
	lea	rsi,[_vt_ellipsis]
	mov	dl,STYLE_GUTTER
	jmp	put_label

      paint_mark:
	cmp	r8d,[window_first]
	jb	paint_character
	cmp	r8d,[window_last]
	jae	marks_cut
	inc	[pending_spaces]
	cmp	[token_marked],0
	je	paint_character
	push	rcx
	mov	ecx,[pending_spaces]
	dec	ecx
	call	put_spaces
	pop	rcx
	mov	[pending_spaces],0
	mov	dl,STYLE_SEVERITY
	call	select_style
	mov	al,'^'
	call	put_byte
	jmp	paint_character
      marks_cut:
	or	[paint_done],1
      text_painted:
	retn

      hash_character:
	; Trailing spaces do not count.
	cmp	al,20h
	jne	hash_pending_spaces
	inc	[pending_spaces]
	jmp	paint_character
      hash_pending_spaces:
	cmp	[pending_spaces],0
	je	hash_byte
	push	rax
	mov	al,20h
	call	update_hash
	pop	rax
	dec	[pending_spaces]
	jmp	hash_pending_spaces
      hash_byte:
	call	update_hash
	jmp	paint_character
      update_hash:
	movzx	eax,al
	xor	rax,[text_hash]
	mov	r9,100000001B3h
	imul	rax,r9
	mov	[text_hash],rax
	retn

; Rows. The gutter has room for the line numbers shown with an error.

paint_severity:
; in:
;  rsi - ASCIIZ label
; preserves: rbx
	mov	dl,STYLE_SEVERITY
	call	put_label
	lea	rsi,[_vt_colon]
	mov	dl,STYLE_MESSAGE
	jmp	put_label

begin_note:
	call	settle_blank_row
	mov	ecx,[gutter_width]
	inc	ecx
	call	put_spaces
	lea	rsi,[_vt_note]
	mov	dl,STYLE_GUTTER
	jmp	put_label

settle_blank_row:
	cmp	[blank_pending],0
	jne	paint_blank_row
	retn
paint_blank_row:
	mov	[blank_pending],0
	mov	ecx,[gutter_width]
	inc	ecx
	call	put_spaces
	lea	rsi,[_vt_bar]
	mov	dl,STYLE_GUTTER
	call	put_label
	jmp	end_row

begin_numbered_bar:
; in:
;  eax = line number
	xor	edx,edx
	call	itoa
	push	rcx rsi
	neg	ecx
	add	ecx,[gutter_width]
	call	put_spaces
	pop	rsi rcx
	mov	dl,STYLE_GUTTER
	call	put_label_portion
	xor	ecx,ecx
	jmp	finish_bar
begin_bar:
	mov	ecx,[gutter_width]
      finish_bar:
	inc	ecx
	call	put_spaces
	lea	rsi,[_vt_bar]
	mov	dl,STYLE_GUTTER
	call	put_label
	mov	ecx,1
	jmp	put_spaces

end_row:
; preserves: rbx, rsi
	mov	dl,STYLE_NORMAL
	call	select_style
	push	rsi
	lea	rsi,[_new_line]
	mov	dl,STYLE_NORMAL
	call	put_label
	pop	rsi
	retn

paint_number:
; in:
;  eax = number
; preserves: rbx
	mov	dl,STYLE_NORMAL
paint_styled_number:
	push	rdx
	xor	edx,edx
	call	itoa
	pop	rdx
	jmp	put_label_portion

; Output. The routines below do not depend on [paint_mode].

put_label:
; in:
;  rsi - ASCIIZ text of the renderer itself
;  dl = STYLE_#
; preserves: rbx
	call	measure_string
put_label_portion:
	jrcxz	label_put
	call	select_style
      put_label_byte:
	lodsb
	call	put_byte
	dec	ecx
	jnz	put_label_byte
      label_put:
	retn

put_spaces:
; in:
;  ecx = count, may be zero or negative
; preserves: rbx, rsi
	mov	al,20h
      put_next_space:
	dec	ecx
	js	spaces_put
	call	put_byte
	jmp	put_next_space
      spaces_put:
	retn

select_style:
; in:
;  dl = STYLE_#
; preserves: rax, rbx, rcx, rsi
	cmp	dl,[paint_style]
	je	style_selected
	mov	[paint_style],dl
	push	rax rsi
	movzx	edx,dl
	imul	edx,STYLE_SEQUENCE_LENGTH
	lea	rsi,[style_sequences]
	add	rsi,rdx
      put_style_byte:
	lodsb
	test	al,al
	jz	style_put
	call	put_byte
	jmp	put_style_byte
      style_put:
	pop	rsi rax
      style_selected:
	retn

put_byte:
; in:
;  al = byte
; preserves: all but r8-r11
	mov	r10d,[paint_length]
	cmp	r10d,PAINT_CAPACITY-4
	jae	paint_buffer_full
      store_byte:
	lea	r11,[paint_buffer]
	mov	[r11+r10],al
	inc	r10d
	mov	[paint_length],r10d
	retn
      paint_buffer_full:
	; Avoid dividing a UTF-8 sequence between two portions.
	cmp	r10d,PAINT_CAPACITY
	jae	empty_paint_buffer
	mov	r11d,eax
	and	r11b,0C0h
	cmp	r11b,80h
	je	store_byte
      empty_paint_buffer:
	push	rax rcx rdx rsi rdi
	call	flush_paint
	pop	rdi rsi rdx rcx rax
	xor	r10d,r10d
	jmp	store_byte

flush_paint:
; preserves: rbx
	mov	ecx,[paint_length]
	test	ecx,ecx
	jz	paint_flushed
	and	[paint_length],0
	lea	rsi,[paint_buffer]
	call	terminal_write
      paint_flushed:
	retn
