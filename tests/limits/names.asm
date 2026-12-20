; Names in one namespace, defined once and read once.
;
; size: 1 shl N names
; sweep: 12..24

if ~ definite N
	N := 12
end if

repeat 1 shl N
	name#% = %
end repeat

total = 0
repeat 1 shl N
	total = total + name#%
end repeat
assert total = (1 shl N) * (1 shl N + 1) / 2
