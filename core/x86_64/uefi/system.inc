; Services for the core, on top of the UEFI shell and boot services.
;
; Firmware has neither address reservations nor a process that owns the
; memory. All workspaces therefore get equal parts of one allocation, which
; cannot grow, and every page is returned by system_shutdown.

LINE_FEED equ 13,10

macro emit_include_name
	dw 'I','N','C','L','U','D','E',0
end macro

; Any 32-bit size may be requested. The spans set a lower limit.
MAX_BLOCK_SIZE = 0FFFFFFF0h

SPANS = 11				; ten workspaces and the output table
SPAN_LIMIT = 256 shl 20
SPAN_MINIMUM = 1 shl 20

SMALL_BLOCK = 10000h			; larger blocks are page allocations
POOL_SIZE = 100000h
REGION_HEADER = 64

PATH_CAPACITY = 1000h
TEXT_CAPACITY = 200h

BLOCK_CAPACITY equ rax-16		; dword in front of every block

struct Region
	next dq ?
	previous dq ?
	pages dq ?
ends

EFI_UNSUPPORTED = 1 shl 63 + 3
EFI_ABORTED = 1 shl 63 + 21

virtual at 0				; EFI_SYSTEM_TABLE
	System:
	rb 88
	.RuntimeServices dq ?
	.BootServices dq ?
end virtual

virtual at 24				; EFI_BOOT_SERVICES
	Boot:
	rq 2
	.AllocatePages dq ?
	.FreePages dq ?
	rq 8
	.CheckEvent dq ?
	rq 3
	.HandleProtocol dq ?
	rq 12
	.SetWatchdogTimer dq ?
	rq 7
	.LocateProtocol dq ?
end virtual

virtual at 24				; EFI_RUNTIME_SERVICES
	Runtime:
	.GetTime dq ?
end virtual

virtual at 0				; EFI_SHELL_PARAMETERS_PROTOCOL
	Parameters:
	.Argv dq ?
	.Argc dq ?
	.StdIn dq ?
	.StdOut dq ?
	.StdErr dq ?
end virtual

virtual at 0				; EFI_SHELL_PROTOCOL
	Shell:
	rq 1
	.GetEnv dq ?
	rq 22
	.OpenFileByName dq ?
	.CloseFile dq ?
	.CreateFile dq ?
	.ReadFile dq ?
	.WriteFile dq ?
	rq 1
	.DeleteFileByName dq ?
	.GetFilePosition dq ?
	.SetFilePosition dq ?
	rq 3
	.GetFileSize dq ?
	rq 2
	.ExecutionBreak dq ?
end virtual

assert Boot.HandleProtocol = 152 & Boot.SetWatchdogTimer = 256 & Boot.LocateProtocol = 320
assert Shell.OpenFileByName = 192 & Shell.GetFileSize = 288 & Shell.ExecutionBreak = 312

; Call a function of the table in R14. Firmware preserves R12 to R15.
macro efi function*,args&
	mov	r15,rsp
	and	rsp,-16
	fastcall qword [r14+function],args
	mov	rsp,r15
end macro

system_init:
; in: RCX = image handle, RDX - system table
; out: CF set when there is no shell with the services needed here
	mov	[image],rcx
	mov	rax,[rdx+System.RuntimeServices]
	mov	[runtime],rax
	mov	r14,[rdx+System.BootServices]
	mov	[boot],r14
	efi	Boot.SetWatchdogTimer,0,0,0,0
	lea	r12,[parameters_protocol]
	lea	r13,[parameters]
	efi	Boot.HandleProtocol,[image],r12,r13
	test	rax,rax
	jnz	system_not_supported
	lea	r12,[shell_protocol]
	lea	r13,[shell]
	efi	Boot.LocateProtocol,r12,0,r13
	test	rax,rax
	jnz	system_not_supported
	mov	[vector_bytes],16	; what every x64 firmware enables
	call	read_clock
	clc
	retn
    system_not_supported:
	stc
	retn

