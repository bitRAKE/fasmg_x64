; expect: the target of the jump is not defined in this instruction
calminstruction test value
	check	value > 1
	jyes	big
	exit
end calminstruction
