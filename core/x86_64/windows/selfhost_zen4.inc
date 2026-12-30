include '../../examples/x86/include/ext/bmi2.inc'

; The bundled avx512bw.inc uses the mask/memory prefix for the GPR
; forms of KMOVQ too. These two forms require VEX.F2.0F.W1.
macro kmovq? dest*,src*
	AVX_512.parse_operand@dest dest
	AVX_512.parse_operand@src src
	if @dest.type = 'maskreg' & @src.type = 'reg' & @src.size = 8
		AVX.store_instruction@src 16,VEX_F2_0F_W1,92h,@dest.rm
	else if @dest.type = 'reg' & @dest.size = 8 & @src.type = 'maskreg'
		AVX.store_instruction@src 16,VEX_F2_0F_W1,93h,@dest.rm
	else
		kmovq dest,src
	end if
end macro
