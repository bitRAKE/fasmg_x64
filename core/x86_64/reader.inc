; note:
;  to not interfere with code resolving, all external input must stay unchanged
;  in subsequent passes of the assembly; for this reason all data read from files is
;  permanently cached (source texts are cached in tokenized form)

struct FileData
	length dq ?
	cache dq ?	; pointer to FileCache
ends

struct FileCache
	offset dq ?
	length dd ?
	next dq ?	; pointer to another FileCache
ends

read_source:
; in:
;  rsi - source path
; out:
;  rax - tokenized source, null when file not found
;  rsi - source path in persistent storage
	mov	rbx,[file_source_cache]
	xor	ecx,ecx
	call	get_from_map
	jc	read_source_file
	cmp	rax,-1
	je	get_erroneous_source
	retn
    read_source_file:
	mov	rdx,rsi
	call	open
	jc	source_file_not_found
	xor	eax,eax
	mov	rdx,rax
	mov	cl,2
	call	lseek
	jc	error_reading_file
	test	rdx,rdx
	jnz	out_of_memory
	; One logical NUL and the minimum tokenization reserve.
	cmp	eax,MAX_BLOCK_SIZE-23
	ja	out_of_memory
	cmp	eax,10000h
	jb	buffer_source
	cmp	[map_sources],0
	je	buffer_source
	push	rax
	call	map_source
	pop	rcx
	test	rax,rax
	jnz	tokenize_view
    if defined VERIFY_MAPPING
	int3				; the host has to stop here
    end if
	mov	rax,rcx
    buffer_source:
	push	rax
	xor	eax,eax
	mov	rdx,rax
	mov	cl,al
	call	lseek
	pop	rcx
	jc	error_reading_file
	inc	rcx
	mov	[source_text_length],ecx
	call	malloc
	mov	[source_text],rax
	mov	rdx,rax
	mov	ecx,[source_text_length]
	dec	rcx
	mov	byte [rdx+rcx],0
	call	read
	jc	error_reading_file
	call	close
	push	rsi
	call	tokenize_source
	mov	rax,[source_text]
	call	mfree
	pop	rsi
	jmp	cache_source
    tokenize_view:
	mov	[source_text],rax
	inc	ecx
	mov	[source_text_length],ecx
	push	rsi rbx
	call	tokenize_source
	call	unmap_source
	pop	rbx
	call	close
	pop	rsi
    cache_source:
	mov	rax,[tokenization_buffer]
	xor	ecx,ecx
	mov	rbx,[file_source_cache]
	call	put_into_map
	mov	rax,[tokenization_buffer]
	retn
    source_file_not_found:
	xor	eax,eax
	xor	ecx,ecx
	mov	rbx,[file_source_cache]
	call	put_into_map
	xor	eax,eax
	retn
    error_reading_file:
	call	close
	or	rax,-1
	xor	ecx,ecx
	mov	rbx,[file_source_cache]
	call	put_into_map
    get_erroneous_source:
	mov	rbx,rsi
	lea	rdx,[_error_reading_file]
	call	register_error
	lea	rax,[zero_value]
	retn

use_source:
; in:
;  rsi - ASCIIZ source string
; out:
;  rax - tokenized source
;  rsi - source text in persistent storage
	mov	rdi,rsi
	xor	al,al
	or	ecx,-1
	repne	scasb
	not	ecx
	mov	[source_text_length],ecx
	mov	rbx,[memory_source_cache]
	xor	eax,eax
	call	get_from_map
	jc	adapt_memory_source
	retn
    adapt_memory_source:
	mov	[source_text],rsi
	call	tokenize_source
	mov	rax,[tokenization_buffer]
	mov	rsi,[source_text]
	mov	ecx,[source_text_length]
	mov	rbx,[memory_source_cache]
	call	put_into_map
	mov	rax,[tokenization_buffer]
	retn

