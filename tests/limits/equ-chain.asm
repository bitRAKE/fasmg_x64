; Symbolic values that refer to one another.
;
; size: 1 shl N links
; sweep: 6..18

if ~ definite N
	N := 6
end if

link0 equ 1
repeat 1 shl N, i:1, j:0
	define link#i link#j
end repeat
repeat 1, i:1 shl N
	assert link#i = 1
end repeat
