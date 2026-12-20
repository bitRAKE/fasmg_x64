; Forward references. All names are read before they are defined, which
; takes a second pass and a walk over every symbol.
;
; size: 1 shl N names
; sweep: 12..22

if ~ definite N
	N := 12
end if

repeat 1 shl N
	dd name#%
end repeat

repeat 1 shl N
	name#% = %
end repeat
