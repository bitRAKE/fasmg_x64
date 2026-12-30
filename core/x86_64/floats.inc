struct FloatData
	attributes dd ?		 ; FLOAT_#
	exponent dd ?
	mantissa rd MANTISSA_SEGMENTS
ends

MANTISSA_SEGMENTS = 4

FLOAT_NEGATIVE = 1
FLOAT_INFINITE = 2
FLOAT_INDETERMINATE = 4
FLOAT_UNDERFLOW = 8

number_to_float:
; in:
;  rsi - 32-bit length followed by binary data of that length
;  rdi - FloatData
; preserves: rdi
; note: the number is treated as unsigned
	xor	eax,eax
	mov	[rdi+FloatData.attributes],eax
	lodsd
	mov	rcx,rax
	cmp	eax,10000000h
	ja	unsigned_too_large
	shl	eax,3
	dec	eax
	mov	[rdi+FloatData.exponent],eax
	mov	edx,MANTISSA_SEGMENTS*4
	cmp	ecx,edx
	ja	unsigned_precision_loss
	xor	eax,eax
	mov	[mantissa_tail],eax
    zero_appended_segments:
	sub	edx,4
	jc	converted_mantissa_ready
	cmp	ecx,edx
	ja	appended_segments_zeroed
	mov	[rdi+FloatData.mantissa+rdx],eax
	jmp	zero_appended_segments
    appended_segments_zeroed:
	sub	ecx,edx
	jz	copy_significant_dwords
    read_lowest_bytes:
	lodsb
	ror	eax,8
	loop	read_lowest_bytes
	mov	[rdi+FloatData.mantissa+rdx],eax
	sub	edx,4
	jc	converted_mantissa_ready
    copy_significant_dwords:
	lodsd
	mov	[rdi+FloatData.mantissa+rdx],eax
	sub	edx,4
	jnc	copy_significant_dwords
    converted_mantissa_ready:
	mov	rsi,rdi
	call	normalize_float
	call	round_float
	retn
    unsigned_precision_loss:
	sub	ecx,edx
	add	rsi,rcx
	mov	eax,[rsi-4]
	sub	ecx,4
	jz	unsigned_tail_ready
	jc	unsigned_short_tail
	; RCX low bytes below the four rounding bytes contribute just
	; one sticky bit. AL already holds its original low bit. Keep the
	; representation and round only once.
	test	al,1
	jnz	unsigned_tail_ready
	lea	rbx,[rsi-4]
	cmp	ecx,32
	jb	tail_qwords
    if defined FASMG_ZEN4
	include 'floats_zen4.inc'
    else
	cmp	[vector_bytes],32
	jb	tail_qwords
	je	tail_ymm
	cmp	ecx,64
	jb	tail_ymm
    tail_zmm:
	sub	rbx,64
	vmovdqu32 zmm0,[rbx]
	vptestmd k1,zmm0,zmm0
	kortestw k1,k1
	jnz	tail_vector_nonzero
	sub	ecx,64
	cmp	ecx,64
	jae	tail_zmm
	cmp	ecx,32
	jb	tail_vector_done
    tail_ymm:
	sub	rbx,32
	vmovdqu	ymm0,[rbx]
	vptest	ymm0,ymm0
	jnz	tail_vector_nonzero
	sub	ecx,32
	cmp	ecx,32
	jae	tail_ymm
    tail_vector_done:
	vzeroupper
    end if
    tail_qwords:
	cmp	ecx,8
	jb	tail_bytes
	sub	rbx,8
	cmp	qword [rbx],0
	jne	tail_nonzero
	sub	ecx,8
	jmp	tail_qwords
    tail_bytes:
	test	ecx,ecx
	jz	unsigned_tail_ready
    unsigned_tail_contraction:
	dec	rbx
	cmp	byte [rbx],0
	jne	tail_nonzero
	dec	ecx
	jnz	unsigned_tail_contraction
	jmp	unsigned_tail_ready
    tail_vector_nonzero:
	vzeroupper
    tail_nonzero:
	or	al,1
	jmp	unsigned_tail_ready
    unsigned_short_tail:
	neg	cl
	shl	cl,3
	shr	eax,cl
	shl	eax,cl
    unsigned_tail_ready:
	mov	[mantissa_tail],eax
	mov	edx,(MANTISSA_SEGMENTS-1)*4
	jmp	copy_significant_dwords
    unsigned_too_large:
	or	[rdi+FloatData.attributes],FLOAT_INFINITE
	retn

get_float_exponent:
; in:
;  rsi - FloatData
; out:
;  zf set when value is zero
;  eax = exponent of normalized value
; preserves: rbx, rcx, rsi, rdi
; note:
;  when value cannot be normalized, smallest possible exponent is returned
;  float attributes are ignored
	xor	eax,eax
    find_exponent:
	inc	eax
	bsr	edx,[rsi+FloatData.mantissa+(rax-1)*4]
	jnz	exponent_found
	cmp	eax,MANTISSA_SEGMENTS
	jne	find_exponent
	xor	edx,edx
    minimal_exponent:
	mov	eax,-80000000h
	test	edx,edx
	retn
    exponent_found:
	assert	MANTISSA_SEGMENTS shl 5 <= 1 shl 32
	inc	edx
	shl	eax,5
	sub	edx,eax
	mov	eax,[rsi+FloatData.exponent]
	add	eax,edx
	jo	minimal_exponent
	test	rsi,rsi
	retn

