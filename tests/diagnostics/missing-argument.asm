; expect: missing argument
macro move dest*, src*
	db dest, src
end macro
move 1
