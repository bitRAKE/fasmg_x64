; Nested parentheses.
;
; size: 1 shl N levels
; sweep: 10..24

if ~ definite N
	N := 10
end if

opening = '('
closing = ')'
repeat N
	opening = opening or opening shl (8*(1 shl (%-1)))
	closing = closing or closing shl (8*(1 shl (%-1)))
end repeat
eval 'value = ', string opening, '1', string closing
assert value = 1
