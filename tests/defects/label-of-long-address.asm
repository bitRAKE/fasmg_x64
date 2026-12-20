; A label of data whose address is stored in about 4 KiB
;
; "Long" is the number of bytes that the value of the address occupies in the
; assembler. It is not the location of the label. An address is an ordinary
; value of the language, without a fixed width, and nothing is placed "at" it
; in memory. It becomes long in two ways:
;
;  - It is a sum of many relocatable terms. Each takes 9 bytes in the 32-bit
;    core and 13 in the AMD64 core, however small the numbers are.
;  - It is a huge number. This has no use as an address. It is only a simple
;    way to choose the length to the byte.
;
; Syntax: NAME db ..., and the other data directives with a label in front,
;  when the current address takes a few bytes less than the 4 KiB that the
;  workspace has at first, or than a later size of it.
;  Not affected: "label NAME:SIZE at ADDRESS", "label NAME:SIZE" and "NAME:".
; Expect: the label has the address, and sizeof gives the unit of its data.
; Cause: define_data_label writes the address to a workspace and then makes
;  room behind it for the size of the unit. That may move the workspace, but
;  the pointer to the address still leads to the old place. The definition of
;  the label is then copied from there, with a wrong length. The failure
;  appears when the label is read.
;
; x86_32: exit 0xc0000005 | error not enough memory
; x86_64: pass
; fixed: d3280c0

; Many relocatable terms, all with the coefficient 1. The 32-bit core fails
; with 453 of them, the AMD64 core did with 313.
base = 0
repeat 460
	element section_base#%
	base = base + section_base#%
	org base
	item#% db 42
	assert item#% - base = 0
	assert sizeof item#% = 1
end repeat

; Numbers of a chosen length
iterate size, 4060, 4068, 4072, 4076, 4079, 4080, 4096
	org 1 shl (size*8)
	number#% db 42
	assert number#% = 1 shl (size*8)
	assert sizeof number#% = 1

	; the same label without data, which takes another path
	label plain#%:1 at 1 shl (size*8)
	assert plain#% = number#%
	assert sizeof plain#% = 1
end iterate