reserve_memory:
; Find the largest size for the spans that leaves as much memory again for
; everything else. out: CF set when there is not enough for a small source
	mov	[span_size],SPAN_LIMIT
	mov	r14,[boot]
    try_span_size:
	mov	r12d,[span_size]
	imul	r12,2*SPANS
	shr	r12,12
	lea	r13,[spans]
	efi	Boot.AllocatePages,0,2,r12,r13
	test	rax,rax
	jnz	reduce_span_size
	mov	r13,[spans]
	efi	Boot.FreePages,r13,r12
	shr	r12,1
	mov	[span_pages],r12
	lea	r13,[spans]
	efi	Boot.AllocatePages,0,2,r12,r13
	test	rax,rax
	jz	memory_reserved
    reduce_span_size:
	and	[span_pages],0
	shr	[span_size],1
	cmp	[span_size],SPAN_MINIMUM
	jae	try_span_size
	stc
	retn
    memory_reserved:
	; The output table has to start with zeros. Other systems clear pages.
	mov	rdi,[spans]
	mov	rcx,[span_pages]
	shl	rcx,9
	xor	eax,eax
	rep	stosq
	clc
	retn

system_shutdown:
; Return every page and a file that was open when the assembly was abandoned.
	mov	rbx,[open_file]
	test	rbx,rbx
	jz	release_regions
	call	close
    release_regions:
	mov	rax,[regions]
	test	rax,rax
	jz	regions_released
	call	release_region
	jmp	release_regions
    regions_released:
	mov	r12,[span_pages]
	test	r12,r12
	jz	spans_released
	mov	r14,[boot]
	efi	Boot.FreePages,[spans],r12
    spans_released:
	retn

check_break:
; out: CF set when the user pressed Ctrl+C in the shell
	mov	r14,[shell]
	mov	r12,[r14+Shell.ExecutionBreak]
	mov	r14,[boot]
	efi	Boot.CheckEvent,r12
	cmp	rax,1
	retn

; Memory

allocate_span:
; out: RAX - span, ECX = its size, all of it usable
; preserves: RBX, RSI, RDI
	mov	eax,[spans_used]
	cmp	eax,SPANS
	jae	out_of_memory
	inc	[spans_used]
	mov	ecx,[span_size]
	mov	edx,eax
	imul	rax,rcx
	add	rax,[spans]
	; Keep the most active lines of the spans in different cache sets.
	imul	edx,5*64
	add	rax,rdx
	sub	ecx,1000h
	retn
extend_span:
	jmp	out_of_memory
release_span:
	retn

allocate_region:
; in: RSI = bytes including REGION_HEADER, a multiple of 4096
; out: RAX - region
	mov	r14,[boot]
	mov	r12,rsi
	shr	r12,12
	lea	r13,[region]
	efi	Boot.AllocatePages,0,2,r12,r13
	test	rax,rax
	jnz	out_of_memory
	mov	rax,[region]
	mov	[rax+Region.pages],r12
	and	[rax+Region.previous],0
	mov	rdx,[regions]
	mov	[rax+Region.next],rdx
	mov	[regions],rax
	test	rdx,rdx
	jz	region_linked
	mov	[rdx+Region.previous],rax
    region_linked:
	retn

release_region:
; in: RAX - region
	mov	rcx,[rax+Region.next]
	mov	rdx,[rax+Region.previous]
	test	rcx,rcx
	jz	next_region_linked
	mov	[rcx+Region.previous],rdx
    next_region_linked:
	test	rdx,rdx
	jz	first_region_released
	mov	[rdx+Region.next],rcx
	jmp	region_unlinked
    first_region_released:
	mov	[regions],rcx
    region_unlinked:
	mov	r12,[rax+Region.pages]
	mov	r13,rax
	mov	r14,[boot]
	efi	Boot.FreePages,r13,r12
	retn

; The 16 bytes in front of a block hold its capacity. A block of up to 64 KiB
; with this header is a power of two, carved from a pool and kept in a list
; after its release. A larger one has a region of its own.

