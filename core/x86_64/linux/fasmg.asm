; Linux host for the native AMD64 engine. It uses system calls only.
include 'selfhost.inc'
include '../version.inc'

ELF.Settings.Class = ELFCLASS64
ELF.Settings.Machine = EM_X86_64
ELF.Settings.ABI = ELFOSABI_LINUX
ELF.Settings.BaseAddress = 400000h
format executable as ''
include '../../examples/x86/include/format/elfexe.inc'
use64
entry start

segment readable executable

  include 'system.inc'
    if defined CONSOLE_VT
  include 'system_vt.inc'
    end if

  start:
	mov	rcx,[rsp]
	lea	rbx,[rsp+8]
	mov	[arguments],rbx
	lea	rax,[rbx+rcx*8+8]
	mov	[environment],rax
	lea	rbp,[characters]

	call	get_arguments
	mov	bl,al
	cmp	[no_logo],0
	jne	logo_ok
	lea	rsi,[_logo]
	xor	ecx,ecx
	call	display_string
      logo_ok:
	test	bl,bl
	jnz	display_usage_information

	call	system_init
	call	select_vector_width

	xor	al,al
	movzx	ecx,[verbosity_level]
	jrcxz	init
	or	al,TRACE_ERROR_STACK
	dec	rcx
	jz	init
	or	al,TRACE_DISPLAY
  init:
	call	assembly_init

	call	get_milliseconds
	mov	[timer],rax

  assemble:
	mov	rsi,[initial_commands]
	mov	rdx,[source_path]
	call	assembly_pass
	jc	assembly_done

	mov	eax,[current_pass]
	cmp	eax,[maximum_number_of_passes]
	jb	assemble

	call	show_display_data

	lea	rbx,[_code_cannot_be_generated]
	call	show_fatal_error

	jmp	assembly_failed

  assembly_done:

	call	show_display_data

	cmp	[first_error],0
	jne	assembly_failed

	cmp	[no_logo],0
	jne	summary_done
	mov	eax,[current_pass]
	xor	edx,edx
	call	itoa
	call	display_string
	lea	rsi,[_passes]
	cmp	[current_pass],1
	jne	display_passes_suffix
	lea	rsi,[_pass]
      display_passes_suffix:
	xor	ecx,ecx
	call	display_string
	call	get_milliseconds
	sub	rax,[timer]
	xor	edx,edx
	add	rax,50
	mov	ecx,1000
	div	rcx
	mov	rbx,rax
	mov	rax,rdx
	xor	edx,edx
	mov	ecx,100
	div	rcx
	mov	[tenths],eax
	xchg	rax,rbx
	or	ebx,eax
	jz	display_output_length
	xor	edx,edx
	call	itoa
	call	display_string
	lea	rsi,[_message_suffix]
	mov	ecx,1
	call	display_string
	mov	eax,[tenths]
	xor	edx,edx
	call	itoa
	call	display_string
	lea	rsi,[_seconds]
	xor	ecx,ecx
	call	display_string
      display_output_length:
	call	get_output_length
	push	rax rdx
	call	itoa
	call	display_string
	pop	rdx rax
	lea	rsi,[_bytes]
	cmp	eax,1
	jne	display_bytes_suffix
	test	rdx,rdx
	jnz	display_bytes_suffix
	lea	rsi,[_byte]
      display_bytes_suffix:
	xor	ecx,ecx
	call	display_string
	lea	rsi,[_new_line]
	xor	ecx,ecx
	call	display_string
      summary_done:

	mov	rbx,[source_path]
	mov	rdi,[output_path]
	call	write_output_file
	jc	write_failed

	xor	edi,edi
	jmp	exit

  assembly_failed:

	call	show_errors

	mov	edi,2
	jmp	exit

  write_failed:
	lea	rbx,[_write_failed]
	jmp	fatal_error

  out_of_memory:
	lea	rbx,[_out_of_memory]

  fatal_error:
	call	show_fatal_error
	mov	edi,3
	jmp	exit

  display_usage_information:
	lea	rsi,[_usage]
	xor	ecx,ecx
	call	display_string
	mov	edi,1

  exit:
	; The kernel reclaims memory and files faster than assembly_shutdown.
	mov	eax,SYS_EXIT_GROUP
	syscall

  get_arguments:
