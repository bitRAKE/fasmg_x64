; Virtual areas, after vareas1.g of odd_tests. Each reserves 1 GiB, so the
; total has no meaning as memory.
;
; size: 1 shl N areas
; sweep: 12..24

if ~ definite N
	N := 12
end if

repeat 1 shl N
	virtual at 0
		A#%::
		dd %
		rb 1 shl 30
	end virtual
end repeat

total = 0
repeat 1 shl N
	total = total + sizeof A#%
end repeat
assert total = (1 shl 30 + 4) shl N
