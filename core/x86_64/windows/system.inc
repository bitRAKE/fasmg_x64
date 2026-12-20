LINE_FEED equ 13,10

macro emit_include_name
	dw 'I','N','C','L','U','D','E',0
end macro

; Constants used by the Windows host. No Win32 structure layouts.
INVALID_HANDLE_VALUE = -1
STD_OUTPUT_HANDLE = -11
STD_ERROR_HANDLE = -12
GENERIC_READ = 80000000h
GENERIC_WRITE = 40000000h
FILE_SHARE_READ = 1
CREATE_ALWAYS = 2
OPEN_EXISTING = 3
CP_UTF8 = 65001
PATH_CAPACITY = 32768
COMMAND_CAPACITY = 3*PATH_CAPACITY

system_init:
	; RBP is the character translation table throughout the core.
	lea	rbp,[characters]
	winapi	GetProcessHeap
	mov	[memory],rax
	winapi	GetStdHandle,STD_OUTPUT_HANDLE
	mov	[stdout],rax
	winapi	GetStdHandle,STD_ERROR_HANDLE
	mov	[stderr],rax
	winapi	GetSystemTimePreciseAsFileTime,timestamp
	mov	rax,[timestamp]
	mov	rcx,116444736000000000
	sub	rax,rcx
	xor	edx,edx
	mov	ecx,10000000
	div	rcx
	mov	[timestamp],rax
	retn

 ; Select a common width for integer reductions and byte operations.
 ; The optional build cap can only lower the host's detected capability.
select_vector_width:
	mov	[vector_bytes],16
	xor	eax,eax
	cpuid
	cmp	eax,7
	jb	vector_ready
	mov	eax,1
	cpuid
	and	ecx,18000000h		; OSXSAVE and AVX
	cmp	ecx,18000000h
	jne	vector_ready
	xor	ecx,ecx
	xgetbv
	mov	r8d,eax
	and	eax,6
	cmp	eax,6			; XMM and YMM enabled by the OS
	jne	vector_ready
	mov	eax,7
	xor	ecx,ecx
	cpuid
	test	ebx,1 shl 5		; AVX2
	jz	vector_ready
	mov	[vector_bytes],32
	and	r8d,0E6h
	cmp	r8d,0E6h		; opmask, ZMM high halves and ZMM16..31
	jne	vector_ready
	and	ebx,40010000h
	cmp	ebx,40010000h		; AVX512F and AVX512BW
	jne	vector_ready
	mov	[vector_bytes],64
    vector_ready:
    if defined VECTOR_LIMIT
	assert	VECTOR_LIMIT = 128 | VECTOR_LIMIT = 256 | VECTOR_LIMIT = 512
	cmp	[vector_bytes],VECTOR_LIMIT shr 3
	jbe	vector_capped
	mov	[vector_bytes],VECTOR_LIMIT shr 3
      vector_capped:
    end if
	retn

get_timestamp:
	mov	eax,dword [timestamp]
	mov	edx,dword [timestamp+4]
	retn

; Sizes of individual buffers are dwords. Pointers and the aggregate
; size of the process heap have no such restriction.
MAX_BLOCK_SIZE = 0FFFFFFF0h

; Stable 4 GiB address ranges for dword-sized workspaces. Windows backs
; committed pages on first touch. No core cursors need relocation.
allocate_span:
	; Separate concurrently hot prefixes by five cache lines. One extra
	; page covers any bias and page rounding throughout the reservation.
	mov	r13d,[span_bias]
	and	r13d,0FC0h
	add	[span_bias],5*64
	mov	r12,100001000h
	winapi	VirtualAlloc,0,r12,MEM_RESERVE,PAGE_READWRITE
	test	rax,rax
	jz	out_of_memory
	mov	r12,rax
	lea	r14,[r13+1000h]
	winapi	VirtualAlloc,r12,r14,MEM_COMMIT,PAGE_READWRITE
	test	rax,rax
	jz	out_of_memory
	add	rax,r13
	mov	ecx,1000h
	retn