; out: AL = 0 when there is a source to assemble
	mov	[maximum_number_of_passes],100
	mov	[maximum_number_of_errors],1
	mov	[maximum_depth_of_stack],10000
	mov	rbx,[arguments]
	; There may be no arguments at all, not even a name.
	cmp	qword [rbx],0
	je	error_in_arguments
    get_argument:
	add	rbx,8
	mov	rsi,[rbx]
	test	rsi,rsi
	jz	no_more_arguments
	cmp	byte [rsi],'-'
	je	get_option
	cmp	[source_path],0
	jne	get_output_path
	mov	[source_path],rsi
	jmp	get_argument
    get_output_path:
	cmp	[output_path],0
	jne	error_in_arguments
	mov	[output_path],rsi
	jmp	get_argument
    no_more_arguments:
	cmp	[source_path],0
	je	error_in_arguments
	xor	al,al
	retn
    error_in_arguments:
	or	al,-1
	retn
    get_option:
	movzx	eax,byte [rsi+1]
	add	rsi,2
	test	al,al
	jz	error_in_arguments
	or	al,20h
	cmp	al,'n'
	je	set_no_logo
	cmp	al,'m'
	je	set_map_sources
	; The value may be attached or be an argument of its own.
	cmp	byte [rsi],0
	jne	option_value_found
	add	rbx,8
	mov	rsi,[rbx]
	test	rsi,rsi
	jz	error_in_arguments
    option_value_found:
	cmp	al,'i'
	je	insert_initial_command
	mov	r8d,eax
	xor	edx,edx
      skip_spaces:
	lodsb
	cmp	al,20h
	je	skip_spaces
	dec	rsi
	cmp	al,0
	je	error_in_arguments
      get_option_digit:
	movzx	eax,byte [rsi]
	inc	rsi
	test	eax,eax
	jz	set_option
	sub	eax,'0'
	cmp	eax,9
	ja	error_in_arguments
	imul	rdx,10
	add	rdx,rax
	mov	ecx,edx
	cmp	rcx,rdx
	jne	error_in_arguments
	jmp	get_option_digit
    set_option:
	cmp	r8b,'v'
	je	set_verbose_mode
    if defined CONSOLE_VT
	cmp	r8b,'c'
	je	set_color_mode
    end if
	lea	rcx,[maximum_number_of_errors]
	cmp	r8b,'e'
	je	set_limit
	lea	rcx,[maximum_number_of_passes]
	cmp	r8b,'p'
	je	set_limit
	lea	rcx,[maximum_depth_of_stack]
	cmp	r8b,'r'
	jne	error_in_arguments
    set_limit:
	test	edx,edx
	jz	error_in_arguments
	mov	[rcx],edx
	jmp	get_argument
    set_verbose_mode:
	cmp	edx,2
	ja	error_in_arguments
	mov	[verbosity_level],dl
	jmp	get_argument
    if defined CONSOLE_VT
    set_color_mode:
	cmp	edx,1
	ja	error_in_arguments
	inc	edx
	assert	COLOR_NEVER = 1 & COLOR_ALWAYS = 2
	mov	[color_mode],dl
	jmp	get_argument
    end if
    set_map_sources:
	or	[map_sources],-1
	jmp	check_flag_end
    set_no_logo:
	or	[no_logo],-1
    check_flag_end:
	cmp	byte [rsi],0
	jne	error_in_arguments
	jmp	get_argument
    insert_initial_command:
	mov	rdi,rsi
	or	rcx,-1
	xor	al,al
	repne	scasb
	not	rcx			; length of the line with its end
	push	rsi rcx
	mov	rax,[initial_commands]
	test	rax,rax
	jnz	enlarge_commands
	inc	rcx
	call	malloc
	jmp	append_command
      enlarge_commands:
	add	rcx,[initial_commands_length]
	inc	rcx
	call	realloc
      append_command:
	mov	[initial_commands],rax
	mov	rdi,rax
	add	rdi,[initial_commands_length]
	pop	rcx rsi
	add	[initial_commands_length],rcx
	dec	rcx
	rep	movsb
	mov	word [rdi],10
	jmp	get_argument

  include '../assembler.inc'
  include '../symbols.inc'
  include '../expressions.inc'
  include '../conditions.inc'
  include '../floats.inc'
  include '../directives.inc'
  include '../calm.inc'
  include '../errors.inc'
  include '../map.inc'
  include '../reader.inc'
  include '../output.inc'
    if defined CONSOLE_VT
  include '../console_vt.inc'
    else
  include '../console.inc'
    end if

segment readable

  align 8
  include '../tables.inc'
  include '../messages.inc'
    if defined CONSOLE_VT
  include '../messages_vt.inc'
  _no_color db 'NO_COLOR',0
  _term db 'TERM',0
    end if

  _logo db 'flat assembler  version g.',VERSION,' (Linux x64)',10,0

  _usage db 'Usage: fasmg source [output]',10
	 db 'Optional settings:',10
	 db '    -m          Map source files of at least 64 KiB for tokenization',10
	 db '    -e limit    Set the maximum number of displayed errors (default 1)',10
	 db '    -p limit    Set the maximum allowed number of passes (default 100)',10
	 db '    -r limit    Set the maximum depth of the stack (default 10000)',10
	 db '    -v flag     Enable or disable showing all lines from the stack (default 0)',10
    if defined CONSOLE_VT
	 db '    -c flag     Disable or force color diagnostics (default on a terminal only)',10
    end if
	 db '    -i command  Insert instruction at the beginning of source',10
	 db '    -n          Do not show logo nor summary',10
	 db 0

  _pass db ' pass, ',0
  _passes db ' passes, ',0
  _seconds db ' seconds, ',0
  _byte db ' byte.',0
  _bytes db ' bytes.',0

  _write_failed db 'failed to write the output file',0
  _out_of_memory db 'not enough memory to complete the assembly',0
  _code_cannot_be_generated db 'could not generate code within the allowed number of passes',0

segment readable writeable

  align 64
  include '../variables.inc'
    if defined CONSOLE_VT
  include '../variables_vt.inc'
  align 8
  terminal_information rb 64
    end if

  align 8
  arguments dq ?
  environment dq ?
  source_path dq ?
  output_path dq ?
  initial_commands dq ?
  initial_commands_length dq ?
  timestamp dq ?
  timer dq ?
  clock rq 2
  spans dq ?
  span_size dq ?
  pool dq ?
  pool_left dq ?
  free_lists rq LISTED_SIZE/16+7
  mapped_length dq ?
  file_status rd 144/4
  maximum_number_of_passes dd ?
  spans_used dd ?
  tenths dd ?
  verbosity_level db ?
  no_logo db ?
  map_sources db ?
  vector_bytes db ?
  path rb PATH_CAPACITY

segment readable writeable gnustack
