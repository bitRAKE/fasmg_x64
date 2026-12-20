
; Services of the Linux kernel for the core. A system call destroys RAX, RCX
; and R11 only. R12 to R15 belong to the host.

LINE_FEED equ 10

macro emit_include_name
	db 'INCLUDE',0
end macro

MAX_BLOCK_SIZE = 0FFFFFFF0h

; All workspaces have equal parts of one reservation.
SPANS = 11				; ten workspaces and the output table
SPAN_LIMIT = 1 shl 32
SPAN_MINIMUM = 1 shl 20
SPAN_SLACK = 1000h			; for the bias within a span
COMMIT_UNIT = 10000h

; The largest transfer of one call is 2 GiB less a page.
TRANSFER_LIMIT = 7FFFF000h
PATH_CAPACITY = 1000h

O_RDONLY = 0
O_WRONLY = 1
O_CREAT = 100o
O_TRUNC = 1000o
O_CLOEXEC = 2000000o

PROT_NONE = 0
PROT_READ = 1
PROT_WRITE = 2
MAP_PRIVATE = 2
MAP_ANONYMOUS = 20h
MAP_NORESERVE = 4000h
MREMAP_MAYMOVE = 1

EINTR = 4

SYS_READ = 0
SYS_WRITE = 1
SYS_OPEN = 2
SYS_CLOSE = 3
SYS_FSTAT = 5
SYS_LSEEK = 8
SYS_MMAP = 9
SYS_MPROTECT = 10
SYS_MUNMAP = 11
SYS_IOCTL = 16
SYS_MREMAP = 25
SYS_TIME = 201
SYS_CLOCK_GETTIME = 228
SYS_EXIT_GROUP = 231

system_init:
	mov	eax,SYS_TIME
	xor	edi,edi
	syscall
	mov	[timestamp],rax
	; A limit on address space may not permit the full size. Use the largest
	; one that leaves as much again for everything else. Pages without access
	; are not charged to the process.
	mov	rax,SPAN_LIMIT
	mov	[span_size],rax
    try_span_size:
	mov	rsi,[span_size]
	add	rsi,SPAN_SLACK
	imul	rsi,SPANS
	mov	r13,rsi
	add	rsi,rsi
	xor	edi,edi
	mov	edx,PROT_NONE
	mov	r10d,MAP_PRIVATE or MAP_ANONYMOUS or MAP_NORESERVE
	or	r8,-1
	xor	r9d,r9d
	mov	eax,SYS_MMAP
	syscall
	cmp	rax,-4096
	jbe	spans_reserved
	shr	[span_size],1
	cmp	[span_size],SPAN_MINIMUM
	jae	try_span_size
	jmp	out_of_memory
    spans_reserved:
	mov	[spans],rax
	lea	rdi,[rax+r13]
	mov	rsi,r13
	mov	eax,SYS_MUNMAP
	syscall
	retn

  include '../vectors.inc'

get_timestamp:
; out: EDX:EAX = seconds since 1970, the same in all passes
	mov	eax,dword [timestamp]
	mov	edx,dword [timestamp+4]
	retn

get_milliseconds:
; out: RAX = time of a clock that never steps back
	lea	rsi,[clock]
	mov	edi,1			; CLOCK_MONOTONIC
	mov	eax,SYS_CLOCK_GETTIME
	syscall
	mov	rax,[clock+8]
	xor	edx,edx
	mov	ecx,1000000
	div	rcx
	imul	rcx,[clock],1000
	add	rax,rcx
	retn

; Memory

allocate_span:
; out: RAX - zeroed range, RCX = its usable size
; preserves: RBX, RSI, RDI
	push	rsi rdi
	mov	r12d,[spans_used]
	cmp	r12d,SPANS
	jae	out_of_memory
	inc	[spans_used]
	mov	rdi,[span_size]
	add	rdi,SPAN_SLACK
	imul	rdi,r12
	add	rdi,[spans]
	mov	r13,rdi
	; Keep the most active lines of the spans in different cache sets.
	imul	r12d,5*64
	and	r12d,0FC0h
	lea	rsi,[r12+1000h]
	call	commit_pages
	lea	rax,[r13+r12]
	mov	ecx,1000h
	pop	rdi rsi
	retn