malloc:
malloc_fixed:
malloc_growable:
; in: RCX = size
; out: RAX - block, RCX = its capacity
; preserves: RBX, RDX, RSI, RDI
	mov	eax,MAX_BLOCK_SIZE
	cmp	rcx,rax
	ja	out_of_memory
	push	rbx rdx rsi
	lea	rsi,[rcx+16]
	cmp	rsi,SMALL_BLOCK
	ja	allocate_large_block
	cmp	esi,32
	jae	class_size_ok
	mov	esi,32
    class_size_ok:
	dec	esi
	bsr	ecx,esi
	inc	ecx
	mov	esi,1
	shl	esi,cl
	lea	rbx,[free_blocks]
	lea	rbx,[rbx+rcx*8]
	mov	rax,[rbx]
	test	rax,rax
	jz	carve_block
	mov	rdx,[rax]
	mov	[rbx],rdx
	jmp	block_ready
    carve_block:
	cmp	[pool_left],rsi
	jae	pool_ready
	push	rsi
	mov	esi,POOL_SIZE
	call	allocate_region
	pop	rsi
	add	rax,REGION_HEADER
	mov	[pool],rax
	mov	[pool_left],POOL_SIZE-REGION_HEADER
    pool_ready:
	mov	rax,[pool]
	add	[pool],rsi
	sub	[pool_left],rsi
	add	rax,16
    block_ready:
	lea	rcx,[rsi-16]
	mov	[BLOCK_CAPACITY],ecx
	pop	rsi rdx rbx
	retn
    allocate_large_block:
	add	rsi,REGION_HEADER+0FFFh
	and	rsi,-1000h
	call	allocate_region
	lea	rcx,[rsi-(REGION_HEADER+16)]
	mov	edx,MAX_BLOCK_SIZE
	cmp	rcx,rdx
	cmova	rcx,rdx
	add	rax,REGION_HEADER+16
	mov	[BLOCK_CAPACITY],ecx
	pop	rsi rdx rbx
	retn

realloc:
; in: RAX - block, RCX = new size
; out: RAX - block, RCX = its capacity
; preserves: RBX, RSI, RDI
	cmp	ecx,[BLOCK_CAPACITY]
	jbe	block_is_sufficient
	push	rsi rdi rax
	call	malloc
	mov	rsi,[rsp]
	mov	rdi,rax
	mov	r8,rax
	mov	r9,rcx
	mov	ecx,[rsi-16]
	rep	movsb
	pop	rax
	push	r8 r9
	call	mfree
	pop	rcx rax rdi rsi
	retn
    block_is_sufficient:
	mov	ecx,[BLOCK_CAPACITY]
	retn

mfree:
; in: RAX - block
; out: CF set for an invalid pointer
; preserves: RBX, RSI, RDI
	lea	rcx,[rax-1]
	cmp	rcx,-3
	ja	interface_error
	mov	ecx,[BLOCK_CAPACITY]
	add	ecx,16
	jc	free_large_block
	cmp	ecx,SMALL_BLOCK
	ja	free_large_block
	bsr	ecx,ecx
	lea	rdx,[free_blocks]
	mov	r8,[rdx+rcx*8]
	mov	[rax],r8
	mov	[rdx+rcx*8],rax
	clc
	retn
    free_large_block:
	sub	rax,REGION_HEADER+16
	call	release_region
	clc
	retn

; Text

decode_character:
; in: RSI - UTF-8
; out: RSI advanced, EAX = UTF-16 unit, "?" when there is no single one
; preserves: RBX, RCX, RDI
	movzx	eax,byte [rsi]
	inc	rsi
	test	al,al
	js	decode_sequence
	retn
    decode_sequence:
	mov	edx,eax
	mov	eax,'?'
	sub	edx,0C2h
	jc	character_decoded
	cmp	edx,0F0h-0C2h
	jae	character_decoded
	add	edx,0C2h
	mov	r8d,edx
	and	r8d,1Fh
	cmp	edx,0E0h
	jb	decode_last_byte
	and	r8d,0Fh
	movzx	edx,byte [rsi]
	xor	edx,80h
	cmp	edx,40h
	jae	character_decoded
	inc	rsi
	shl	r8d,6
	or	r8d,edx
    decode_last_byte:
	movzx	edx,byte [rsi]
	xor	edx,80h
	cmp	edx,40h
	jae	character_decoded
	inc	rsi
	shl	r8d,6
	lea	eax,[r8+rdx]
    character_decoded:
	retn