extend_span:
; RAX = base, RDX = old end, RCX = minimum new size. Return new end in RAX.
	mov	r12d,MAX_BLOCK_SIZE
	cmp	rcx,r12
	ja	out_of_memory
	add	rcx,0FFFFh
	and	rcx,-10000h
	lea	r13,[rax+rcx]
	cmp	rcx,r12
	cmovb	r12,rcx
	add	r12,rax
	lea	r14,[rdx+0FFFh]
	and	r14,-1000h
	sub	r13,r14
	winapi	VirtualAlloc,r14,r13,MEM_COMMIT,PAGE_READWRITE
	test	rax,rax
	jz	out_of_memory
	mov	rax,r12
	retn
release_span:
	mov	r12,rax
	and	r12,-1000h		; undo the sub-page bias
	winapi	VirtualFree,r12,0,MEM_RELEASE
	retn

malloc:
malloc_fixed:
malloc_growable:
	call	round_allocation
	winapi	HeapAlloc,[memory],0,r12
    if defined VERIFY_MEMORY
	test	rax,rax
	jz	out_of_memory
	mov	r13,rax
	mov	r14,rdi
	mov	rdi,rax
	mov	rcx,r12
	mov	al,0CCh
	rep	stosb
	mov	rdi,r14
	mov	rax,r13
    end if
    allocated:
	test	rax,rax
	jz	out_of_memory
    if defined VERIFY_HIGH_ADDRESSES
	mov	rdx,rax
	shr	rdx,32
	jz	verification_failed
    end if
	mov	ecx,r12d
	retn
realloc:
    if defined VERIFY_MEMORY
	; Always move the block and spoil the old copy, so that any pointer
	; kept across the call yields a visible error.
	push	rsi rdi rax
	call	malloc
	mov	rdi,rax
	mov	rsi,[rsp]
	winapi	HeapSize,[memory],0,rsi
	mov	ecx,r12d
	cmp	rax,rcx
	cmovb	rcx,rax
	mov	rdx,rdi
	rep	movsb
	mov	rax,[rsp]
	mov	[rsp],rdx
	call	mfree
	pop	rax rdi rsi
	mov	ecx,r12d
	retn
    else
	call	round_allocation
	mov	r8,rax
	winapi	HeapReAlloc,[memory],0,r8,r12
	jmp	allocated
    end if
    round_allocation:
	; Check all 64 bits before rounding into a dword capacity.
	mov	r12d,MAX_BLOCK_SIZE
	cmp	rcx,r12
	ja	out_of_memory
	lea	r12,[rcx+15]
	and	r12,-16
	jnz	allocation_size_ready
	mov	r12d,16
    allocation_size_ready:
	retn
mfree:
	test	rax,rax
	jz	interface_error
	cmp	rax,-1
	je	interface_error
    if defined VERIFY_MEMORY
	mov	r14,rax
	winapi	HeapSize,[memory],0,r14
	mov	rcx,rax
	mov	r13,rdi
	mov	rdi,r14
	mov	al,0DDh
	rep	stosb
	mov	rdi,r13
	mov	rax,r14
    end if
	mov	r8,rax
	winapi	HeapFree,[memory],0,r8
	cmp	eax,1
	retn

open:
	mov	r12d,GENERIC_READ
	mov	r13d,FILE_SHARE_READ
	mov	r14d,OPEN_EXISTING
	jmp	open_path
create:
	mov	r12d,GENERIC_WRITE
	xor	r13d,r13d
	mov	r14d,CREATE_ALWAYS
    open_path:
	mov	r8,rdx
	lea	r10,[wide_path]
	winapi	MultiByteToWideChar,CP_UTF8,0,r8,-1,r10,PATH_CAPACITY
	test	eax,eax
	jz	interface_error
	winapi	CreateFile2,wide_path,r12d,r13d,r14d,0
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
; RBX = open input (no write sharing). Return a read-only view or zero.
PAGE_READONLY = 2
FILE_MAP_READ = 4
map_source:
	winapi	CreateFileMappingW,rbx,0,PAGE_READONLY,0,0,0
	test	rax,rax
	jz	map_source_done
	mov	r12,rax
	winapi	MapViewOfFile,r12,FILE_MAP_READ,0,0,0
	mov	r13,rax
	winapi	CloseHandle,r12
	mov	rax,r13
    map_source_done:
	retn
unmap_source:
	winapi	UnmapViewOfFile,[source_text]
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
	mov	rdi,rsi
	or	ecx,-1
	repne	scasb
	not	ecx
	dec	ecx
    write_portion:
	mov	r13d,ecx
	mov	rdi,rsi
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
	add	rdi,rax
	sub	r13d,eax
	ja	next_portion
    display_done:
	retn