extend_span:
; in: RAX - range, RDX - its end, RCX = new size
; out: RAX - new end
; preserves: RBX, RSI, RDI
	mov	r12d,MAX_BLOCK_SIZE
	cmp	r12,[span_size]
	cmova	r12,[span_size]
	cmp	rcx,r12
	ja	out_of_memory
	push	rsi rdi
	add	rcx,COMMIT_UNIT-1
	and	rcx,-COMMIT_UNIT
	cmp	rcx,r12
	cmovb	r12,rcx
	add	r12,rax
	lea	rdi,[rdx+0FFFh]
	and	rdi,-1000h
	mov	rsi,r12
	sub	rsi,rdi
	jbe	span_extended
	call	commit_pages
    span_extended:
	mov	rax,r12
	pop	rdi rsi
	retn
release_span:
	; The process ends soon after.
	retn

commit_pages:
; in: RDI - page, RSI = number of bytes
	mov	edx,PROT_READ or PROT_WRITE
	mov	eax,SYS_MPROTECT
	syscall
	test	eax,eax
	jnz	out_of_memory
	retn

; The qword 16 bytes in front of a block is its capacity. Together with the
; header, a block takes a multiple of 16 bytes up to 1 KiB or a power of two
; up to 64 KiB. Such blocks are carved from a pool and kept in a list after
; their release. A larger block is a mapping of its own, which the kernel can
; move without copying.

CAPACITY equ rax-16
NEXT_FREE equ rax

LISTED_SIZE = 400h
POOLED_SIZE = 10000h
POOL_SIZE = 400000h

malloc:
malloc_fixed:
malloc_growable:
; in: RCX = size
; out: RAX - block, RCX = its capacity
; preserves: RBX, RDX, RSI, RDI
	mov	r12d,MAX_BLOCK_SIZE
	cmp	rcx,r12
	ja	out_of_memory
	push	rbx rdx rsi rdi
	lea	rsi,[rcx+16+15]
	and	rsi,-16
	cmp	rsi,32
	jae	block_size_ok
	mov	esi,32
    block_size_ok:
	cmp	rsi,POOLED_SIZE
	ja	map_block
	cmp	esi,LISTED_SIZE
	jbe	pooled_size_ok
	dec	esi
	bsr	ecx,esi
	inc	ecx
	mov	esi,1
	shl	esi,cl
    pooled_size_ok:
	mov	ecx,esi
	call	get_free_list
	mov	rax,[rbx]
	test	rax,rax
	jz	carve_block
	mov	rdx,[NEXT_FREE]
	mov	[rbx],rdx
	jmp	block_ready
    carve_block:
	cmp	[pool_left],rsi
	jae	pool_ready
	mov	r13,rsi
	mov	esi,POOL_SIZE
	call	map_memory
	mov	[pool],rax
	mov	[pool_left],POOL_SIZE
	mov	rsi,r13
    pool_ready:
	mov	rax,[pool]
	add	[pool],rsi
	sub	[pool_left],rsi
	jmp	initialize_block
    map_block:
	add	rsi,0FFFh
	and	rsi,-1000h
	call	map_memory
    initialize_block:
	lea	rcx,[rsi-16]
	add	rax,16
	mov	[CAPACITY],rcx
    block_ready:
	pop	rdi rsi rdx rbx
    if defined VERIFY_MEMORY
	mov	r12,rdi
	mov	r13,rax
	mov	rdi,rax
	mov	rcx,[CAPACITY]
	mov	al,0CCh
	rep	stosb
	mov	rax,r13
	mov	rdi,r12
    end if
    get_capacity:
	mov	rcx,[CAPACITY]
	mov	r12d,MAX_BLOCK_SIZE
	cmp	rcx,r12
	cmova	rcx,r12
	retn
    get_free_list:
	; in: ECX = size with header, out: RBX - head of list
	lea	rbx,[free_lists]
	cmp	ecx,LISTED_SIZE
	ja	list_of_power
	shr	ecx,4
	lea	rbx,[rbx+rcx*8]
	retn
    list_of_power:
	bsr	ecx,ecx
	lea	rbx,[rbx+(LISTED_SIZE/16-10)*8+rcx*8]
	retn
    map_memory:
	; in: RSI = size, out: RAX - zeroed pages
	xor	edi,edi
	mov	edx,PROT_READ or PROT_WRITE
	mov	r10d,MAP_PRIVATE or MAP_ANONYMOUS
	or	r8,-1
	xor	r9d,r9d
	mov	eax,SYS_MMAP
	syscall
	cmp	rax,-4096
	ja	out_of_memory
	retn