tokenize_source:
; in:
;  [source_text] - source bytes, possibly a view ending at a page boundary
;  [source_text_length] = byte count including one logical NUL
; R11 points just beyond the input. Never dereference the logical NUL.
; out:
;  [tokenization_buffer] - tokenized source
;  [tokenization_buffer_length] = length of tokenized source
	; Reserve room for all remaining input plus one token. Cap the
	; speculative extra capacity on large, mostly literal sources.
	mov	ecx,[source_text_length]
	mov	eax,MAX_BLOCK_SIZE
	cmp	ecx,MAX_BLOCK_SIZE-22
	ja	out_of_memory
	mov	edx,800000h
	cmp	ecx,edx
	cmovb	edx,ecx
	lea	rcx,[rcx+rdx+22]
	cmp	rcx,rax
	cmova	rcx,rax
	call	malloc_growable
	mov	[tokenization_buffer],rax
	mov	[tokenization_buffer_length],ecx
	add	rax,rcx
	sub	rax,[source_text]
	mov	r10d,[source_text_length]
	sub	rax,r10
	mov	[buffer_end_offset],rax
	mov	rsi,[source_text]
	mov	rdi,[tokenization_buffer]
	mov	[last_token],0Ah
	lea	r11,[rsi+r10-1]
    tokenize:
	mov	rax,[buffer_end_offset]
	add	rax,rsi
	sub	rax,rdi
	cmp	eax,22
	jae	tokenization_buffer_reserve_ok
	; RAX is the free capacity after accounting for the unread input.
	; Increase the minimum geometrically without extrapolating an early
	; expansion ratio over the entire file.
	mov	ecx,[tokenization_buffer_length]
	sub	rcx,rax
	add	rcx,22
	call	growth_capacity
	mov	rax,[tokenization_buffer]
	call	realloc
	sub	rdi,[tokenization_buffer]
	add	rdi,rax
	mov	[tokenization_buffer],rax
	mov	[tokenization_buffer_length],ecx
	add	rax,rcx
	sub	rax,[source_text]
	mov	r10d,[source_text_length]
	sub	rax,r10
	mov	[buffer_end_offset],rax
	mov	r11,[source_text]
	lea	r11,[r11+r10-1]
    tokenization_buffer_reserve_ok:
	cmp	rsi,r11
	jae	end_of_text
	movzx	eax,byte [rsi]
	inc	rsi
	movzx	r8d,byte [rbp+rax]
	cmp	r8d,20h
	je	control_character
	test	r8d,r8d
	jnz	make_name_token
    character_token:
	stosb
	mov	[last_token],al
	jmp	tokenize
    make_string_token:
	mov	dl,al
	mov	byte [rdi],22h
	mov	[last_token],22h
	add	rdi,5
	xor	ecx,ecx
    copy_string:
	cmp	rsi,r11
	jae	broken_string
	mov	al,[rsi]
	cmp	al,0Dh
	je	broken_string
	cmp	al,0Ah
	je	broken_string
	cmp	al,1Ah
	je	broken_string
	test	al,al
	jz	broken_string
	inc	rsi
	cmp	al,dl
	jne	copy_string_character
	cmp	rsi,r11
	jae	finish_string_token
	cmp	byte [rsi],al
	jne	finish_string_token
	inc	rsi
    copy_string_character:
	mov	[rdi+rcx],al
	inc	rcx
	test	cl,15
	jnz	copy_string

	; Long literal. A token starts with room for all remaining source
	; bytes plus overhead. Only doubled delimiters can shorten the copy.
	; Bound the entire load, including on the last page of a view.
    if defined FASMG_ZEN4
	include 'reader_zen4.inc'
    else
	lea	r9,[r11-16]
	movzx	eax,dl
	cmp	[vector_bytes],32
	jb	start_literal_xmm
	je	start_literal_ymm
	sub	r9,48
	cmp	rsi,r9
	ja	short_literal_zmm
	vpbroadcastb zmm2,eax
	mov	eax,1Fh
	vpbroadcastb zmm3,eax
    copy_literal_zmm:
	vmovdqu8 zmm0,[rsi]
	vpcmpub	k1,zmm0,zmm3,2
	vpcmpeqb k2,zmm0,zmm2
	kortestq k1,k2
	jnz	end_literal_vector
	vmovdqu8 [rdi+rcx],zmm0
	add	rsi,64
	add	rcx,64
	cmp	rsi,r9
	jbe	copy_literal_zmm
	jmp	end_literal_vector
    short_literal_zmm:
	add	r9,48
    start_literal_ymm:
	sub	r9,16
	cmp	rsi,r9
	ja	short_literal_ymm
	vmovd	xmm2,eax
	vpbroadcastb ymm2,xmm2
	mov	eax,1Fh
	vmovd	xmm3,eax
	vpbroadcastb ymm3,xmm3
    copy_literal_ymm:
	vmovdqu	ymm0,[rsi]
	vpminub	ymm1,ymm0,ymm3
	vpcmpeqb ymm1,ymm1,ymm0
	vpcmpeqb ymm4,ymm0,ymm2
	vptest	ymm1,ymm1
	jnz	end_literal_vector
	vptest	ymm4,ymm4
	jnz	end_literal_vector
	vmovdqu	[rdi+rcx],ymm0
	add	rsi,32
	add	rcx,32
	cmp	rsi,r9
	jbe	copy_literal_ymm
    end_literal_vector:
	vzeroupper
	jmp	copy_string
    short_literal_ymm:
	add	r9,16
    start_literal_xmm:
	imul	eax,01010101h
	movd	xmm2,eax
	pshufd	xmm2,xmm2,0
	mov	eax,1F1F1F1Fh
	movd	xmm3,eax
	pshufd	xmm3,xmm3,0
    copy_literal_block:
	cmp	rsi,r9
	ja	copy_string
	movdqu	xmm0,[rsi]
	movdqa	xmm1,xmm0
	pminub	xmm1,xmm3
	pcmpeqb	xmm1,xmm0		; bytes below space
	movdqa	xmm4,xmm0
	pcmpeqb	xmm4,xmm2		; current delimiter
	por	xmm1,xmm4
	pmovmskb eax,xmm1
	test	eax,eax
	jnz	copy_string		; scalar rules for escapes and endings
	movdqu	[rdi+rcx],xmm0
	add	rsi,16
	add	rcx,16
	jmp	copy_literal_block
    end if
    broken_string:
	mov	byte [rdi-5],27h
    finish_string_token:
	mov	al,[rdi-5]
	mov	[rdi-4],ecx
	add	rdi,rcx
	jmp	tokenize
    make_name_token:
	cmp	al,22h
	je	make_string_token
	cmp	al,27h
	je	make_string_token
	mov	byte [rdi],1Ah
	mov	[last_token],1Ah
	add	rdi,5
	xor	ebx,ebx
	mov	ecx,FNV_OFFSET
	mov	rdx,rcx
    hash_name:
	mov	[rdi+rbx],al
	inc	rbx
	xor	ecx,eax
	xor	edx,r8d
	imul	ecx,FNV_PRIME
	imul	edx,FNV_PRIME
	cmp	rsi,r11
	jae	name_at_eof
	movzx	eax,byte [rsi]
	inc	rsi
	movzx	r8d,byte [rbp+rax]
	cmp	r8d,20h
	je	finish_name_token
	test	r8d,r8d
	jnz	hash_name
    finish_name_token:
	mov	[rdi-4],ebx
	add	rdi,rbx
	mov	[rdi],ecx
	mov	[rdi+4],edx
	xor	ecx,ecx
	mov	[rdi+8],rcx
	add	rdi,16
	cmp	r8d,20h
	jne	character_token
	jmp	control_character
    name_at_eof:
	xor	eax,eax
	mov	r8d,20h
	jmp	finish_name_token
    end_of_text:
	xor	eax,eax
    control_character:
	cmp	al,20h
	je	whitespace
	cmp	al,9
	je	whitespace
	cmp	[last_token],20h
	je	mark_end_of_line
	inc	rdi
    mark_end_of_line:
	mov	byte [rdi-1],0Ah
	mov	[last_token],0Ah
	cmp	al,0Dh
	je	cr
	cmp	al,0Ah
	je	lf
	xor	al,al
	stosb
	mov	rcx,rdi
	mov	rax,[tokenization_buffer]
	sub	rcx,rax
	call	realloc
	mov	[tokenization_buffer],rax
	mov	[tokenization_buffer_length],ecx
	retn
    cr:
	cmp	rsi,r11
	jae	tokenize
	cmp	byte [rsi],0Ah
	jne	tokenize
	inc	rsi
	jmp	tokenize
    lf:
	cmp	rsi,r11
	jae	tokenize
	cmp	byte [rsi],0Dh
	jne	tokenize
	inc	rsi
	jmp	tokenize
    whitespace:
	cmp	[last_token],0Ah
	je	tokenize
	cmp	[last_token],20h
	je	tokenize
	mov	al,20h
	stosb
	mov	[last_token],al
	jmp	tokenize