get_float_unnormalization:
; in:
;  rsi - FloatData
; out:
;  cf set when value is zero
;  when cf = 0:
;   ecx = number of leading zeroes in mantissa
; preserves: rbx, rdx, rsi, rdi
	xor	ecx,ecx
    find_highest_set_bit:
	inc	ecx
	bsr	eax,[rsi+FloatData.mantissa+(rcx-1)*4]
	jnz	highest_set_bit_found
	cmp	ecx,MANTISSA_SEGMENTS
	jne	find_highest_set_bit
	stc
	retn
    highest_set_bit_found:
	assert	MANTISSA_SEGMENTS shl 5 <= 1 shl 32
	inc	eax
	shl	ecx,5
	sub	ecx,eax
       ; clc
	retn

normalize_float:
; in:
;  rsi - source FloatData
;  rdi - destination FloatData
;  [mantissa_tail] = additional bits of source mantissa, lowest bit indicating that there are set bits far down
; out:
;  [mantissa_tail] = additional bits of destination mantissa, lowest bit indicating that there are set bits far down
; preserves: rsi, rdi
; note: float attributes are ignored
	xor	edx,edx
    find_highest_bit:
	bsr	ecx,[rsi+FloatData.mantissa+rdx*4]
	jnz	highest_bit_found
	inc	edx
	cmp	edx,MANTISSA_SEGMENTS
	jne	find_highest_bit
	bsr	ecx,[mantissa_tail]
	jnz	highest_bit_found
	call	copy_float_data
	mov	[rdi+FloatData.exponent],-80000000h
	retn
    copy_float_data:
	cmp	rsi,rdi
	je	float_data_ready
	assert	sizeof.FloatData and 11b = 0
	mov	ecx,sizeof.FloatData shr 2
	rep	movsd
	sub	rsi,sizeof.FloatData
	sub	rdi,sizeof.FloatData
    float_data_ready:
	retn
    highest_bit_found:
	not	ecx
	add	ecx,32
	mov	rax,rdx
	shl	eax,5
	add	eax,ecx
	neg	eax
	jz	copy_float_data
	add	eax,[rsi+FloatData.exponent]
	jo	copy_float_data
	mov	[rdi+FloatData.exponent],eax
	add	rdi,FloatData.mantissa
    shift_mantissa_up:
	push	rdx
	xor	eax,eax
	cmp	edx,MANTISSA_SEGMENTS-1
	ja	shift_mantissa_tail_up
	mov	eax,[rsi+FloatData.mantissa+rdx*4]
	je	shift_mantissa_tail_up
    shift_mantissa_segment_up:
	inc	edx
	mov	ebx,[rsi+FloatData.mantissa+rdx*4]
	shld	eax,ebx,cl
	stosd
	mov	rax,rbx
	cmp	edx,MANTISSA_SEGMENTS-1
	jne	shift_mantissa_segment_up
    shift_mantissa_tail_up:
	mov	ebx,[mantissa_tail]
	and	ebx,not 1
	shld	eax,ebx,cl
	stosd
	mov	rax,rbx
	shl	eax,cl
	pop	rcx
	jrcxz	mantissa_normalized
	stosd
	dec	ecx
	xor	eax,eax
	rep	stosd
    mantissa_normalized:
	and	[mantissa_tail],1
	or	[mantissa_tail],eax
	sub	rdi,FloatData.mantissa + MANTISSA_SEGMENTS*4
	mov	eax,[rsi+FloatData.attributes]
	mov	[rdi+FloatData.attributes],eax
	retn

