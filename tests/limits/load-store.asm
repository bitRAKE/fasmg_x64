; Single bytes loaded, changed and stored.
;
; size: 1 shl N bytes
; sweep: 12..26

if ~ definite N
	N := 12
end if

virtual at 0
	area::
	db 1 shl N dup 1
end virtual

repeat 1 shl N, i:0
	load x:1 from area:i
	store x+1:1 at area:i
end repeat
load x:1 from area:1 shl N - 1
assert x = 2
