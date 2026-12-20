; Recursion of a macro. Every open block, here "if" and "repeat", keeps a copy
; of the complete source stack. Memory grows with the square of the depth. A
; recursion without an open block, for example through CALM, does not have
; this cost.
;
; size: 1 shl N levels
; sweep: 6..18
; options: -r10000000

if ~ definite N
	N := 6
end if

macro descend: level
	if level
		repeat 1, next: level - 1
			descend next
		end repeat
	else
		db 1
	end if
end macro

descend 1 shl N
