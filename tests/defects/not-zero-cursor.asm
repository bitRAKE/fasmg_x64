; Memory use of "not 0"
;
; Syntax: not 0 as an element of a long data line, in a list or in dup.
; Expect: the bytes are all ones, and memory use is like that of -1.
; Cause: invert_zero stores the length with "neg cl / mov [edi+4],cl",
;  which also turns the length in ECX into 255. Each value then takes
;  259 bytes of the value workspace instead of 5, until the end of the line.
;  On x86_32 ten million units exhaust the address space. The first AMD64
;  port already failed with 24 units, because the cursor passed the
;  committed part of the workspace.
;
; x86_32: error not enough memory
; x86_64: pass
; fixed: 31d3c3a

virtual
	dw 24 dup (not 0)
	load few:48 from $$
	assert few = 1 shl (48*8) - 1
end virtual

virtual
	db 10000000 dup (not 0)
	load last:8 from $-8
	assert last = 1 shl 64 - 1
end virtual
