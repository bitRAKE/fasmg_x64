; Select a common width for integer reductions and byte operations.
; The optional build cap can only lower the host's detected capability.
select_vector_width:
; out: [vector_bytes] = 16, 32 or 64
; note: clobbers all volatile registers and RBX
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