encode_string:
; in: RSI - UTF-16 string, RDI - buffer, R9 - its end
; out: RDI - behind the terminating zero
; note: characters that do not fit are dropped
	movzx	eax,word [rsi]
	add	rsi,2
	lea	rdx,[rdi+4]
	cmp	rdx,r9
	jae	string_encoded
	test	eax,eax
	jz	string_encoded
	cmp	eax,80h
	jb	last_byte
	cmp	eax,800h
	jb	two_bytes
	mov	edx,eax
	shr	edx,12
	or	dl,0E0h
	mov	[rdi],dl
	inc	rdi
	mov	edx,eax
	shr	edx,6
	and	dl,3Fh
	or	dl,80h
	jmp	next_to_last_byte
    two_bytes:
	mov	edx,eax
	shr	edx,6
	or	dl,0C0h
    next_to_last_byte:
	mov	[rdi],dl
	inc	rdi
	and	al,3Fh
	or	al,80h
    last_byte:
	stosb
	jmp	encode_string
    string_encoded:
	xor	al,al
	stosb
	retn

display_string:
; in: RSI - UTF-8, ECX = length or 0 when a zero byte ends it
; preserves: RBX
	mov	rax,[parameters]
	mov	rax,[rax+Parameters.StdOut]
	jmp	write_text
display_error_string:
	mov	rax,[parameters]
	mov	rax,[rax+Parameters.StdErr]
    write_text:
	push	rbx
	mov	[text_file],rax
	test	ecx,ecx
	jnz	text_measured
	mov	rdi,rsi
	xor	al,al
	or	rcx,-1
	repne	scasb
	not	rcx
	dec	rcx
    text_measured:
	mov	ecx,ecx
	lea	rbx,[rsi+rcx]
    next_portion:
	lea	rdi,[text]
	lea	rcx,[rdi+2*TEXT_CAPACITY-6]
    convert_text:
	cmp	rsi,rbx
	jae	write_portion
	cmp	rdi,rcx
	jae	write_portion
	call	decode_character
	cmp	al,10
	jne	store_character
	cmp	[last_character],13
	je	store_character
	mov	word [rdi],13
	add	rdi,2
    store_character:
	mov	[last_character],ax
	stosw
	jmp	convert_text
    write_portion:
	lea	r12,[text]
	; The console ignores the length and stops at a zero.
	mov	word [rdi],0
	sub	rdi,r12
	jz	text_written
	mov	[transferred],rdi
	lea	r13,[transferred]
	mov	r14,[shell]
	efi	Shell.WriteFile,[text_file],r13,r12
	jmp	next_portion
    text_written:
	pop	rbx
	retn

get_environment_variable:
; in: RSI - UTF-16 name, RDI - UTF-8 buffer, ECX = its size or 0
; out: EAX = size of the value with its terminating zero
	push	rsi rdi rcx
	; A debug build of the shell insists on an even address.
	lea	rdi,[text]
	mov	r12,rdi
    copy_variable_name:
	lodsw
	stosw
	test	ax,ax
	jnz	copy_variable_name
	mov	r14,[shell]
	efi	Shell.GetEnv,r12
	mov	rsi,rax
	lea	rdi,[path]
	lea	r9,[path+PATH_CAPACITY*2]
	test	rax,rax
	jnz	encode_variable
	lea	rsi,[empty_string]
    encode_variable:
	call	encode_string
	lea	rsi,[path]
	sub	rdi,rsi
	mov	eax,edi
	pop	rcx rdi
	cmp	ecx,eax
	jb	variable_copied
	mov	ecx,eax
	rep	movsb
    variable_copied:
	pop	rsi
	retn

; Files

prepare_path:
; in: RDX - UTF-8
; out: R12 - UTF-16 in "path", CF set when it does not fit
	push	rsi rdi
	mov	rsi,rdx
	lea	rdi,[path]
	lea	rcx,[rdi+PATH_CAPACITY*2]
    convert_path:
	cmp	rdi,rcx
	jae	path_too_long
	call	decode_character
	cmp	al,'/'
	jne	path_character_ok
	mov	al,'\'
    path_character_ok:
	stosw
	test	eax,eax
	jnz	convert_path
	clc
    path_too_long:
	cmc
	sbb	eax,eax
	lea	r12,[path]
	pop	rdi rsi
	add	eax,1
	cmc
	retn

