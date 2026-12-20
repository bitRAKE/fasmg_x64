; Duplicated data.
;
; size: 1 shl N units
; sweep: 16..32

if ~ definite N
	N := 16
end if

virtual
	dd 1 shl N dup 1
	assert $ - $$ = 4 shl N
end virtual
