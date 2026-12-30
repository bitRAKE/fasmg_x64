; Windows AMD64 console host for the native AMD64 engine.
include 'selfhost.inc'
include '../version.inc'

PE.Settings.Stamp = 0
PE.Settings.Magic = 20Bh
PE.Settings.Machine = IMAGE_FILE_MACHINE_AMD64
PE.Settings.Characteristics = IMAGE_FILE_EXECUTABLE_IMAGE or IMAGE_FILE_LARGE_ADDRESS_AWARE or IMAGE_FILE_LINE_NUMS_STRIPPED or IMAGE_FILE_LOCAL_SYMS_STRIPPED
PE.Settings.DllCharacteristics = IMAGE_DLLCHARACTERISTICS_NX_COMPAT or IMAGE_DLLCHARACTERISTICS_HIGH_ENTROPY_VA
PE.Settings.Subsystem = IMAGE_SUBSYSTEM_WINDOWS_CUI
PE.Settings.MajorSubsystemVersion = 10
PE.Settings.MinorSubsystemVersion = 0
PE.Settings.ImageBase = 140000000h
format binary as 'exe'
include '../../examples/x86/include/format/pe.inc'
use64
namespace PE
 store 10 at PE:OptionalHeader.MajorOperatingSystemVersion
end namespace
entry start
stack 100000h,1000h

section '.text' code readable executable

  include 'system.inc'
    if defined CONSOLE_VT
  include 'system_vt.inc'
    end if

  start:

	call	system_init
    if defined FASMG_ZEN4
	assert ~ defined VECTOR_LIMIT & ~ defined VERIFY_VECTOR
    else
	call	select_vector_width
      if defined VERIFY_VECTOR
	cmp	[vector_bytes],VERIFY_VECTOR shr 3
	je	vector_verified
	winapi	ExitProcess,5
      vector_verified:
      end if
    end if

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

	xor	al,al
	movzx	ecx,[verbosity_level]
	jrcxz	init
	or	al,TRACE_ERROR_STACK
	dec	rcx
	jz	init
	or	al,TRACE_DISPLAY
  init:
	call	assembly_init

    if defined VERIFY_HIGH_ADDRESSES
	; Verify both the loader relocation and a live pointer graph.
	lea	rax,[start]
	mov	rdx,PE.Settings.ImageBase + RVA start
	cmp	rax,rdx
	je	verification_failed
	shr	rax,32
	jz	verification_failed
	mov	rax,[root_namespace]
	shr	rax,32
	jz	verification_failed
	mov	rax,[operator_table]
	mov	rax,[rax+'+'*8]
	mov	rax,[rax+ValueDefinition.value]
	lea	rdx,[calculate_add]
	cmp	rax,rdx
	je	verification_passed
      verification_failed:
	winapi	ExitProcess,4
      verification_passed:
	; Exercise the float converter with a dirty second scratch record.
	mov	rax,[temporary_floats]
	mov	[rax+sizeof.FloatData+FloatData.attributes],FLOAT_INDETERMINATE
    end if

	winapi	GetTickCount64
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
	winapi	GetTickCount64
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

	call	assembly_shutdown

	winapi	ExitProcess,0

  assembly_failed:

	call	show_errors

	call	assembly_shutdown

	winapi	ExitProcess,2

  write_failed:
	lea	rbx,[_write_failed]
	jmp	fatal_error

  out_of_memory:
	lea	rbx,[_out_of_memory]
	jmp	fatal_error

  fatal_error:

	call	show_fatal_error

; Allocation may have failed before assembly_init completed. Windows
; reclaims the heap and any open files when the process exits.
	winapi	ExitProcess,3

  display_usage_information:

	lea	rsi,[_usage]
	xor	ecx,ecx
	call	display_string

	winapi	ExitProcess,1

  get_arguments:
	xor	eax,eax
	mov	[initial_commands],rax
	mov	[source_path],rax
	mov	[output_path],rax
	mov	[no_logo],al
	mov	[verbosity_level],al
	mov	[maximum_number_of_passes],100
	mov	[maximum_number_of_errors],1
	mov	[maximum_depth_of_stack],10000
	winapi	GetCommandLineW
