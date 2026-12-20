; Zero divided by a number that needs more than 32 bits
;
; Syntax: 0 / N, 0 mod N, where N >= 1 shl 32 or N <= -(1 shl 32). The
;  dividend may be any expression that is zero, for example $ - $$.
; Expect: both results are zero.
; Cause: find_dividend_length in divide_term_values looks for the highest
;  byte that is not zero. Zero has no such byte, and the search continues
;  below the buffer.
;
; x86_32: hang
; x86_64: pass
; fixed: 31d3c3a

assert 0 / (1 shl 32) = 0
assert 0 mod (1 shl 32) = 0
assert 0 / (-(1 shl 40)) = 0
assert 0 mod (-(1 shl 40)) = 0
assert 0 mod ((1 shl 96) - 1) = 0

; what alignment code may look like
assert ($ - $$) mod (1 shl 32) = 0

; a divisor below this size takes another path
assert 0 mod (1 shl 32 - 1) = 0

; nonzero dividends, smaller and larger than the divisor
assert 5 mod (1 shl 32) = 5
assert -5 mod (1 shl 32) = -5
assert (3 shl 32 + 7) / (1 shl 32) = 3
assert (3 shl 32 + 7) mod (1 shl 32) = 7
