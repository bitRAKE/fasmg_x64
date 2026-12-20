; Exact division of a polynomial by a number that needs more than 32 bits
;
; Syntax: (E*A + B) / N with an element E and N beyond 32 bits, where N
;  divides every coefficient.
; Expect: every coefficient is divided. An inexact division is an error,
;  "cannot subdivide variable term".
; Cause: for long divisors divide_term_values tested the attributes of the
;  remainder, which are never zero, instead of its value. Exact divisions
;  were rejected too. If B is zero, zero-by-long-divisor.asm applies first.
;
; x86_32: error cannot subdivide variable term
; x86_64: pass
; fixed: 31d3c3a

element e

; the same quotient, first with a divisor of one byte
x = (e*6 + 4) / 2
assert x scale 1 = 3 & x scale 0 = 2

x = (e*(6 shl 70) + (4 shl 70)) / (2 shl 70)
assert x scale 1 = 3 & x scale 0 = 2

x = (e*(6 shl 70) + (4 shl 70)) / (-(2 shl 70))
assert x scale 1 = -3 & x scale 0 = -2

x = (e*(6 shl 40) + (4 shl 40)) / (2 shl 32)
assert x scale 1 = 3 shl 8 & x scale 0 = 2 shl 8
