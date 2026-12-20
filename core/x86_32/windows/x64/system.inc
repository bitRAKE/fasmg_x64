LINE_FEED equ 13,10

struct MEMORY_BASIC_INFORMATION
	BaseAddress dq ?
	AllocationBase dq ?
	AllocationProtect dd ?
	PartitionId dw ?
	reserved dw ?
	RegionSize dq ?
	State dd ?
	Protect dd ?
	Kind dd ?
	padding dd ?
ends
assert sizeof.MEMORY_BASIC_INFORMATION = 48

system_init:
	winapi	GetStdHandle,STD_OUTPUT_HANDLE
	mov	[stdout],rax
	winapi	GetStdHandle,STD_ERROR_HANDLE
	mov	[stderr],rax
	winapi	GetSystemTimeAsFileTime,timestamp
	mov	rax,[timestamp]
	mov	rcx,116444736000000000
	sub	rax,rcx
	xor	edx,edx
	mov	ecx,10000000
	div	rcx
	mov	[timestamp],rax
	retn

get_timestamp:
	mov	eax,dword [timestamp]
	mov	edx,dword [timestamp+4]
	retn

; malloc.inc keeps all its arenas until process exit. Only allocate
; complete ranges whose one-past-end pointer fits in a core dword.
; ECX = minimum size -> EAX = address, ECX = actual size or zero.
valloc:
	add	ecx,0FFFFh
	jc	allocation_failed
	and	ecx,-10000h
	cmp	ecx,100000h
	jae	arena_size_ready
	mov	ecx,100000h
    arena_size_ready:
	mov	r12d,ecx
	mov	r13d,10000h
    find_arena:
	mov	eax,r13d
	add	eax,r12d
	jc	allocation_failed
	winapi	VirtualQuery,r13,region,sizeof.MEMORY_BASIC_INFORMATION
	test	rax,rax
	jz	allocation_failed
	mov	r14,[region.BaseAddress]
	add	r14,[region.RegionSize]
	cmp	[region.State],MEM_FREE
	jne	next_region
	mov	rax,r14
	sub	rax,r13
	cmp	rax,r12
	jb	next_region
	winapi	VirtualAlloc,r13,r12,MEM_RESERVE or MEM_COMMIT,PAGE_READWRITE
	test	rax,rax
	jz	allocation_failed
	mov	ecx,r12d
	retn
    next_region:
	lea	r13,[r14+0FFFFh]
	and	r13,-10000h
	mov	rax,r13
	shr	rax,32
	jz	find_arena
    allocation_failed:
	xor	ecx,ecx
	retn

; RBX holds the full HANDLE between open/create and close. The engine
; treats it as opaque and its register pushes preserve all 64 bits.
open:
	winapi	CreateFile,edx,GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,0,0
	jmp	file_opened
create:
	winapi	CreateFile,edx,GENERIC_WRITE,0,0,CREATE_ALWAYS,0,0
    file_opened:
	cmp	rax,INVALID_HANDLE_VALUE
	je	interface_error
	mov	rbx,rax
	clc
	retn
    interface_error:
	stc
	retn

write:
	mov	r12d,ecx
	winapi	WriteFile,rbx,rdx,r12d,transferred,0
	jmp	check_transfer
read:
	mov	r12d,ecx
	winapi	ReadFile,rbx,rdx,r12d,transferred,0
    check_transfer:
	test	eax,eax
	jz	interface_error
	cmp	r12d,[transferred]
	jne	interface_error
	clc
	retn
close:
	winapi	CloseHandle,rbx
	retn
lseek:
; CL = method, EDX:EAX = signed displacement -> EDX:EAX = position
	movzx	r9d,cl
	shl	rdx,32
	mov	eax,eax
	or	rdx,rax
	winapi	SetFilePointerEx,rbx,rdx,file_position,r9d
	test	eax,eax
	jz	interface_error
	mov	eax,dword [file_position]
	mov	edx,dword [file_position+4]
	clc
	retn

display_string:
	mov	r12,[stdout]
	jmp	write_string
display_error_string:
	mov	r12,[stderr]
    write_string:
	test	ecx,ecx
	jnz	write_portion
	xor	al,al
	mov	edi,esi
	or	ecx,-1
	repne	scasb
	not	ecx
	dec	ecx
    write_portion:
	mov	r13d,ecx
	mov	edi,esi
    next_portion:
	mov	r8d,51200
	cmp	r13d,r8d
	cmovb	r8d,r13d
	winapi	WriteFile,r12,rdi,r8d,transferred,0
	test	eax,eax
	jz	display_done
	mov	eax,[transferred]
	test	eax,eax
	jz	display_done
	add	edi,eax
	sub	r13d,eax
	ja	next_portion
    display_done:
	retn

get_environment_variable:
; ESI = name, EDI = buffer, ECX = capacity. Return size including NUL.
	mov	r12d,ecx
	winapi	GetEnvironmentVariable,esi,edi,r12d
	test	r12d,r12d
	jnz	copy_environment_variable
	; A missing variable still needs a byte for the empty string.
	test	eax,eax
	jnz	environment_variable_ready
	inc	eax
	retn
    copy_environment_variable:
	cmp	eax,r12d
	jae	environment_variable_ready
	mov	byte [edi+eax],0
	inc	eax
    environment_variable_ready:
	retn
