; expect: Custom error: register 'r99' does not exist
macro push? reg*
	local found
	found = 0
	irp name, rax, rcx, rdx, rbx
		match =name, reg
			found = 1
		end match
	end irp
	if found = 0
		err "register '", `reg, "' does not exist"
	end if
end macro
push rax
push r99