unnormalize_float:
; in:
;  rsi - source FloatData
;  rdi - destination FloatData
;  ecx = target exponent
;  [mantissa_tail] = additional bits of source mantissa, lowest bit indicating that there are set bits far down
; out:
;  [mantissa_tail] = additional bits of destination mantissa, lowest bit indicating that there are set bits far down
; preserves: rsi, rdi
; note:
;  when target exponent is smaller than the actual one, the overflowing bits are ignored
;  float attributes are ignored
	mov	eax,[rsi+FloatData.exponent]
	mov	[rdi+FloatData.exponent],ecx
	sub	ecx,eax
	jz	copy_float_data
	js	contrary_unnormalization
	mov	rbx,rcx
	shr	ebx,5
	and	cl,11111b
	add	rdi,FloatData.mantissa + (MANTISSA_SEGMENTS-1)*4
	std
	mov	edx,MANTISSA_SEGMENTS
	sub	edx,ebx
	push	rbx
	mov	rbx,rdx
	mov	edx,MANTISSA_SEGMENTS
	mov	eax,[mantissa_tail]
    collect_far_mantissa:
	cmp	edx,ebx
	je	far_mantissa_collected
	or	[mantissa_tail],eax
	mov	eax,[rsi+FloatData.mantissa+(rdx-1)*4]
	dec	edx
	jz	unnormalization_underflow
	jmp	collect_far_mantissa
    far_mantissa_collected:
	mov	ebx,[rsi+FloatData.mantissa+(rdx-1)*4]
	shrd	eax,ebx,cl
	mov	r11d,[mantissa_tail]
	mov	[mantissa_tail],eax
	mov	eax,r11d
	test	eax,eax
	setnz	al
	and	eax,1
	or	[mantissa_tail],eax
	dec	edx
	jz	shift_first_mantissa_segment_down
    shift_mantissa_segment_down:
	mov	rax,rbx
	mov	ebx,[rsi+FloatData.mantissa+(rdx-1)*4]
	shrd	eax,ebx,cl
	stosd
	dec	edx
	jnz	shift_mantissa_segment_down
    shift_first_mantissa_segment_down:
	mov	eax,[rsi+FloatData.mantissa]
	shr	eax,cl
	stosd
	pop	rcx
    zero_higher_mantissa_segments:
	xor	eax,eax
	rep	stosd
	sub	rdi,FloatData.mantissa-4
	cld
	mov	eax,[rsi+FloatData.attributes]
	mov	[rdi+FloatData.attributes],eax
	retn
    unnormalization_underflow:
	cmp	edx,ebx
	je	only_mantissa_tail
	or	[mantissa_tail],eax
	xor	eax,eax
    only_mantissa_tail:
	shr	eax,cl
	mov	r11d,[mantissa_tail]
	mov	[mantissa_tail],eax
	mov	eax,r11d
	test	eax,eax
	setnz	al
	and	eax,1
	or	[mantissa_tail],eax
	pop	rbx
	mov	ecx,MANTISSA_SEGMENTS
	jmp	zero_higher_mantissa_segments
    contrary_unnormalization:
	add	rdi,FloatData.mantissa
	neg	ecx
	mov	rdx,rcx
	shr	edx,5
	cmp	edx,MANTISSA_SEGMENTS
	ja	unnormalization_overflow
	and	cl,11111b
	jmp	shift_mantissa_up
    unnormalization_overflow:
	; Even a fully shifted-out mantissa needs defined attributes.
	; The destination can be a reused scratch slot in the process heap.
	mov	eax,[rsi+FloatData.attributes]
	mov	[rdi-FloatData.mantissa+FloatData.attributes],eax
	mov	ecx,MANTISSA_SEGMENTS
	xor	eax,eax
	rep	stosd
	sub	rdi,FloatData.mantissa + MANTISSA_SEGMENTS*4
	retn

round_float:
; in:
;  rdi - FloatData
;  [mantissa_tail] = additional bits of mantissa, lowest bit indicating that there are set bits far down
; preserves: rbx, rsi, rdi
	test	[mantissa_tail],1 shl 31
	jz	rounding_done
	test	[mantissa_tail],not (1 shl 31)
	jnz	round_up
	test	[rdi+FloatData.mantissa+(MANTISSA_SEGMENTS-1)*4],1
	jz	rounding_done
    round_up:
	mov	edx,MANTISSA_SEGMENTS
    increment_mantissa:
	inc	[rdi+FloatData.mantissa+(rdx-1)*4]
	jnz	rounding_done
	dec	edx
	jnz	increment_mantissa
	or	[rdi+FloatData.mantissa],80000000h
	add	[rdi+FloatData.exponent],1
	jo	float_overflow
    rounding_done:
	retn
    float_overflow:
	or	[rdi+FloatData.attributes],FLOAT_INFINITE
	retn

add_floats:
; in:
;  rbx - FloatData with first addend
;  rsi - FloatData with second addend
;  rdi - FloatData where sum should be stored
; preserves: rdi
	test	[rbx+FloatData.attributes],FLOAT_NEGATIVE
	setnz	[first_sign]
	test	[rsi+FloatData.attributes],FLOAT_NEGATIVE
	setnz	[second_sign]
    float_summator:
	call	get_float_exponent
	mov	rcx,rax
	xchg	rsi,rbx
	call	get_float_exponent
	cmp	eax,ecx
	jge	significant_mantissa_selected
	xchg	rsi,rbx
	mov	al,[first_sign]
	mov	r11b,[second_sign]
	mov	[second_sign],al
	mov	al,r11b
	mov	[first_sign],al
    significant_mantissa_selected:
	push	rdi
	mov	eax,[rsi+FloatData.mantissa]
	test	eax,eax
	js	align_second_mantissa
	push	rbx
	mov	rdi,[temporary_floats]
	and	[mantissa_tail],0
	call	normalize_float
	mov	rsi,rdi
	pop	rbx
    align_second_mantissa:
	push	rsi
	and	[mantissa_tail],0
	mov	ecx,[rsi+FloatData.exponent]
	mov	rsi,rbx
	mov	rdi,[temporary_floats]
	add	rdi,sizeof.FloatData
	call	unnormalize_float
	mov	rbx,rdi
	pop	rsi
	pop	rdi
	mov	eax,[rsi+FloatData.attributes]
	or	eax,[rbx+FloatData.attributes]
	and	eax,FLOAT_INFINITE or FLOAT_INDETERMINATE
	mov	[rdi+FloatData.attributes],eax
	mov	ecx,[rsi+FloatData.exponent]
	mov	[rdi+FloatData.exponent],ecx
	mov	al,[first_sign]
	xor	al,[second_sign]
	jnz	opposite_mantissa
	mov	ecx,MANTISSA_SEGMENTS
	clc
    add_mantissa_segments:
	mov	eax,[rsi+FloatData.mantissa+(rcx-1)*4]
	adc	eax,[rbx+FloatData.mantissa+(rcx-1)*4]
	mov	[rdi+FloatData.mantissa+(rcx-1)*4],eax
	loop	add_mantissa_segments
	jnc	sum_value_ready
	mov	ecx,[rdi+FloatData.exponent]
	add	ecx,1
	jo	float_overflow
	mov	rsi,rdi
	call	unnormalize_float
	or	[rdi+FloatData.mantissa],80000000h
	jmp	sum_value_ready
    opposite_mantissa:
	xor	ecx,ecx
    compare_mantissa_segments:
	mov	eax,[rsi+FloatData.mantissa+rcx*4]
	cmp	eax,[rbx+FloatData.mantissa+rcx*4]
	ja	keep_mantissa_sources
	jb	switch_mantissa_sources
	inc	ecx
	cmp	ecx,MANTISSA_SEGMENTS
	jne	compare_mantissa_segments
    switch_mantissa_sources:
	xchg	rsi,rbx
	mov	al,[first_sign]
	mov	r11b,[second_sign]
	mov	[second_sign],al
	mov	al,r11b
	mov	[first_sign],al
	clc
	jmp	mantissa_subtraction_ready
    keep_mantissa_sources:
	neg	[mantissa_tail]
    mantissa_subtraction_ready:
	mov	ecx,MANTISSA_SEGMENTS
    subtract_mantissa_segments:
	mov	eax,[rsi+FloatData.mantissa+(rcx-1)*4]
	sbb	eax,[rbx+FloatData.mantissa+(rcx-1)*4]
	mov	[rdi+FloatData.mantissa+(rcx-1)*4],eax
	loop	subtract_mantissa_segments
	mov	rsi,rdi
	call	normalize_float
    sum_value_ready:
	xor	eax,eax
	cmp	[first_sign],0
	je	round_float
	or	[rdi+FloatData.attributes],FLOAT_NEGATIVE
	jmp	round_float

