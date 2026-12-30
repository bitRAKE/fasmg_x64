; ECX >= 32. Fold 128 discarded bytes per test, stopping on any
; nonzero bit. Keep EAX (the rounding dword) and RSI untouched.
	cmp	ecx,128
	jb	tail_single_zen4
    tail_pair_zen4:
	sub	rbx,128
	vmovdqu64 zmm0,[rbx+64]
	vmovdqu64 zmm1,[rbx]
	vporq	zmm0,zmm0,zmm1
	vptestmd k1,zmm0,zmm0
	kortestw k1,k1
	jnz	tail_vector_nonzero
	sub	ecx,128
	cmp	ecx,128
	jae	tail_pair_zen4
    tail_single_zen4:
	cmp	ecx,64
	jb	tail_partial_zen4
	sub	rbx,64
	vmovdqu32 zmm0,[rbx]
	vptestmd k1,zmm0,zmm0
	kortestw k1,k1
	jnz	tail_vector_nonzero
	sub	ecx,64
    tail_partial_zen4:
	test	ecx,ecx
	jz	tail_zero_zen4
	sub	rbx,rcx
	mov	r8,-1
	bzhi	r8,r8,rcx
	kmovq	k1,r8
	vmovdqu8 zmm0{k1}{z},[rbx]
	vptestmd k1,zmm0,zmm0
	kortestw k1,k1
	jnz	tail_vector_nonzero
    tail_zero_zen4:
	vzeroupper
	jmp	unsigned_tail_ready
