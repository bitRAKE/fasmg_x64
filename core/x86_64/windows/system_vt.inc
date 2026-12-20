
; Terminal services for console_vt.inc. A console gets UTF-16 text, which
; does not depend on the output code page shared with other processes.

ENABLE_PROCESSED_OUTPUT = 1
ENABLE_WRAP_AT_EOL_OUTPUT = 2
ENABLE_VIRTUAL_TERMINAL_PROCESSING = 4
DEFAULT_COLUMNS = 100

COLOR_AUTO = 0
COLOR_NEVER = 1
COLOR_ALWAYS = 2

TERMINAL_STREAM = 1
TERMINAL_CONSOLE = 2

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
	winapi	GetConsoleMode,[stderr],console_mode
	test	eax,eax
	jz	open_terminal_stream
	cmp	[color_mode],COLOR_ALWAYS
	je	enable_terminal_sequences
	; Honor the convention of https://no-color.org
	winapi	GetEnvironmentVariableW,_no_color,wide_path,PATH_CAPACITY
	test	eax,eax
	jnz	terminal_unavailable
      enable_terminal_sequences:
	mov	r12d,[console_mode]
	or	r12d,ENABLE_PROCESSED_OUTPUT or ENABLE_WRAP_AT_EOL_OUTPUT or ENABLE_VIRTUAL_TERMINAL_PROCESSING
	winapi	SetConsoleMode,[stderr],r12d
	test	eax,eax
	jz	terminal_unavailable
	mov	[terminal_active],TERMINAL_CONSOLE
	winapi	GetConsoleScreenBufferInfo,[stderr],console_information
	test	eax,eax
	jz	terminal_ready
	movsx	eax,word [console_information+14]	; srWindow.Right
	movsx	ecx,word [console_information+10]	; srWindow.Left
	sub	eax,ecx
	inc	eax
	jle	terminal_ready
	mov	[terminal_columns],eax
      terminal_ready:
	clc
	retn
      open_terminal_stream:
	cmp	[color_mode],COLOR_ALWAYS
	jne	terminal_unavailable
	mov	[terminal_active],TERMINAL_STREAM
	clc
	retn
      terminal_unavailable:
	stc
	retn

terminal_write:
; in:
;  rsi - UTF-8 text
;  ecx = length of text, not zero
	cmp	[terminal_active],TERMINAL_CONSOLE
	jne	display_error_string
	mov	r12d,ecx
	lea	r13,[wide_path]
	winapi	MultiByteToWideChar,CP_UTF8,0,rsi,r12d,r13,PATH_CAPACITY
	mov	r12d,eax
	winapi	WriteConsoleW,[stderr],r13,r12d,transferred,0
	retn

terminal_close:
	cmp	[terminal_active],TERMINAL_CONSOLE
	jne	terminal_closed
	winapi	SetConsoleMode,[stderr],[console_mode]
      terminal_closed:
	mov	[terminal_active],0
	retn
