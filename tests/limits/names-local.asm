; Macro calls with local names. Each call has a namespace of its own.
;
; size: 1 shl N calls
; sweep: 12..22

if ~ definite N
	N := 12
end if

macro call value
	local a, b, c
	a = value
	b = a + 1
	c = b + a
	total = total + c
end macro

total = 0
repeat 1 shl N
	call %
end repeat
assert total = (1 shl N) * (1 shl N + 1) + 1 shl N
