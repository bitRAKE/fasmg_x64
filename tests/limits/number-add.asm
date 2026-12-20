; Addition of long numbers.
;
; size: 1 shl N bits, 64 additions
; sweep: 16..35

if ~ definite N
	N := 16
end if

x = 1 shl (1 shl N) - 1
y = x
repeat 64
	y = y + x
end repeat
assert y = x * 65
