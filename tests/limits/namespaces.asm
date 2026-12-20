; Small namespaces, such as structure instances.
;
; size: 1 shl N namespaces with four names each
; sweep: 10..20

if ~ definite N
	N := 10
end if

struc instance value
	label . : 4
	.x = value
	.y = value + 1
	.z = value + 2
	dd .z
end struc

repeat 1 shl N
	item#% instance %
end repeat
assert item1.z = 3