get_file_data:
; in:
;  rsi - file path
; out:
;  rbx - FileData, null when file not found
;  rsi - file path in persistent storage
; preserves: rdi
	mov	rbx,[file_data_cache]
	xor	ecx,ecx
	call	get_from_map
	jc	initialize_file_data
	mov	rbx,rax
	retn
    initialize_file_data:
	mov	rdx,rsi
	call	open
	jc	remember_file_not_found
	push	rdi
	mov	ecx,sizeof.FileData
	call	malloc_fixed
	mov	rdi,rax
	xor	eax,eax
	mov	rdx,rax
	mov	cl,2
	call	lseek
	jc	file_not_seekable
	mov	dword [rdi+FileData.length],eax
	mov	dword [rdi+FileData.length+4],edx
	call	close
	mov	rax,rdi
	xor	ecx,ecx
	mov	[rax+FileData.cache],rcx
	mov	rbx,[file_data_cache]
	call	put_into_map
	mov	rbx,rdi
	pop	rdi
	retn
    file_not_seekable:
	call	close
	pop	rdi
    remember_file_not_found:
	xor	eax,eax
	mov	rcx,rax
	mov	rbx,[file_data_cache]
	call	put_into_map
	xor	ebx,ebx
	retn

read_file_data:
; in:
;  rsi - file path
;  rbx - FileData
;  rdi - buffer for data
;  [file_offset] = offset of data
;  [data_length] = length of data
; out:
;  cf set when read failed
; preserves: rsi
	mov	[file_data],rbx
	lea	rax,[rbx+FileData.cache]
	mov	[file_cache_pointer],rax
	mov	rbx,[rax]
    read_from_file_cache:
	mov	ecx,[data_length]
	test	rcx,rcx
	jz	file_data_read
	test	rbx,rbx
	jz	new_trailing_file_cache_entry
	mov	eax,dword [file_offset]
	mov	edx,dword [file_offset+4]
	sub	eax,dword [rbx+FileCache.offset]
	sbb	edx,dword [rbx+FileCache.offset+4]
	jc	new_file_cache_entry
	jnz	next_entry
	mov	edx,[rbx+FileCache.length]
	sub	rdx,rax
	jbe	next_entry
	cmp	rcx,rdx
	jbe	length_to_read_ok
	mov	rcx,rdx
      length_to_read_ok:
	sub	[data_length],ecx
	add	dword [file_offset],ecx
	adc	dword [file_offset+4],0
	mov	rdx,rsi
	lea	rsi,[rbx+sizeof.FileCache+rax]
	rep	movsb
	mov	rsi,rdx
    next_entry:
	lea	rax,[rbx+FileCache.next]
	mov	[file_cache_pointer],rax
	mov	rbx,[rax]
	jmp	read_from_file_cache
    file_data_read:
	clc
	retn
    new_trailing_file_cache_entry:
	mov	rbx,[file_data]
	mov	ecx,dword [rbx+FileData.length]
	mov	edx,dword [rbx+FileData.length+4]
	cmp	ecx,dword [file_offset]
	jne	measure_cache_gap
	cmp	edx,dword [file_offset+4]
	jne	measure_cache_gap
	stc
	retn
    new_file_cache_entry:
	mov	ecx,dword [rbx+FileCache.offset]
	mov	edx,dword [rbx+FileCache.offset+4]
      measure_cache_gap:
	mov	eax,dword [file_offset]
	and	eax,not 0FFFh
	sub	ecx,eax
	sbb	edx,dword [file_offset+4]
	jnz	compute_aligned_length
	cmp	ecx,[data_length]
	jbe	read_into_cache
      compute_aligned_length:
	mov	eax,dword [file_offset]
	and	eax,0FFFh
	mov	r10d,[data_length]
	add	rax,r10
	dec	rax
	shr	rax,12
	inc	rax
	shl	rax,12
	test	rdx,rdx
	jnz	use_aligned_length
	cmp	rax,rcx
	jae	read_into_cache
      use_aligned_length:
	mov	rcx,rax
    read_into_cache:
	push	rcx
	add	rcx,sizeof.FileCache
	call	malloc_fixed
	mov	rbx,rax
	mov	rax,[file_cache_pointer]
	mov	rdx,[rax]
	mov	[rax],rbx
	mov	[rbx+FileCache.next],rdx
	pop	r10
	mov	[rbx+FileCache.length],r10d
	mov	eax,dword [file_offset]
	and	eax,not 0FFFh
	mov	edx,dword [file_offset+4]
	mov	dword [rbx+FileCache.offset],eax
	mov	dword [rbx+FileCache.offset+4],edx
	push	rbx rdi
	mov	rdi,rbx
	mov	rdx,rsi
	call	open
	jc	file_open_error
	mov	eax,dword [rdi+FileCache.offset]
	mov	edx,dword [rdi+FileCache.offset+4]
	xor	cl,cl
	call	lseek
	jc	file_access_error
	lea	rdx,[rdi+sizeof.FileCache]
	mov	ecx,[rdi+FileCache.length]
	call	read
	jc	file_access_error
	call	close
	pop	rdi rbx
	jmp	read_from_file_cache
     file_access_error:
	call	close
     file_open_error:
	pop	rdi rbx
	stc
	retn
