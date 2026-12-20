; UEFI shell host for the native AMD64 engine. Experimental.
include '../windows/selfhost.inc'
include '../version.inc'

PE.Settings.Stamp = 0
PE.Settings.Magic = 20Bh
PE.Settings.Machine = IMAGE_FILE_MACHINE_AMD64
PE.Settings.Characteristics = IMAGE_FILE_EXECUTABLE_IMAGE or IMAGE_FILE_LARGE_ADDRESS_AWARE or IMAGE_FILE_LINE_NUMS_STRIPPED or IMAGE_FILE_LOCAL_SYMS_STRIPPED
PE.Settings.DllCharacteristics = IMAGE_DLLCHARACTERISTICS_NX_COMPAT or IMAGE_DLLCHARACTERISTICS_HIGH_ENTROPY_VA
PE.Settings.Subsystem = IMAGE_SUBSYSTEM_EFI_APPLICATION
PE.Settings.ImageBase = 0
PE.Settings.SectionAlignment = 1000h
PE.Settings.FileAlignment = 200h
format binary as 'efi'
include '../../examples/x86/include/format/pe.inc'
use64
entry start

section '.text' code readable executable

  include 'system.inc'

  start:
	; The firmware expects these and the stack back.
	push	rbx rbp rsi rdi r12 r13 r14 r15
	mov	[firmware_stack],rsp
	cld
	call	system_init
	jc	shell_required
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
	call	reserve_memory
	jc	out_of_memory

	lea	rbp,[characters]
	xor	al,al
	movzx	ecx,[verbosity_level]
	jrcxz	init
	or	al,TRACE_ERROR_STACK
	dec	rcx
	jz	init
	or	al,TRACE_DISPLAY
      init:
	call	assembly_init
	rdtsc
	mov	dword [timer],eax
	mov	dword [timer+4],edx

  assemble:
	mov	rsi,[initial_commands]
	mov	rdx,[source_path]
	call	assembly_pass
	jc	assembly_done
	call	check_break
	jc	assembly_interrupted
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
	xor	ecx,ecx
	call	display_string
	; The frequency of the counter is not known. Show millions of ticks.
	rdtsc
	shl	rdx,32
	or	rax,rdx
	sub	rax,[timer]
	xor	edx,edx
	mov	ecx,1000000
	div	rcx
	mov	rdx,rax
	shr	rdx,32
	call	itoa
	call	display_string
	lea	rsi,[_ticks]
	xor	ecx,ecx
	call	display_string
	call	get_output_length
	call	itoa
	call	display_string
	lea	rsi,[_bytes]
	xor	ecx,ecx
	call	display_string
      summary_done:
	mov	rbx,[source_path]
	mov	rdi,[output_path]
	call	write_output_file
	jc	write_failed
	call	assembly_shutdown
	xor	ebx,ebx
	jmp	exit

  assembly_failed:
	call	show_errors
	call	assembly_shutdown
	mov	ebx,2
	jmp	exit

  assembly_interrupted:
	mov	rbx,EFI_ABORTED
	jmp	exit

  write_failed:
	lea	rbx,[_write_failed]
	jmp	fatal_error
  out_of_memory:
	lea	rbx,[_out_of_memory]
  fatal_error:
	lea	rbp,[characters]
	call	show_fatal_error
	mov	ebx,3
	jmp	exit

  display_usage_information:
	lea	rsi,[_usage]
	xor	ecx,ecx
	call	display_string
	mov	ebx,1
	jmp	exit

  shell_required:
	mov	rbx,EFI_UNSUPPORTED

  exit:
	; Any depth of the stack may lead here.
	mov	rsp,[firmware_stack]
	push	rbx
	call	system_shutdown
	pop	rax
	pop	r15 r14 r13 r12 rdi rsi rbp rbx
	retn

