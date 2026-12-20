; Conversion of an integer that is wider than the mantissa
;
; Syntax: float N, or dq and its relatives with N converted to floating
;  point, where N has more than 128 bits.
; Expect: the value is rounded to the nearest, a tie to the even mantissa.
; Cause: the AMD64 port lost the upper half of the pointer to the
;  remaining bytes of the number.
;
; x86_32: pass
; x86_64: pass
; fixed: ba977f8

virtual
	dq float (1 shl 200), float (1 shl 200 + 1 shl 147 + 1 shl 100), float (1 shl 200 + 1 shl 147)
	load exact:8 from $$
	load above_half:8 from $$+8
	load half:8 from $$+16
end virtual
assert exact = (200 + 1023) shl 52
assert above_half = exact + 1
assert half = exact