subtract_floats:
; in:
;  rbx - FloatData with minuend
;  rsi - FloatData with subtrahend
;  rdi - FloatData where difference should be stored
; preserves: rdi
	test	[rbx+FloatData.attributes],FLOAT_NEGATIVE
	setnz	[first_sign]
	test	[rsi+FloatData.attributes],FLOAT_NEGATIVE
	setz	[second_sign]
	jmp	float_summator

multiply_float_by_unsigned_int:
; in:
;  rsi - source FloatData
;  ecx = unsigned multiplier
;  rdi - FloatData where multipled value should be stored
; preserves: rdi
	mov	[multiplier],ecx
	cmp	rsi,rdi
	je	multiply_mantissa
	mov	eax,[rsi+FloatData.attributes]
	mov	edx,[rsi+FloatData.exponent]
	mov	[rdi+FloatData.attributes],eax
	mov	[rdi+FloatData.exponent],edx
    multiply_mantissa:
	xor	edx,edx
	mov	[mantissa_tail],edx
	mov	ecx,MANTISSA_SEGMENTS
    multiply_mantissa_segments:
	mov	rbx,rdx
	mov	eax,[rsi+FloatData.mantissa+(rcx-1)*4]
	mul	[multiplier]
	add	eax,ebx
	mov	[rdi+FloatData.mantissa+(rcx-1)*4],eax
	loop	multiply_mantissa_segments
	mov	rsi,rdi
	bsr	ecx,edx
	jz	normalize_float
	inc	ecx
	mov	rax,rcx
	neg	cl
	add	cl,32
	shl	edx,cl
	push	rdx
	mov	rcx,rax
	add	ecx,[rsi+FloatData.exponent]
	jo	float_overflow
	call	unnormalize_float
	pop	rax
	or	[rdi+FloatData.mantissa],eax
	jmp	round_float