get_arguments:
; out: AL = 0 when there is a source to assemble
	mov	[maximum_number_of_passes],100
	mov	[maximum_number_of_errors],1
	mov	[maximum_depth_of_stack],10000
	mov	rax,[parameters]
	mov	rbx,[rax+Parameters.Argv]
	mov	rcx,[rax+Parameters.Argc]
	lea	rcx,[rbx+rcx*8]
	mov	[arguments_end],rcx
	lea	rdi,[argument_text]
	lea	r9,[argument_text+ARGUMENT_CAPACITY]
    next_argument:
	add	rbx,8
	cmp	rbx,[arguments_end]
	jae	arguments_done
	mov	rsi,[rbx]
	cmp	word [rsi],'-'
	je	get_option
	lea	rdx,[source_path]
	cmp	qword [rdx],0
	je	store_path
	lea	rdx,[output_path]
	cmp	qword [rdx],0
	jne	error_in_arguments
    store_path:
	mov	[rdx],rdi
	call	encode_string
	jmp	next_argument
    arguments_done:
	cmp	[source_path],0
	setz	al
	retn
    error_in_arguments:
	or	al,-1
	retn
    get_option:
	movzx	eax,word [rsi+2]
	add	rsi,4
	or	al,20h
	cmp	al,'n'
	je	set_no_logo
	; The value may be attached or be an argument of its own.
	cmp	word [rsi],0
	jne	option_value_found
	add	rbx,8
	cmp	rbx,[arguments_end]
	jae	error_in_arguments
	mov	rsi,[rbx]
    option_value_found:
	cmp	al,'i'
	je	insert_initial_command
	mov	r8d,eax
	xor	edx,edx
    get_option_digit:
	movzx	eax,word [rsi]
	add	rsi,2
	test	eax,eax
	jz	set_option
	sub	eax,'0'
	cmp	eax,9
	ja	error_in_arguments
	imul	edx,10
	jo	error_in_arguments
	add	edx,eax
	jmp	get_option_digit
    set_option:
	lea	rcx,[maximum_number_of_errors]
	cmp	r8b,'e'
	je	set_limit
	lea	rcx,[maximum_number_of_passes]
	cmp	r8b,'p'
	je	set_limit
	lea	rcx,[maximum_depth_of_stack]
	cmp	r8b,'r'
	je	set_limit
	cmp	r8b,'v'
	jne	error_in_arguments
	cmp	edx,2
	ja	error_in_arguments
	mov	[verbosity_level],dl
	jmp	next_argument
    set_limit:
	test	edx,edx
	jz	error_in_arguments
	mov	[rcx],edx
	jmp	next_argument
    set_no_logo:
	cmp	word [rsi],0
	jne	error_in_arguments
	or	[no_logo],-1
	jmp	next_argument
    insert_initial_command:
	; Commands are lines of one text in a buffer of their own.
	push	rdi r9
	mov	rdi,[initial_commands]
	test	rdi,rdi
	jnz	append_command
	lea	rdi,[command_text]
	mov	[initial_commands],rdi
	mov	[commands_end],rdi
    append_command:
	mov	rdi,[commands_end]
	lea	r9,[command_text+ARGUMENT_CAPACITY-1]
	call	encode_string
	mov	word [rdi-1],10
	mov	[commands_end],rdi
	pop	r9 rdi
	jmp	next_argument

  include '../symbols.inc'
  include '../assembler.inc'
  include '../expressions.inc'
  include '../conditions.inc'
  include '../floats.inc'
  include '../directives.inc'
  include '../calm.inc'
  include '../errors.inc'
  include '../map.inc'
  include '../reader.inc'
  include '../output.inc'
  include '../console.inc'

section '.rdata' data readable

  align 8
  ; 752F3136-4E16-4FDC-A22A-E5F46812F4CA
  parameters_protocol dd 752F3136h
		      dw 4E16h,4FDCh
		      db 0A2h,2Ah,0E5h,0F4h,68h,12h,0F4h,0CAh
  ; 6302D008-7F9B-4F30-87AC-60C9FEF5DA4E
  shell_protocol dd 6302D008h
		 dw 7F9Bh,4F30h
		 db 87h,0ACh,60h,0C9h,0FEh,0F5h,0DAh,4Eh

  empty_string dw 0

  _logo db 'flat assembler  version g.',VERSION,' (UEFI x64)',13,10,0

  _usage db 'Usage: fasmg source [output]',13,10
	 db 'Optional settings:',13,10
	 db '    -e limit    Set the maximum number of displayed errors (default 1)',13,10
	 db '    -p limit    Set the maximum allowed number of passes (default 100)',13,10
	 db '    -r limit    Set the maximum depth of the stack (default 10000)',13,10
	 db '    -v flag     Enable or disable showing all lines from the stack (default 0)',13,10
	 db '    -i command  Insert instruction at the beginning of source',13,10
	 db '    -n          Do not show logo nor summary',13,10
	 db 0

  _passes db ' passes, ',0
  _ticks db ' million ticks, ',0
  _bytes db ' bytes.',13,10,0

  _write_failed db 'failed to write the output file',0
  _out_of_memory db 'not enough memory to complete the assembly',0
  _code_cannot_be_generated db 'could not generate code within the allowed number of passes',0

  include '../tables.inc'
  include '../messages.inc'

section '.bss' readable writeable

  include '../variables.inc'

  ARGUMENT_CAPACITY = 4000h

  align 8
  firmware_stack dq ?
  image dq ?
  boot dq ?
  runtime dq ?
  shell dq ?
  parameters dq ?
  arguments_end dq ?
  source_path dq ?
  output_path dq ?
  initial_commands dq ?
  commands_end dq ?
  timer dq ?
  timestamp dq ?
  spans dq ?
  span_pages dq ?
  regions dq ?
  region dq ?
  pool dq ?
  pool_left dq ?
  free_blocks dq 17 dup ?
  open_file dq ?
  text_file dq ?
  transferred dq ?
  clock rq 2
  maximum_number_of_passes dd ?
  span_size dd ?
  spans_used dd ?
  last_character dw ?
  verbosity_level db ?
  no_logo db ?
  map_sources db ?
  vector_bytes db ?
  align 2
  path rw PATH_CAPACITY
  text rw TEXT_CAPACITY
  argument_text rb ARGUMENT_CAPACITY
  command_text rb ARGUMENT_CAPACITY+2

section '.reloc' fixups data readable discardable
