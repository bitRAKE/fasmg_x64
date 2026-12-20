; expect: symbol 'undefined_size' is undefined or out of scope
macro field name*, size*
	name: rb size
end macro
macro record name*, body&
	struc name
		iterate <id,len>, body
			field id, len
		end iterate
	end struc
	inner.start:
	iterate <id,len>, body
		field id, len
	end iterate
end macro
record packet, tag, 4, payload, undefined_size
