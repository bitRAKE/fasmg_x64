; Nested namespaces.
;
; size: 1 shl N levels
; sweep: 4..14

if ~ definite N
	N := 4
end if

repeat 1 shl N
	namespace inner
end repeat
value = 1
repeat 1 shl N
	end namespace
end repeat