get_environment_variable:
; RSI = UTF-16 name, RDI = UTF-8 destination, ECX = capacity or zero.
; Return the required byte count including the NUL.
	mov	r12d,ecx
	lea	r13,[wide_path]
	winapi	GetEnvironmentVariableW,rsi,r13,PATH_CAPACITY
	test	eax,eax
	jz	empty_variable
	cmp	eax,PATH_CAPACITY
	jae	out_of_memory
	winapi	WideCharToMultiByte,CP_UTF8,0,r13,-1,rdi,r12,0,0
	test	eax,eax
	jz	out_of_memory
	retn
    empty_variable:
	mov	eax,1
	test	r12d,r12d
	jz	empty_variable_ready
	mov	byte [rdi],0
    empty_variable_ready:
	retn

; The initial symbol arena has process-wide lifetime and never moves.
; Keep it outside tree_blocks, whose links are owned by HeapFree.
MEM_COMMIT = 1000h
MEM_RESERVE = 2000h
MEM_RELEASE = 8000h
MEM_LARGE_PAGES = 20000000h
PAGE_READWRITE = 4
TOKEN_QUERY = 8
TOKEN_ADJUST_PRIVILEGES = 20h
SE_PRIVILEGE_ENABLED = 2

initialize_tree_arena:
	mov	r12d,[arena_bytes]
	test	r12d,r12d
	jz	arena_ready
	cmp	[use_large_pages],0
	jne	allocate_large_arena
	winapi	VirtualAlloc,0,r12,MEM_RESERVE or MEM_COMMIT,PAGE_READWRITE
	test	rax,rax
	jz	out_of_memory
	mov	[arena_base],rax
    install_arena:
	mov	[tree_reserve],rax
	mov	[tree_reserve_length],r12d
    arena_ready:
	retn

    allocate_large_arena:
	; Require a whole number of pages. Never silently increase the
	; requested amount of locked memory or substitute ordinary pages.
	winapi	GetLargePageMinimum
	test	rax,rax
	jz	large_arena_failed
	mov	rcx,rax
	mov	rax,r12
	xor	edx,edx
	div	rcx
	test	rdx,rdx
	jnz	large_arena_failed

	; Enable an already assigned right only around this one allocation.
	; TOKEN_PRIVILEGES with one LUID_AND_ATTRIBUTES is four dwords.
	mov	[requested_privilege],1
	mov	[requested_privilege+12],SE_PRIVILEGE_ENABLED
	lea	r8,[requested_privilege+4]
	winapi	LookupPrivilegeValueW,0,_lock_memory_name,r8
	test	eax,eax
	jz	large_arena_failed
	mov	rcx,-1
	winapi	OpenProcessToken,rcx,TOKEN_QUERY or TOKEN_ADJUST_PRIVILEGES,arena_token
	test	eax,eax
	jz	large_arena_failed
	lea	r13,[previous_privilege]
	lea	r14,[privilege_length]
	winapi	AdjustTokenPrivileges,[arena_token],0,requested_privilege,16,r13,r14
	test	eax,eax
	jz	close_arena_token
	winapi	GetLastError
	test	eax,eax
	jnz	close_arena_token
	winapi	VirtualAlloc,0,r12,MEM_RESERVE or MEM_COMMIT or MEM_LARGE_PAGES,PAGE_READWRITE
	mov	[arena_base],rax
	cmp	[previous_privilege],0
	je	close_arena_token
	winapi	AdjustTokenPrivileges,[arena_token],0,previous_privilege,0,0,0
	test	eax,eax
	jz	arena_restore_failed
	winapi	GetLastError
	test	eax,eax
	jnz	arena_restore_failed
    close_arena_token:
	winapi	CloseHandle,[arena_token]
	mov	rax,[arena_base]
	test	rax,rax
	jnz	install_arena
    large_arena_failed:
	lea	rbx,[_large_pages_failed]
	jmp	fatal_error
    arena_restore_failed:
	lea	rbx,[_privilege_restore_failed]
	jmp	fatal_error

release_tree_arena:
	mov	rcx,[arena_base]
	test	rcx,rcx
	jz	arena_released
	winapi	VirtualFree,rcx,0,MEM_RELEASE
	mov	[arena_base],0
    arena_released:
	retn
