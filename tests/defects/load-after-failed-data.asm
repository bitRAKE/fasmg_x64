; Data that could not be stored and is loaded by another line
;
; Syntax: a data directive or emit with an invalid value, followed by a load
;  from the same place.
; Expect: the errors of the data lines, the same in every run. The bytes read
;  as zero.
; Cause: the unit was added to the output but not written. The load
;  returned what the memory contained before, so the condition below could
;  hold in one run and fail in the next.
;
; options: -e9
; x86_32: varies
; x86_64: error value of type not allowed in this context
; reject: junk
; fixed: 31d3c3a

virtual at 0
	area::
	ddqq 5.5
	dw 70000
end virtual

load x:34 from area:0
if x
	err 'junk'
end if
