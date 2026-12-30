; Hash, kind and length agree. Most names fit in a single mask.
; Compare only their bytes, including when either ends at a page edge.
; Keep the long-name path for arbitrary lengths (BZHI uses the low byte).
	cmp	rcx,64
	ja	long_name_zen4
	mov	r10,-1
	bzhi	r10,r10,rcx
	kmovq	k1,r10
	vmovdqu8 zmm0{k1}{z},[rsi]
	vmovdqu8 zmm1{k1}{z},[rdi]
	vpcmpub	k2,zmm0,zmm1,4
	kortestq k2,k2
	vzeroupper
	jz	same_name_zen4
	cmp	al,NAME_CASEINSENSITIVE
	jne	next_foliage_branch
	jmp	case_insensitive_compare
    long_name_zen4:
	repe	cmpsb
	jne	names_not_identical
	mov	rcx,[rbx+SymbolTree_Foliage.name_length]
	sub	rdi,rcx
    same_name_zen4:
	mov	rsi,rdi
