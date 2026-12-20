; Passes until a chain of forward references is resolved.
;
; size: 1 shl N links, one resolved by each pass
; sweep: 3..12
; options: -p10000000

if ~ definite N
	N := 3
end if

repeat 1 shl N, i:0, j:1
	link#i := link#j + 1
end repeat
repeat 1, last:1 shl N
	link#last := 0
end repeat
assert link0 = 1 shl N