open:
; in: RDX - path
; out: RBX = file, CF set on failure
; preserves: RSI, RDI
	call	prepare_path
	jc	interface_error
	lea	r13,[open_file]
	mov	r14,[shell]
	efi	Shell.OpenFileByName,r12,r13,1
	jmp	file_opened
create:
	call	prepare_path
	jc	interface_error
	mov	r14,[shell]
	; CreateFile keeps the contents of a file that exists.
	efi	Shell.DeleteFileByName,r12
	lea	r13,[open_file]
	efi	Shell.CreateFile,r12,0,r13
    file_opened:
	test	rax,rax
	jnz	file_not_opened
	mov	rbx,[open_file]
	clc
	retn
    file_not_opened:
	and	[open_file],0
    interface_error:
	stc
	retn
close:
	and	[open_file],0
	mov	r14,[shell]
	efi	Shell.CloseFile,rbx
	retn
read:
; in: RBX = file, RDX - buffer, ECX = length
; out: CF set unless all of it was transferred
; preserves: RBX, RSI, RDI
	mov	r12d,Shell.ReadFile
	jmp	transfer
write:
	mov	r12d,Shell.WriteFile
    transfer:
	mov	eax,ecx
	test	eax,eax
	jz	transfer_complete
	mov	[transferred],rax
	mov	r13,rax
	mov	r10,rdx
	lea	r11,[transferred]
	mov	r14,[shell]
	efi	r12,rbx,r11,r10
	test	rax,rax
	jnz	interface_error
	cmp	[transferred],r13
	jne	interface_error
    transfer_complete:
	clc
	retn
lseek:
; in: RBX = file, CL = origin (0 start, 1 current, 2 end), EDX:EAX = displacement
; out: EDX:EAX = position, CF set on failure
; preserves: RBX, RSI, RDI
	shl	rdx,32
	mov	r13d,eax
	or	r13,rdx
	mov	r14,[shell]
	test	cl,cl
	jz	set_position
	lea	r12,[transferred]
	cmp	cl,1
	je	get_position
	efi	Shell.GetFileSize,rbx,r12
	jmp	add_origin
    get_position:
	efi	Shell.GetFilePosition,rbx,r12
    add_origin:
	test	rax,rax
	jnz	interface_error
	add	r13,[transferred]
    set_position:
	efi	Shell.SetFilePosition,rbx,r13
	test	rax,rax
	jnz	interface_error
	mov	eax,r13d
	mov	rdx,r13
	shr	rdx,32
	clc
	retn

map_source:
	xor	eax,eax
unmap_source:
initialize_tree_arena:
release_tree_arena:
	retn

; Time

read_clock:
	mov	r14,[runtime]
	lea	r12,[clock]
	efi	Runtime.GetTime,r12,0
	test	rax,rax
	jnz	clock_read
	; Count days from 1 March 0000, so that a leap day ends its year.
	movzx	eax,word [clock]
	movzx	ecx,byte [clock+2]
	sub	ecx,3
	jnc	year_ok
	add	ecx,12
	dec	eax
    year_ok:
	imul	ecx,153
	add	ecx,2
	mov	r8d,eax
	mov	eax,ecx
	xor	edx,edx
	mov	ecx,5
	div	ecx
	movzx	ecx,byte [clock+3]
	lea	r9d,[rax+rcx-1]
	imul	eax,r8d,365
	add	r9d,eax
	mov	eax,r8d
	shr	eax,2
	add	r9d,eax
	mov	eax,r8d
	xor	edx,edx
	mov	ecx,100
	div	ecx
	sub	r9d,eax
	shr	eax,2
	lea	eax,[r9+rax-719468]
	imul	rax,24*60
	movsx	rcx,word [clock+12]	; minutes west of UTC, or 2047
	cmp	ecx,2047
	je	zone_ok
	add	rax,rcx
    zone_ok:
	movzx	ecx,byte [clock+4]
	imul	ecx,60
	add	rax,rcx
	movzx	ecx,byte [clock+5]
	add	rax,rcx
	imul	rax,60
	movzx	ecx,byte [clock+6]
	add	rax,rcx
	mov	[timestamp],rax
    clock_read:
	retn

get_timestamp:
; out: EDX:EAX = seconds since 1970
	mov	eax,dword [timestamp]
	mov	edx,dword [timestamp+4]
	retn
