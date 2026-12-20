; Offsets of 2 GiB and more within an area
;
; Syntax: a label, $ or an expression with $ after at least 1 shl 31 bytes
;  of one area. Reserved bytes count, so "rb" is enough.
; Expect: the address is the base plus the offset.
; Cause: get_current_address_value and push_current_address store the
;  unsigned 32-bit offset as a signed number of four bytes. The address
;  becomes 4 GiB too low.
;
; x86_32: error assertion failed
; x86_64: pass
; fixed: 31d3c3a

virtual at 0
	rb 1 shl 31 - 1
	below:
	rb 1
	above:
	assert below = 1 shl 31 - 1
	assert above = 1 shl 31
	assert $ = 1 shl 31
end virtual

virtual at 1 shl 40
	rb 3 shl 30
	above_base:
	assert above_base - $$ = 3 shl 30
	assert $ - $$ = 3 shl 30
end virtual

virtual at -16
	rb 1 shl 31 + 1
	rb (-$) and 15
	assert $ = 1 shl 31
end virtual
