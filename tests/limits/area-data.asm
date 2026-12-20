; Initialized bytes in one area. The block has to grow and move.
;
; size: 1 shl N bytes in portions of 4 KiB
; sweep: 20..32

if ~ definite N
	N := 20
end if

virtual at 0
	area::
	repeat 1 shl (N-12)
		emit 4096: %
	end repeat
end virtual
assert sizeof area = 1 shl N