multiply_floats:
; in:
;  rbx - FloatData with first factor
;  rsi - FloatData with second factor
;  rdi - FloatData where product should be stored
; preserves: rdi
	test	[rsi+FloatData.attributes],FLOAT_INFINITE or FLOAT_INDETERMINATE
	jnz	first_factor_not_zero
	call	get_float_exponent
	jz	multiply_zero_float
    first_factor_not_zero:
	xchg	rsi,rbx
	test	[rsi+FloatData.attributes],FLOAT_INFINITE or FLOAT_INDETERMINATE
	jnz	second_factor_not_zero
	call	get_float_exponent
	jz	multiply_zero_float
    second_factor_not_zero:
	mov	eax,[rbx+FloatData.attributes]
	mov	edx,[rsi+FloatData.attributes]
	xor	eax,edx
	and	edx,FLOAT_INFINITE or FLOAT_INDETERMINATE
	or	eax,edx
	mov	[rdi+FloatData.attributes],eax
	mov	eax,[rbx+FloatData.exponent]
	add	eax,[rsi+FloatData.exponent]
	jo	exponent_overflow
	inc	eax
	jo	exponent_overflow
	mov	[rdi+FloatData.exponent],eax
	; Multiply the two 128-bit significands as pairs of 64-bit limbs.
	; The source dwords are most significant first. Load both factors
	; before storing anything because the result can alias either one.
	assert	MANTISSA_SEGMENTS = 4
	mov	r8,qword [rbx+FloatData.mantissa+8]
	mov	r9,qword [rbx+FloatData.mantissa]
	mov	r10,qword [rsi+FloatData.mantissa+8]
	mov	r11,qword [rsi+FloatData.mantissa]
	rol	r8,32
	rol	r9,32
	rol	r10,32
	rol	r11,32

	; The original dword loop folds the first three partial products
	; of the fourth diagonal into the sticky bit as well. Preserve
	; this even for exact halfway products (e.g. 3335.456e51).
	mov	eax,[rbx+FloatData.mantissa+12]
	imul	eax,[rsi+FloatData.mantissa]
	mov	ecx,[rbx+FloatData.mantissa+8]
	imul	ecx,[rsi+FloatData.mantissa+4]
	mov	edx,[rbx+FloatData.mantissa+4]
	imul	edx,[rsi+FloatData.mantissa+8]
	or	eax,ecx
	or	eax,edx
	mov	ebx,eax

	mov	rax,r8
	mul	r10
	or	rbx,rax
	mov	rcx,rdx
	mov	rax,r9
	mul	r10
	add	rcx,rax
	adc	rdx,0
	mov	rsi,rdx
	mov	rax,r8
	mul	r11
	xor	r8d,r8d
	add	rcx,rax
	adc	rsi,rdx
	adc	r8d,0
	mov	rax,r9
	mul	r11
	add	rax,rsi
	adc	rdx,r8

	; RDX:RAX:RCX holds the upper 192 bits. Keep bits 127..96
	; for normalization and fold all lower bits into the sticky bit.
	rol	rdx,32
	rol	rax,32
	mov	qword [rdi+FloatData.mantissa],rdx
	mov	qword [rdi+FloatData.mantissa+8],rax
	mov	eax,ecx
	or	rax,rbx
	setnz	al
	movzx	eax,al
	shr	rcx,32
	or	ecx,eax
	mov	[mantissa_tail],ecx
	mov	rsi,rdi
	call	normalize_float
	jmp	round_float
    multiply_zero_float:
	mov	eax,[rbx+FloatData.attributes]
	test	eax,FLOAT_INFINITE or FLOAT_INDETERMINATE
	jnz	indeterminate_product
	mov	edx,[rsi+FloatData.attributes]
	and	edx,FLOAT_NEGATIVE
	xor	eax,edx
	mov	[rdi+FloatData.attributes],eax
	xor	eax,eax
    zero_float_result:
	mov	[rdi+FloatData.exponent],eax
	xor	eax,eax
	add	rdi,FloatData.mantissa
	mov	ecx,MANTISSA_SEGMENTS
	rep	stosd
	sub	rdi,FloatData.mantissa + MANTISSA_SEGMENTS*4
	retn
    indeterminate_product:
	or	[rdi+FloatData.attributes],FLOAT_INDETERMINATE
	retn
    exponent_overflow:
	js	float_overflow
	mov	[rdi+FloatData.attributes],FLOAT_UNDERFLOW
	jmp	zero_float_result

multiply_float_by_power_of_ten:
; in:
;  rsi - FloatData with number to multiply
;  ecx = signed number representing exponent
;  rdi - FloatData for the result
; preserves: rdi
	call	get_float_exponent
	jz	copy_float_data
	cmp	ecx,0
	je	copy_float_data
	jl	negative_power_of_ten
	mov	[exponent],ecx
	mov	rbx,rdi
	mov	rdi,[temporary_floats]
	xor	eax,eax
	mov	[rdi+FloatData.attributes],eax
	mov	al,3
	mov	[rdi+FloatData.exponent],eax
	add	rdi,FloatData.mantissa
	mov	eax,0A0000000h
	stosd
	xor	eax,eax
	mov	ecx,MANTISSA_SEGMENTS-1
	rep	stosd
	mov	rdi,rbx
    get_power_bit:
	shr	[exponent],1
	jnc	square_multiplier
	mov	rbx,[temporary_floats]
	call	multiply_floats
	test	[rdi+FloatData.attributes],FLOAT_UNDERFLOW
	jnz	power_exhausted
    square_multiplier:
	cmp	[exponent],0
	je	power_exhausted
	push	rdi
	mov	rbx,[temporary_floats]
	mov	rsi,rbx
	mov	rdi,rbx
	call	multiply_floats
	test	[rdi+FloatData.attributes],FLOAT_UNDERFLOW
	jnz	power_of_ten_underflow
	pop	rdi
	mov	rsi,rdi
	jmp	get_power_bit
    power_exhausted:
	retn
    negative_power_of_ten:
	neg	ecx
	mov	[exponent],ecx
	mov	rbx,rdi
	mov	rdi,[temporary_floats]
	xor	eax,eax
	mov	[rdi+FloatData.attributes],eax
	or	eax,-4
	mov	[rdi+FloatData.exponent],eax
	add	rdi,FloatData.mantissa
	mov	eax,0CCCCCCCCh
	mov	ecx,MANTISSA_SEGMENTS
	dec	ecx
	rep	stosd
	inc	eax
	stosd
	mov	rdi,rbx
	jmp	get_power_bit
    power_of_ten_underflow:
	pop	rdi
	or	[rdi+FloatData.attributes],FLOAT_UNDERFLOW
	retn

