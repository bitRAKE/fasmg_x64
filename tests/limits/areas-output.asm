; Output areas with new addresses, after vareas0.g of odd_tests. Output
; offsets are the sum over all areas.
;
; size: 1 shl N areas
; sweep: 12..24

if ~ definite N
	N := 12
end if

reserved = 0
repeat 1 shl N
	A#%:
	dd %
	rb 1 shl 30
	reserved = reserved + $ - A#% - 4
	section $%%
end repeat
assert $%% = 4 shl N
assert reserved = 1 shl (30+N)
restartout