; Keep source text and token paths byte-oriented. Windows supplies
; at most 32768 UTF-16 code units, each using up to three UTF-8 bytes.
	mov	r8,rax
	lea	rsi,[command_line]
	mov	rdi,rsi
	winapi	WideCharToMultiByte,CP_UTF8,0,r8,-1,rdi,COMMAND_CAPACITY,0,0
	test	eax,eax
	jz	error_in_arguments
    get_argument:
	xor	ah,ah
      read_character:
	lodsb
	test	al,al
	jz	no_more_arguments
	cmp	al,22h
	je	switch_quote
	cmp	ax,20h
	je	end_argument
	stosb
	jmp	read_character
      end_argument:
	xor	al,al
	stosb
    find_next_argument:
	mov	al,[rsi]
	test	al,al
	jz	no_more_arguments
	cmp	al,20h
	jne	next_argument_found
	inc	rsi
	jmp	find_next_argument
    switch_quote:
	xor	ah,1
	jmp	read_character
    next_argument_found:
	cmp	al,'-'
	je	get_option
	cmp	al,'/'
	je	get_option
	cmp	[source_path],0
	je	get_source_path
	cmp	[output_path],0
	je	get_output_path
    error_in_arguments:
	or	al,-1
	retn
    get_source_path:
	mov	[source_path],rdi
	jmp	get_argument
    get_output_path:
	mov	[output_path],rdi
	jmp	get_argument
    no_more_arguments:
	cmp	[source_path],0
	je	error_in_arguments
	xor	al,al
	stosb
	retn
    get_option:
	inc	rsi
	lodsb
    if defined CONSOLE_VT
	cmp	al,'c'
	je	set_color_mode
	cmp	al,'C'
	je	set_color_mode
    end if
	cmp	al,'a'
	je	set_tree_arena
	cmp	al,'A'
	je	set_tree_arena
	cmp	al,'l'
	je	set_large_pages
	cmp	al,'L'
	je	set_large_pages
	cmp	al,'e'
	je	set_errors_limit
	cmp	al,'E'
	je	set_errors_limit
	cmp	al,'i'
	je	insert_initial_command
	cmp	al,'I'
	je	insert_initial_command
	cmp	al,'p'
	je	set_passes_limit
	cmp	al,'P'
	je	set_passes_limit
	cmp	al,'r'
	je	set_recursion_limit
	cmp	al,'R'
	je	set_recursion_limit
	cmp	al,'v'
	je	set_verbose_mode
	cmp	al,'V'
	je	set_verbose_mode
	cmp	al,'m'
	je	set_map_sources
	cmp	al,'M'
	je	set_map_sources
	cmp	al,'n'
	je	set_no_logo
	cmp	al,'N'
	jne	error_in_arguments
    set_map_sources:
	mov	[map_sources],1
	jmp	check_flag_end
    set_no_logo:
	or	[no_logo],-1
    check_flag_end:
	mov	al,[rsi]
	cmp	al,20h
	je	find_next_argument
	test	al,al
	jnz	error_in_arguments
	jmp	find_next_argument
    set_large_pages:
	mov	[use_large_pages],1
    set_tree_arena:
	cmp	[arena_bytes],0
	jne	error_in_arguments
	call	get_option_value
	jc	error_in_arguments
	test	edx,edx
	jz	error_in_arguments
	cmp	edx,MAX_BLOCK_SIZE shr 20
	ja	error_in_arguments
	shl	edx,20
	mov	[arena_bytes],edx
	jmp	find_next_argument
    if defined CONSOLE_VT
    set_color_mode:
	call	get_option_value
	jc	error_in_arguments
	cmp	edx,1
	ja	error_in_arguments
	inc	edx
	assert	COLOR_NEVER = 1 & COLOR_ALWAYS = 2
	mov	[color_mode],dl
	jmp	find_next_argument
    end if
    set_verbose_mode:
	call	get_option_value
	jc	error_in_arguments
	cmp	edx,2
	ja	error_in_arguments
	mov	[verbosity_level],dl
	jmp	find_next_argument
    set_errors_limit:
	call	get_option_value
	jc	error_in_arguments
	test	rdx,rdx
	jz	error_in_arguments
	mov	[maximum_number_of_errors],edx
	jmp	find_next_argument
    set_recursion_limit:
	call	get_option_value
	jc	error_in_arguments
	test	rdx,rdx
	jz	error_in_arguments
	mov	[maximum_depth_of_stack],edx
	jmp	find_next_argument
    set_passes_limit:
	call	get_option_value
	jc	error_in_arguments
	test	rdx,rdx
	jz	error_in_arguments
	mov	[maximum_number_of_passes],edx
	jmp	find_next_argument
    get_option_value:
	xor	eax,eax
	mov	rdx,rax
      find_option_value:
	cmp	byte [rsi],20h
	jne	get_option_digit
	inc	rsi
	jmp	find_option_value
      get_option_digit:
	lodsb
	cmp	al,20h
	je	option_value_ok
	test	al,al
	jz	option_value_ok
	sub	al,30h
	jc	invalid_option_value
	cmp	al,9
	ja	invalid_option_value
	imul	edx,10
	jo	invalid_option_value
	add	edx,eax
	jc	invalid_option_value
	jmp	get_option_digit
      option_value_ok:
	dec	rsi
	clc
	ret
      invalid_option_value:
	stc
	ret
    insert_initial_command:
	push	rdi
      find_command_segment:
	cmp	byte [rsi],20h
	jne	command_segment_found
	inc	rsi
	jmp	find_command_segment
      command_segment_found:
	xor	ah,ah
	cmp	byte [rsi],22h
	jne	measure_command_segment
	inc	rsi
	inc	ah
      measure_command_segment:
	mov	rbx,rsi
      scan_command_segment:
	mov	rcx,rsi
	mov	al,[rsi]
	test	al,al
	jz	command_segment_measured
	cmp	ax,20h
	je	command_segment_measured
	cmp	ax,22h
	je	command_segment_measured
	inc	rsi
	cmp	al,22h
	jne	scan_command_segment
      command_segment_measured:
	sub	rcx,rbx
	mov	rdi,[initial_commands]
	lea	rax,[rcx+2]
	test	rdi,rdi
	jz	allocate_initial_commands_buffer
	mov	edx,[initial_commands_length]
	add	rdi,rdx
	add	rax,rdx
	cmp	eax,[initial_commands_maximum_length]
	ja	grow_initial_commands_buffer
      copy_initial_command:
	xchg	rsi,rbx
	rep	movsb
	mov	rsi,rbx
	sub	rdi,[initial_commands]
	mov	[initial_commands_length],edi
	mov	al,[rsi]
	test	al,al
	jz	initial_command_ready
	cmp	al,20h
	jne	command_segment_found
      initial_command_ready:
	mov	rdi,[initial_commands]
	mov	r10d,[initial_commands_length]
	add	rdi,r10
	mov	ax,0Ah
	stosw
	inc	[initial_commands_length]
	pop	rdi
	jmp	find_next_argument
      allocate_initial_commands_buffer:
	push	rcx
	mov	rcx,rax
	call	malloc
	mov	[initial_commands],rax
	mov	[initial_commands_maximum_length],ecx
	mov	rdi,rax
	pop	rcx
	jmp	copy_initial_command
      grow_initial_commands_buffer:
	push	rcx
	mov	rcx,rax
	mov	rax,[initial_commands]
	call	realloc
	mov	[initial_commands],rax
	mov	[initial_commands_maximum_length],ecx
	mov	rdi,rax
	mov	r10d,[initial_commands_length]
	add	rdi,r10
	pop	rcx
	jmp	copy_initial_command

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
    if defined CONSOLE_VT
  include '../console_vt.inc'
    else
  include '../console.inc'
    end if

