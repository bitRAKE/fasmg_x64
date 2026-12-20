; Iterations of a compiled loop.
;
; size: 1 shl N iterations
; sweep: 14..30

if ~ definite N
	N := 14
end if

calminstruction count limit
	compute limit, limit
	local i
	compute i, 0
    more:
	compute i, i + 1
	check i < limit
	jyes more
	check i = limit
	jyes done
	err 'wrong number of iterations'
    done:
end calminstruction

count 1 shl N
