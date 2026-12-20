; expect: illegal instruction
macro load_part name*
	include name
end macro
load_part 'included file.inc'