realloc:
; in: RAX - block, RCX = new size
; out: RAX - block, RCX = its capacity
; preserves: RBX, RSI, RDI
	mov	r12d,MAX_BLOCK_SIZE
	cmp	rcx,r12
	ja	out_of_memory
	mov	r13,[CAPACITY]
    if ~ defined VERIFY_MEMORY
	cmp	rcx,r13
	jbe	get_capacity
	cmp	r13,POOLED_SIZE-16
	ja	remap_block
    end if
	; The check build always takes this path, so that a pointer kept
	; across the call leads to spoiled memory.
	push	rsi rdi rax
	call	malloc
	mov	rsi,[rsp]
	mov	rdi,rax
	mov	r12,rax
	mov	rdx,[rsi-16]
	cmp	rcx,rdx
	cmova	rcx,rdx
	rep	movsb
	pop	rax
	call	mfree
	mov	rax,r12
	pop	rdi rsi
	jmp	get_capacity
    remap_block:
	push	rsi rdi
	lea	rdi,[rax-16]
	lea	rsi,[r13+16]
	lea	rdx,[rcx+16+0FFFh]
	and	rdx,-1000h
	mov	r13,rdx
	mov	r10d,MREMAP_MAYMOVE
	mov	eax,SYS_MREMAP
	syscall
	cmp	rax,-4096
	ja	out_of_memory
	add	rax,16
	sub	r13,16
	mov	[CAPACITY],r13
	pop	rdi rsi
	jmp	get_capacity

mfree:
; in: RAX - block
; out: CF set for an invalid pointer
; preserves: RBX, RSI, RDI, R12
	lea	rcx,[rax-1]
	cmp	rcx,-3
	ja	interface_error
	mov	rcx,[CAPACITY]
    if defined VERIFY_MEMORY
	mov	r8,rdi
	mov	r9,rax
	mov	rdi,rax
	mov	al,0DDh
	rep	stosb
	mov	rax,r9
	mov	rdi,r8
	mov	rcx,[CAPACITY]
    end if
	add	rcx,16
	cmp	rcx,POOLED_SIZE
	ja	unmap_block
	push	rbx
	call	get_free_list
	mov	rdx,[rbx]
	mov	[NEXT_FREE],rdx
	mov	[rbx],rax
	pop	rbx
	clc
	retn
    unmap_block:
	push	rsi rdi
	lea	rdi,[rax-16]
	mov	rsi,rcx
	mov	eax,SYS_MUNMAP
	syscall
	pop	rdi rsi
	clc
	retn

initialize_tree_arena:
release_tree_arena:
	retn

; Files

open:
; in: RDX - path
; out: RBX = file, CF set on failure
; preserves: RSI, RDI
	mov	r12d,O_RDONLY or O_CLOEXEC
	call	open_path
	jc	interface_error
	; A directory can be opened, but has neither length nor contents.
	push	rsi rdi
	mov	edi,ebx
	lea	rsi,[file_status]
	mov	eax,SYS_FSTAT
	syscall
	pop	rdi rsi
	test	eax,eax
	jnz	file_opened
	mov	eax,[file_status+24]	; st_mode
	and	eax,170000o
	cmp	eax,040000o
	jne	file_opened
	call	close
    interface_error:
	stc
	retn
    file_opened:
	clc
	retn
create:
; in: RDX - path, AL = whether the file should be executable
	mov	r12d,O_WRONLY or O_CREAT or O_TRUNC or O_CLOEXEC
	mov	r13d,666o
	test	al,al
	jz	open_path
	mov	r13d,777o
    open_path:
	push	rsi rdi
	mov	rsi,rdx
	lea	rdi,[path]
	lea	rdx,[path+PATH_CAPACITY]
    copy_path:
	cmp	rdi,rdx
	jae	path_not_opened
	lodsb
	cmp	al,'\'
	jne	path_character_ok
	mov	al,'/'
    path_character_ok:
	stosb
	test	al,al
	jnz	copy_path
    repeat_opening:
	lea	rdi,[path]
	mov	esi,r12d
	mov	edx,r13d
	mov	eax,SYS_OPEN
	syscall
	cmp	eax,-EINTR
	je	repeat_opening
	test	eax,eax
	js	path_not_opened
	mov	ebx,eax
	pop	rdi rsi
	clc
	retn
    path_not_opened:
	pop	rdi rsi
	stc
	retn
