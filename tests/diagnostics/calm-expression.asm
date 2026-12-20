; expect: invalid expression
calminstruction probe value*
	local	number
	compute	number, value
	emit	1, number
end calminstruction
probe 5
probe 5 +
