; Bytes in one area. Offsets within an area have 32 bits.
;
; size: 1 shl N bytes, all but one reserved
; sweep: 28..33

if ~ definite N
	N := 28
end if

virtual at 0
	area::
	rb 1 shl N - 1
	db 1
end virtual
assert sizeof area = 1 shl N
