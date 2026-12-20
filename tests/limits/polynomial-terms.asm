; Variable terms of one value.
;
; size: 1 shl N elements
; sweep: 6..18

if ~ definite N
	N := 6
end if

total = 0
repeat 1 shl N
	element e#%
	total = total + e#%
end repeat
assert elementsof total = 1 shl N
