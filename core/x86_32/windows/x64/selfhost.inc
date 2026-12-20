; Use the same x64 instruction set, packed structures and use32on64
; macros as the upstream Linux AMD64 host. The ELF macro is unused.
include '../../linux/x64/selfhost.inc'
include '../kernel32.inc'
include '../../../../packages/x86/include/macro/import64.inc'
include '../../../../packages/x86/include/macro/proc64.inc'

; Core routines have a private register ABI. Either stack parity can
; reach an API call, including via a tail jump to a fatal error handler.
; The core reserves RBP and Win64 preserves it. Align dynamically here
; and let the standard invoke handle argument placement and home space.
macro winapi target*,args&
	mov	rbp,rsp
	and	rsp,-16
	invoke	target,args
	mov	rsp,rbp
end macro
