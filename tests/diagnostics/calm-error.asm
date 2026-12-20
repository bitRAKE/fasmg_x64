; expect: Custom error: operand size not supported
calminstruction mov? dest*, src*
	local	value
	compute	value, src
	check	value > 255
	jyes	too_big
	emit	1, value
	exit
    too_big:
	err	'operand size not supported'
end calminstruction
mov al, 12
mov al, 4096
