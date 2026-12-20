; Source text that is tokenized and assembled once.
;
; size: 1 shl N lines of seven characters
; sweep: 10..24

if ~ definite N
	N := 10
end if

text = 'db 12h' or 10 shl (6*8)
repeat N
	text = text or text shl (7*8*(1 shl (%-1)))
end repeat
eval string text
assert $% = 1 shl N
