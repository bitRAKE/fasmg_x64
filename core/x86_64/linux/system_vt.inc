
; Terminal services for console_vt.inc

TCGETS = 5401h
TIOCGWINSZ = 5413h
DEFAULT_COLUMNS = 100

COLOR_AUTO = 0
COLOR_NEVER = 1
COLOR_ALWAYS = 2

terminal_open:
; out:
;  cf set when messages should be plain
;  [terminal_columns] = width of terminal
; note:
;  opening again has no effect, until terminal_close
	cmp	[terminal_active],0
	jne	terminal_ready
	cmp	[color_mode],COLOR_NEVER
	je	terminal_unavailable
	mov	[terminal_columns],DEFAULT_COLUMNS
	mov	esi,TCGETS
	call	query_terminal
	jnz	open_terminal_stream
	cmp	[color_mode],COLOR_ALWAYS
	je	measure_terminal
	; Honor the convention of https://no-color.org
	lea	rsi,[_no_color]
	call	get_terminal_variable
	cmp	eax,1
	ja	terminal_unavailable
	lea	rsi,[_term]
	call	get_terminal_variable
	cmp	eax,1
	je	terminal_unavailable
	cmp	dword [terminal_information],'dumb'
	jne	measure_terminal
	cmp	eax,5
	je	terminal_unavailable
      measure_terminal:
	mov	esi,TIOCGWINSZ
	call	query_terminal
	jnz	activate_terminal
	movzx	eax,word [terminal_information+2]	; ws_col
	test	eax,eax
	jz	activate_terminal
	mov	[terminal_columns],eax
      activate_terminal:
	mov	[terminal_active],1
      terminal_ready:
	clc
	retn
      open_terminal_stream:
	cmp	[color_mode],COLOR_ALWAYS
	je	activate_terminal
      terminal_unavailable:
	stc
	retn
      query_terminal:
	lea	rdx,[terminal_information]
	mov	edi,2
	mov	eax,SYS_IOCTL
	syscall
	test	eax,eax
	retn
      get_terminal_variable:
	lea	rdi,[terminal_information]
	mov	ecx,64
	jmp	get_environment_variable

terminal_write:
; in:
;  rsi - UTF-8 text
;  ecx = length of text, not zero
	jmp	display_error_string

terminal_close:
	mov	[terminal_active],0
	retn
