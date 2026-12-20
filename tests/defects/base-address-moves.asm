; $$ used in the line that makes its area grow
;
; Syntax: $$ as a value for db and its relatives, or for emit.
; Expect: the base address of the area.
; Cause: $$ evaluates to a pointer to the base address, which is stored in
;  front of the data of the area. The output of the same line may
;  reallocate that block before the value is copied.
;  x86_32 reads the freed block too. No wrong result is known, because its
;  allocators leave those bytes alone. The AMD64 port crashed or
;  reported "value out of allowed range", depending on the heap.
;
; x86_32: pass
; x86_64: pass
; fixed: 31d3c3a

org 5
emit 1000000: $$
load x:1000000 from $$
assert x = 5

repeat 300, i:1
	org i + 1 shl 12000
	db i*7 dup 1
	emit 3000: $$
	load x:3000 from $$ + i*7
	assert x = i + 1 shl 12000
end repeat
