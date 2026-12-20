; expect: exceeded the maximum allowed depth of the stack
; options: -r100
macro descend: n
	db n and 0FFh
	descend n + 1
end macro
descend 1
