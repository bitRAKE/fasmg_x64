; Product of two long numbers.
;
; size: 1 shl N bits each
; sweep: 12..24

if ~ definite N
	N := 12
end if

x = 1 shl (1 shl N) - 1
y = x * x
assert y and 0FFFFh = 1