section '.bss' readable writeable

  include '../variables.inc'
    if defined CONSOLE_VT
  include '../variables_vt.inc'
  console_mode dd ?
  console_information rb 24
    end if

  align 8
  source_path dq ?
  output_path dq ?
  maximum_number_of_passes dd ?

  align 8
  initial_commands dq ?
  initial_commands_length dd ?
  initial_commands_maximum_length dd ?

  align 16
  arena_base dq ?
  arena_token dq ?
  requested_privilege rd 4
  previous_privilege rd 4
  privilege_length dd ?
  span_bias dd ?
  arena_bytes dd ?
  use_large_pages db ?
  map_sources db ?
  if ~ defined FASMG_ZEN4
    vector_bytes db ?
  end if
  align 8
  memory dq ?
  stdout dq ?
  stderr dq ?
  timestamp dq ?
  file_position dq ?
  transferred dd ?
  wide_path rw PATH_CAPACITY
  command_line rb COMMAND_CAPACITY

  align 8
  timer dq ?
  tenths dd ?
  verbosity_level db ?
  no_logo db ?

section '.data' data readable writeable
  security_cookie dq 02B992DDFA232h

section '.rdata' data readable
  ; IMAGE_LOAD_CONFIG_DIRECTORY64 through SEHandlerCount.
  data 10
    dd 70h
    db 54h dup 0
    dq security_cookie
    dq 0,0
  end data


