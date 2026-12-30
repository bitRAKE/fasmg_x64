include '../../examples/x86/include/x64.inc'
include '../../examples/x86/include/ext/xsave.inc'
include '../../examples/x86/include/ext/avx512bw.inc'
if defined FASMG_ZEN4
	include 'selfhost_zen4.inc'
end if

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

include '../../../packages/x86/include/macro/import64.inc'
include '../../../packages/x86/include/macro/proc64.inc'

; Core routines have a private register ABI. Either stack parity can
; reach an API call, including via a tail jump to a fatal error handler.
; The core reserves R15 and Win64 preserves it. Align dynamically here
; and let the standard invoke handle argument placement and home space.
macro winapi target*,args&
	mov	r15,rsp
	and	rsp,-16
	invoke	target,args
	mov	rsp,r15
end macro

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
