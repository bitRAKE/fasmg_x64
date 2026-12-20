; Accumulated values of $%, $%%, %t and __line__
;
; Syntax: an expression with two or more of these in a long data line.
; Expect: ordinary results.
; Cause: push_computed_value adds the length of the number to a pointer
;  that has already passed its eight bytes. Each value takes eight bytes too
;  many until the end of the line. x86_32 only wastes the space. The first
;  AMD64 port stopped with "not enough memory" from 135 units on.
;
; x86_32: pass
; x86_64: pass
; fixed: 31d3c3a

db 1
dd 5000 dup ($% - $%%)
load last:4 from $-4
assert last = 0

dd 5000 dup (2, $%%, 3)
load second:4 from $-12*5000+4
assert second = 1 + 4*5000 + 4