multiplicative_inverse:
; in:
;  rsi - source FloatData
;  rdi - destination FloatData
; preserves: rdi
	and	[mantissa_tail],0
	call	normalize_float
	mov	eax,[rdi+FloatData.attributes]
	test	eax,FLOAT_INFINITE
	jnz	reverse_of_infinity
	mov	ecx,[rdi+FloatData.exponent]
	cmp	ecx,-80000000h
	je	float_overflow
	and	[rdi+FloatData.attributes],0
	or	[rdi+FloatData.exponent],-1
	push	rax rcx rdi
	mov	[iterations],3 + bsr (MANTISSA_SEGMENTS+1)
	mov	rbx,rdi
	mov	rdi,[temporary_floats]
	add	rdi,2*sizeof.FloatData
	xor	eax,eax
	mov	[rdi+FloatData.attributes],eax
	inc	eax
	mov	[rdi+FloatData.exponent],eax
	add	rdi,FloatData.mantissa
	mov	ecx,MANTISSA_SEGMENTS
	mov	eax,0B4B4B4B4h
	rep	stosd
	assert	FloatData.mantissa + MANTISSA_SEGMENTS*4 = sizeof.FloatData
	xor	eax,eax
	mov	[rdi+FloatData.attributes],eax
	mov	[rdi+FloatData.exponent],eax
	add	rdi,FloatData.mantissa
	mov	ecx,MANTISSA_SEGMENTS
	mov	eax,0F0F0F0F0h
	rep	stosd
	sub	rdi,FloatData.mantissa + MANTISSA_SEGMENTS*4
	mov	rsi,rdi
	call	multiply_floats
	lea	rbx,[rdi-sizeof.FloatData]
	mov	rsi,rdi
	mov	rdi,rbx
    newton_raphson_iteration:
	call	subtract_floats
	mov	rbx,rdi
	mov	rsi,rdi
	add	rdi,sizeof.FloatData
	call	multiply_floats
	mov	rbx,[rsp]
	mov	rsi,rdi
	call	multiply_floats
	mov	rsi,rdi
	sub	rdi,sizeof.FloatData
	inc	[rdi+FloatData.exponent]
	mov	rbx,rdi
	dec	[iterations]
	jnz	newton_raphson_iteration
	pop	rdi
	call	subtract_floats
	pop	rcx rax
	not	ecx
	add	[rdi+FloatData.exponent],ecx
	and	[rdi+FloatData.attributes],FLOAT_INFINITE or FLOAT_INDETERMINATE
	or	[rdi+FloatData.attributes],eax
	retn
    reverse_of_infinity:
	and	eax,FLOAT_NEGATIVE or FLOAT_INDETERMINATE
	mov	[rdi+FloatData.attributes],eax
	xor	eax,eax
	jmp	zero_float_result

divide_floats:
; in:
;  rbx - FloatData with dividend
;  rsi - FloatData with divisor
;  rdi - FloatData where quotient should be stored
; preserves: rdi
	push	rbx
	call	multiplicative_inverse
	pop	rbx
	mov	rsi,rdi
	call	multiply_floats
	retn