close:
; preserves: RBX, RSI, RDI
	push	rdi
	mov	edi,ebx
	mov	eax,SYS_CLOSE
	syscall
	pop	rdi
	retn
read:
; in: RBX = file, RDX - buffer, ECX = length
; out: CF set unless all of it was transferred
; preserves: RBX, RSI, RDI
	mov	r13d,SYS_READ
	jmp	transfer
write:
	mov	r13d,SYS_WRITE
    transfer:
	push	rsi rdi
	mov	rsi,rdx
	mov	r12d,ecx
    transfer_portion:
	; One call may move less than requested.
	test	r12,r12
	jz	transferred		; CF clear
	mov	edx,TRANSFER_LIMIT
	cmp	rdx,r12
	cmova	rdx,r12
	mov	edi,ebx
	mov	eax,r13d
	syscall
	cmp	rax,-EINTR
	je	transfer_portion
	test	rax,rax
	jle	transfer_failed
	add	rsi,rax
	sub	r12,rax
	jmp	transfer_portion
    transfer_failed:
	stc
    transferred:
	pop	rdi rsi
	retn
lseek:
; in: RBX = file, CL = origin (0 start, 1 current, 2 end), EDX:EAX = displacement
; out: EDX:EAX = position, CF set on failure
; preserves: RBX, RSI, RDI
	push	rsi rdi
	mov	edi,ebx
	mov	esi,edx
	shl	rsi,32
	mov	eax,eax
	or	rsi,rax
	movzx	edx,cl
	mov	eax,SYS_LSEEK
	syscall
	pop	rdi rsi
	test	rax,rax
	js	interface_error
	mov	rdx,rax
	shr	rdx,32
	clc
	retn

map_source:
; in: RBX = file, RCX = its length
; out: RAX - contents, 0 when the file cannot be mapped
; preserves: RBX, RSI, RDI
	push	rsi rdi
	mov	[mapped_length],rcx
	mov	rsi,rcx
	xor	edi,edi
	mov	edx,PROT_READ
	mov	r10d,MAP_PRIVATE
	mov	r8d,ebx
	xor	r9d,r9d
	mov	eax,SYS_MMAP
	syscall
	cmp	rax,-4096
	jbe	source_mapped
	xor	eax,eax
    source_mapped:
	pop	rdi rsi
	retn
unmap_source:
	push	rsi rdi
	mov	rdi,[source_text]
	mov	rsi,[mapped_length]
	mov	eax,SYS_MUNMAP
	syscall
	pop	rdi rsi
	retn

; Text

display_string:
; in: RSI - text, ECX = length or 0 when a zero byte ends it
; preserves: RBX, RSI
	mov	r14d,1
	jmp	write_string
display_error_string:
	mov	r14d,2
    write_string:
	test	ecx,ecx
	jnz	string_measured
	mov	rdi,rsi
	xor	al,al
	or	rcx,-1
	repne	scasb
	not	rcx
	dec	rcx
    string_measured:
	push	rbx
	mov	ebx,r14d
	mov	rdx,rsi
	call	write
	pop	rbx
	retn

get_environment_variable:
; in: RSI - name, RDI - buffer, ECX = its size or 0
; out: EAX = size of the value with its terminating zero
; preserves: RBX, RSI, RDI
	mov	r8,[environment]
    scan_environment:
	mov	r9,[r8]
	add	r8,8
	test	r9,r9
	jz	no_environment_variable
	xor	edx,edx
    compare_name:
	mov	al,[r9+rdx]
	mov	ah,[rsi+rdx]
	inc	edx
	test	ah,ah
	jz	name_compared
	cmp	al,ah
	je	compare_name
	jmp	scan_environment
    name_compared:
	cmp	al,'='
	jne	scan_environment
	add	r9,rdx
	xor	eax,eax
    copy_variable:
	mov	dl,[r9+rax]
	cmp	eax,ecx
	jae	value_character_ok
	mov	[rdi+rax],dl
    value_character_ok:
	inc	eax
	test	dl,dl
	jnz	copy_variable
	retn
    no_environment_variable:
	mov	eax,1
	test	ecx,ecx
	jz	empty_variable_ready
	mov	byte [rdi],0
    empty_variable_ready:
	retn
