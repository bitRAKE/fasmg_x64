
macro struct? name
	macro ends?!
			end namespace
		esc end struc
		virtual at 0
			name name
			sizeof.name = $
		end virtual
		purge ends?
	end macro
	esc struc name
		label . : sizeof.name
		namespace .
end macro

include '../../examples/x86/include/x64.inc'
include '../../examples/x86/include/ext/xsave.inc'
include '../../examples/x86/include/ext/avx512bw.inc'

; Branch directly when possible. Both forms preserve arithmetic flags.
macro jrcxz? target
	if target-($+2) >= -128 & target-($+2) <= 127
		jrcxz target
	else
		local taken,skip
		jrcxz taken
		jmp skip
	    taken:
		jmp target
	    skip:
	end if
end macro
