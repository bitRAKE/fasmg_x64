; Terms of one expression.
;
; size: 1 shl N terms
; sweep: 10..24

if ~ definite N
	N := 10
end if

text = '+1'
repeat N
	text = text or text shl (2*8*(1 shl (%-1)))
end repeat
eval 'sum = 0', string text
assert sum = 1 shl N