data import

	library kernel32,'KERNEL32.DLL',advapi32,'ADVAPI32.DLL'

	import advapi32,\
	       OpenProcessToken,'OpenProcessToken',\
	       LookupPrivilegeValueW,'LookupPrivilegeValueW',\
	       AdjustTokenPrivileges,'AdjustTokenPrivileges'

	import kernel32,\
	       CloseHandle,'CloseHandle',\
	       GetConsoleMode,'GetConsoleMode',\
	       SetConsoleMode,'SetConsoleMode',\
	       GetConsoleScreenBufferInfo,'GetConsoleScreenBufferInfo',\
	       WriteConsoleW,'WriteConsoleW',\
	       CreateFile2,'CreateFile2',\
	       ExitProcess,'ExitProcess',\
	       GetCommandLineW,'GetCommandLineW',\
	       GetEnvironmentVariableW,'GetEnvironmentVariableW',\
	       GetStdHandle,'GetStdHandle',\
	       GetSystemTimePreciseAsFileTime,'GetSystemTimePreciseAsFileTime',\
	       GetTickCount64,'GetTickCount64',\
	       ReadFile,'ReadFile',\
	       SetFilePointerEx,'SetFilePointerEx',\
	       GetLargePageMinimum,'GetLargePageMinimum',\
	       GetLastError,'GetLastError',\
	       CreateFileMappingW,'CreateFileMappingW',\
	       MapViewOfFile,'MapViewOfFile',\
	       UnmapViewOfFile,'UnmapViewOfFile',\
	       VirtualAlloc,'VirtualAlloc',\
	       VirtualFree,'VirtualFree',\
	       GetProcessHeap,'GetProcessHeap',\
	       WriteFile,'WriteFile',\
	       HeapAlloc,'HeapAlloc',\
	       HeapReAlloc,'HeapReAlloc',\
	       HeapFree,'HeapFree',\
	       HeapSize,'HeapSize',\
	       WideCharToMultiByte,'WideCharToMultiByte',\
	       MultiByteToWideChar,'MultiByteToWideChar'

end data

  _lock_memory_name dw 'S','e','L','o','c','k','M','e','m','o','r','y','P','r','i','v','i','l','e','g','e',0
  _large_pages_failed db 'large-page arena unavailable (check size, memory and Lock pages in memory right)',0
  _privilege_restore_failed db 'could not restore process token privileges',0

  _logo db 'flat assembler  version g.',VERSION,' (Windows x64)',13,10,0

  _usage db 'Usage: fasmg source [output]',13,10
	 db 'Optional settings:',13,10
	 db '    -m          Map source files of at least 64 KiB for tokenization',13,10
	 db '    -a MiB      Initial symbol arena using ordinary pages',13,10
	 db '    -l MiB      Initial symbol arena using large pages (requires lock pages right)',13,10
	 db '    -e limit    Set the maximum number of displayed errors (default 1)',13,10
	 db '    -p limit    Set the maximum allowed number of passes (default 100)',13,10
	 db '    -r limit    Set the maximum depth of the stack (default 10000)',13,10
	 db '    -v flag     Enable or disable showing all lines from the stack (default 0)',13,10
    if defined CONSOLE_VT
	 db '    -c flag     Disable or force color diagnostics (default on a terminal only)',13,10
    end if
	 db '    -i command  Insert instruction at the beginning of source',13,10
	 db '    -n          Do not show logo nor summary',13,10
	 db 0

  _pass db ' pass, ',0
  _passes db ' passes, ',0
  _dot db '.'
  _seconds db ' seconds, ',0
  _byte db ' byte.',0
  _bytes db ' bytes.',0

  _write_failed db 'failed to write the output file',0
  _out_of_memory db 'not enough memory to complete the assembly',0
  _code_cannot_be_generated db 'could not generate code within the allowed number of passes',0

  include '../tables.inc'
  include '../messages.inc'
    if defined CONSOLE_VT
  include '../messages_vt.inc'
  _no_color dw 'N','O','_','C','O','L','O','R',0
    end if

; Single language-neutral RT_MANIFEST. Fixed directory timestamps
; keep the native build identical across different invocations.
section '.rsrc' resource data readable
  root_directory:
    dd 0,0,0,1 shl 16
    dd 24,80000000h + type_directory - root_directory
  type_directory:
    dd 0,0,0,1 shl 16
    dd 1,80000000h + language_directory - root_directory
  language_directory:
    dd 0,0,0,1 shl 16
    dd 0,manifest_entry - root_directory
  manifest_entry:
    dd RVA manifest,manifest_end - manifest,65001,0
  manifest:
    file 'fasmg.manifest'
  manifest_end:

section '.reloc' fixups data readable discardable
