; Arguments of one macro call.
;
; size: 1 shl N elements
; sweep: 8..22

if ~ definite N
	N := 8
end if

macro sum values&
	total = 0
	iterate value, values
		total = total + value
	end iterate
end macro

text = ',1'
repeat N
	text = text or text shl (2*8*(1 shl (%-1)))
end repeat
eval 'sum 0', string text
assert total = 1 shl N