fit_float:
; in:
;  rsi - FloatData
;  ecx = number of bytes that the value has to fit into
;  rdi - buffer for the specified amount of bytes
; preserves: rsi, rdi
	cmp	ecx,2
	je	half_precision
	cmp	ecx,4
	je	single_precision
	cmp	ecx,8
	je	double_precision
	cmp	ecx,10
	je	extended_precision
	cmp	ecx,16
	je	quadruple_precision
	lea	rdx,[_invalid_value]
	call	clear_data_unit
	jmp	register_error
    float_out_of_range:
	lea	rdx,[_value_out_of_range]
	call	clear_data_unit
	jmp	register_error
    zero_float:
	dec	ecx
	xor	al,al
	rep	stosb
	test	[rsi+FloatData.attributes],FLOAT_NEGATIVE
	setnz	al
	ror	al,1
	stosb
	retn
    half_precision:
	call	get_float_exponent
	jz	zero_float
	mov	ebx,[rsi+FloatData.exponent]
	sub	ebx,eax
	add	eax,0Fh
	js	half_precision_denormal
	je	half_precision_denormal
	cmp	eax,1Fh
	jae	float_out_of_range
	mov	ecx,10
	shl	eax,cl
	mov	[rdi],ax
	inc	ebx
	call	read_mantissa_bits
	or	[rdi],ax
	call	get_mantissa_rounding_increment
	add	[rdi],ax
	mov	dx,1Fh shl 10
	mov	ax,dx
	and	ax,[rdi]
	cmp	ax,dx
	je	float_out_of_range
      half_precision_ok:
	test	[rsi+FloatData.attributes],FLOAT_NEGATIVE
	setnz	al
	shl	ax,15
	or	[rdi],ax
	retn
      half_precision_denormal:
	neg	eax
	mov	ecx,10
	sub	ecx,eax
	jc	float_out_of_range
	call	read_mantissa_bits
	mov	[rdi],ax
	call	get_mantissa_rounding_increment
	add	[rdi],ax
	jz	float_out_of_range
	jmp	half_precision_ok
    single_precision:
	call	get_float_exponent
	jz	zero_float
	mov	ebx,[rsi+FloatData.exponent]
	sub	ebx,eax
	add	eax,7Fh
	js	single_precision_denormal
	je	single_precision_denormal
	cmp	eax,0FFh
	jae	float_out_of_range
	mov	ecx,23
	shl	eax,cl
	mov	[rdi],eax
	inc	ebx
	call	read_mantissa_bits
	or	[rdi],eax
	call	get_mantissa_rounding_increment
	add	[rdi],eax
	mov	edx,0FFh shl 23
	mov	rax,rdx
	and	eax,[rdi]
	cmp	eax,edx
	je	float_out_of_range
      single_precision_ok:
	test	[rsi+FloatData.attributes],FLOAT_NEGATIVE
	setnz	al
	shl	eax,31
	or	[rdi],eax
	retn
      single_precision_denormal:
	neg	eax
	mov	ecx,23
	sub	ecx,eax
	jc	float_out_of_range
	call	read_mantissa_bits
	mov	[rdi],eax
	call	get_mantissa_rounding_increment
	add	[rdi],eax
	jz	float_out_of_range
	jmp	single_precision_ok
    double_precision:
	call	get_float_exponent
	jz	zero_float
	mov	ebx,[rsi+FloatData.exponent]
	sub	ebx,eax
	add	eax,3FFh
	js	double_precision_denormal
	je	double_precision_denormal
	cmp	eax,7FFh
	jae	float_out_of_range
	mov	ecx,20
	shl	eax,cl
	mov	[rdi+4],eax
	inc	ebx
	call	read_mantissa_bits
	or	[rdi+4],eax
	mov	ecx,32
	call	read_mantissa_bits
	mov	[rdi],eax
	call	get_mantissa_rounding_increment
	xor	edx,edx
	add	[rdi],eax
	adc	[rdi+4],edx
	mov	edx,7FFh shl 20
	mov	rax,rdx
	and	eax,[rdi+4]
	cmp	eax,edx
	je	float_out_of_range
      double_precision_ok:
	test	[rsi+FloatData.attributes],FLOAT_NEGATIVE
	setnz	al
	shl	eax,31
	or	[rdi+4],eax
	retn
      double_precision_denormal:
	neg	eax
	mov	ecx,52
	sub	ecx,eax
	jc	float_out_of_range
	xor	eax,eax
	cmp	ecx,32
	jbe	double_precision_denormal_high_segment_ready
	sub	ecx,32
	call	read_mantissa_bits
	mov	ecx,32
      double_precision_denormal_high_segment_ready:
	mov	[rdi+4],eax
	call	read_mantissa_bits
	mov	[rdi],eax
	call	get_mantissa_rounding_increment
	xor	edx,edx
	add	[rdi],eax
	jc	double_precision_denormal_carry
	jnz	double_precision_ok
	cmp	[rdi+4],edx
	je	float_out_of_range
	jmp	double_precision_ok
      double_precision_denormal_carry:
	adc	[rdi+4],edx
	jmp	double_precision_ok
    extended_precision:
	call	get_float_exponent
	jz	zero_float
	mov	ebx,[rsi+FloatData.exponent]
	sub	ebx,eax
	add	eax,3FFFh
	js	extended_precision_denormal
	jz	extended_precision_denormal
	cmp	eax,7FFFh
	jae	float_out_of_range
	mov	[rdi+8],ax
	mov	ecx,32
	call	read_mantissa_bits
	mov	[rdi+4],eax
	mov	ecx,32
	call	read_mantissa_bits
	mov	[rdi],eax
	call	get_mantissa_rounding_increment
	xor	edx,edx
	add	[rdi],eax
	adc	[rdi+4],edx
	jnc	extended_precision_ok
	or	byte [rdi+7],80h
	inc	word [rdi+8]
	cmp	word [rdi+8],7FFFh
	je	float_out_of_range
      extended_precision_ok:
	test	[rsi+FloatData.attributes],FLOAT_NEGATIVE
	setnz	al
	shl	ax,15
	or	[rdi+8],ax
	retn
      extended_precision_denormal:
	and	word [rdi+8],0
	neg	eax
	mov	ecx,63
	sub	ecx,eax
	jc	float_out_of_range
	xor	eax,eax
	cmp	ecx,32
	jbe	extended_precision_denormal_high_segment_ready
	sub	ecx,32
	call	read_mantissa_bits
	mov	ecx,32
      extended_precision_denormal_high_segment_ready:
	mov	[rdi+4],eax
	call	read_mantissa_bits
	mov	[rdi],eax
	call	get_mantissa_rounding_increment
	xor	edx,edx
	add	[rdi],eax
	jc	extended_precision_denormal_carry
	jnz	extended_precision_ok
	cmp	[rdi+4],edx
	je	float_out_of_range
	jmp	extended_precision_ok
      extended_precision_denormal_carry:
	adc	[rdi+4],edx
	jns	extended_precision_ok
	inc	byte [rdi+8]
	jmp	extended_precision_ok
    quadruple_precision:
	call	get_float_exponent
	jz	zero_float
	mov	ebx,[rsi+FloatData.exponent]
	sub	ebx,eax
	add	eax,3FFFh
	js	quadruple_precision_denormal
	je	quadruple_precision_denormal
	cmp	eax,7FFFh
	jae	float_out_of_range
	mov	ecx,16
	shl	eax,cl
	mov	[rdi+12],eax
	inc	ebx
	call	read_mantissa_bits
	or	[rdi+12],eax
	mov	ecx,32
	call	read_mantissa_bits
	mov	[rdi+8],eax
	mov	ecx,32
	call	read_mantissa_bits
	mov	[rdi+4],eax
	mov	ecx,32
	call	read_mantissa_bits
	mov	[rdi],eax
	call	get_mantissa_rounding_increment
	xor	edx,edx
	add	[rdi],eax
	adc	[rdi+4],edx
	adc	[rdi+8],edx
	adc	[rdi+12],edx
	mov	edx,7FFFh shl 16
	mov	rax,rdx
	and	eax,[rdi+12]
	cmp	eax,edx
	je	float_out_of_range
      quadruple_precision_ok:
	test	[rsi+FloatData.attributes],FLOAT_NEGATIVE
	setnz	al
	shl	eax,31
	or	[rdi+12],eax
	retn
      quadruple_precision_denormal:
	neg	eax
	mov	ecx,112
	sub	ecx,eax
	jc	float_out_of_range
	xor	eax,eax
	sub	ecx,96
	jbe	quadruple_precision_denormal_first_segment_ready
	call	read_mantissa_bits
	xor	ecx,ecx
      quadruple_precision_denormal_first_segment_ready:
	mov	[rdi+12],eax
	add	ecx,96
	xor	eax,eax
	sub	ecx,64
	jbe	quadruple_precision_denormal_second_segment_ready
	call	read_mantissa_bits
	xor	ecx,ecx
      quadruple_precision_denormal_second_segment_ready:
	mov	[rdi+8],eax
	add	ecx,64
	xor	eax,eax
	sub	ecx,32
	jbe	quadruple_precision_denormal_third_segment_ready
	call	read_mantissa_bits
	xor	ecx,ecx
      quadruple_precision_denormal_third_segment_ready:
	mov	[rdi+4],eax
	add	ecx,32
	call	read_mantissa_bits
	mov	[rdi],eax
	call	get_mantissa_rounding_increment
	xor	edx,edx
	add	[rdi],eax
	jc	quadruple_precision_denormal_carry
	jnz	quadruple_precision_ok
	or	edx,[rdi+4]
	or	edx,[rdi+8]
	or	edx,[rdi+12]
	jz	float_out_of_range
	jmp	quadruple_precision_ok
      quadruple_precision_denormal_carry:
	adc	[rdi+4],edx
	adc	[rdi+8],edx
	adc	[rdi+12],edx
	jmp	quadruple_precision_ok
    read_mantissa_bits:
	add	ebx,ecx
	mov	rdx,rbx
	dec	edx
	mov	al,dl
	shr	edx,5
	and	al,11111b
	inc	al
	mov	ch,cl
	cmp	edx,MANTISSA_SEGMENTS
	ja	out_of_mantissa_bits
	je	read_from_mantissa_border
	mov	cl,32
	sub	cl,al
	cmp	al,ch
	jae	read_from_single_mantissa_segment
	mov	eax,[rsi+FloatData.mantissa+rdx*4]
	mov	edx,[rsi+FloatData.mantissa+(rdx-1)*4]
	shrd	eax,edx,cl
	jmp	cut_out_mantissa_bits
      read_from_single_mantissa_segment:
	mov	eax,[rsi+FloatData.mantissa+rdx*4]
	shr	eax,cl
      cut_out_mantissa_bits:
	mov	cl,ch
	cmp	cl,32
	je	mantissa_bits_ok
	mov	edx,1
	shl	edx,cl
	dec	edx
	and	eax,edx
      mantissa_bits_ok:
	retn
      read_from_mantissa_border:
	cmp	al,32
	jae	out_of_mantissa_bits
	mov	cl,al
	mov	eax,[rsi+FloatData.mantissa+(rdx-1)*4]
	shl	eax,cl
	jmp	cut_out_mantissa_bits
      out_of_mantissa_bits:
	xor	eax,eax
	retn
    get_mantissa_rounding_increment:
	mov	al,bl
	shr	ebx,5
	and	al,11111b
	mov	cl,31
	sub	cl,al
	cmp	ebx,MANTISSA_SEGMENTS
	jae	no_rounding_increment
	mov	edx,1
	shl	edx,cl
	mov	eax,[rsi+FloatData.mantissa+rbx*4]
	test	eax,edx
	jz	no_rounding_increment
	dec	edx
	and	eax,edx
	jnz	rounding_increment_needed
	mov	rdx,rbx
      check_whole_mantissa:
	inc	edx
	cmp	edx,MANTISSA_SEGMENTS
	jae	rounding_tied
	cmp	dword [rsi+FloatData.mantissa+rdx*4],0
	je	check_whole_mantissa
      rounding_increment_needed:
	mov	eax,1
	retn
      rounding_tied:
	inc	cl
	cmp	cl,32
	jb	test_mantissa_parity
	dec	ebx
      test_mantissa_parity:
	mov	eax,[rsi+FloatData.mantissa+rbx*4]
	shr	eax,cl
	test	eax,1
	jnz	rounding_increment_needed
      no_rounding_increment:
	xor	eax,eax
	retn
