; Enter after a group of 16 scalar bytes. R11 is the inaccessible end.
; A zero in an inactive lane stops the final block exactly at EOF.
	movzx	eax,dl
	vpbroadcastb zmm2,eax
	mov	eax,1Fh
	vpbroadcastb zmm3,eax
	lea	r9,[r11-64]
	cmp	rsi,r9
	ja	literal_tail_zen4
    literal_block_zen4:
	vmovdqu8 zmm0,[rsi]
	vpcmpub	k1,zmm0,zmm3,2
	vpcmpeqb k2,zmm0,zmm2
	kortestq k1,k2
	jnz	literal_stop_zen4
	vmovdqu8 [rdi+rcx],zmm0
	add	rsi,64
	add	rcx,64
	cmp	rsi,r9
	jbe	literal_block_zen4
    literal_tail_zen4:
	mov	r8,r11
	sub	r8,rsi
	jz	literal_done_zen4
	mov	rax,-1
	bzhi	rax,rax,r8
	kmovq	k1,rax
	vmovdqu8 zmm0{k1}{z},[rsi]
	vpcmpub	k1,zmm0,zmm3,2
	vpcmpeqb k2,zmm0,zmm2
    literal_stop_zen4:
	; Copy only the clean prefix. Leave the delimiter or control byte
	; for the shared scalar escape, line ending and EOF rules.
	korq	k1,k1,k2
	kmovq	r8,k1
	bsf	r8,r8
	mov	rax,-1
	bzhi	rax,rax,r8
	kmovq	k1,rax
	vmovdqu8 [rdi+rcx]{k1},zmm0
	add	rsi,r8
	add	rcx,r8
    literal_done_zen4:
	vzeroupper
	jmp	copy_string
