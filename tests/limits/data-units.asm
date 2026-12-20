; Data directives.
;
; size: 1 shl N lines
; sweep: 14..28

if ~ definite N
	N := 14
end if

virtual
	repeat 1 shl N
		dd %
	end repeat
	assert $ - $$ = 4 shl N
end virtual
