; Quotient of long numbers.
;
; size: dividend of 2 shl N bits, divisor of 1 shl N bits
; sweep: 8..22

if ~ definite N
	N := 8
end if

x = 1 shl (1 shl N) - 1
y = (1 shl (2 shl N) - 1) / x
assert y = x + 2
