struct SymbolTree_Root
	attributes db ?		; SYMTREE_#
	flags db ?			; NAMESPACE_#
	parameters db ?		; SPECPARM_#
	reserved db ?
	padding dd ?
	parent_branch dq ?		; pointer to namespace SymbolTree_Foliage
	current_label dq ?		; pointer to selected SymbolTree_Foliage
	chain dq ?			; pointer to another SymbolTree_Root
      ; root_node SymbolTree_Node
ends

; The low bit corresponds to branches[0]. Slots are never vacated.
; A slot on the last regular level holds a list of SymbolTree_Foliage.
; When the list gets long it is replaced with a pointer to another
; SymbolTree_Node, marked with TREE_DEEPER_NODE in its lowest bit.
struct SymbolTree_Node
	branches rq 1 shl TREE_NODE_BITS
	occupied dq ?
ends

struct SymbolTree_Foliage
	name_kind db ?			; NAME_#
	flags db ?			; FOLIAGE_#
	reserved dw ?
	name_hash dd ?
	name_length dq ?		; NAME_ABSTRACT stores a namespace or counter here
	name_data dq ?
	root dq ?			; pointer to SymbolTree_Root
	next dq ?			; pointer to another SymbolTree_Foliage
	child_namespace dq ?		; pointer to descendant SymbolTree_Root
      ; first_leaf SymbolTree_Leaf
ends

struct SymbolTree_Leaf
	class db ?			; SYMCLASS_#
	flags db ?			; SYM_#
	extra_flags db ?		; SYMX_#
	reserved db ?
	last_use_pass dd ?
	definition dq ?		; pointer to ValueDefinition
	retired_definition dq ?
	next dq ?			; pointer to another SymbolTree_Leaf within SymbolTree_Foliage
	branch dq ?			; pointer to SymbolTree_Foliage
	fallback_neighbour dq ?	; pointer to another SymbolTree_Leaf
	fallback_parent dq ?		; pointer to another SymbolTree_Leaf
ends

struct ValueDefinition
	type db ?			; VALTYPE_#
	flags db ?			; VAL_#
	attribute db ?
	reserved db ?
	pass dd ?
	value dq ?
	value_length dd ?
	block_length dd ?
	reference_count dd ?		; number of distinct references to current value
	padding dd ?
	previous dq ?			; pointer to another ValueDefinition
	interlink dq ?
ends

; The arena starts after a qword link. All element sizes must keep
; the next allocation and pointer fields naturally aligned.
assert sizeof.SymbolTree_Root mod 8 = 0
assert sizeof.SymbolTree_Foliage mod 8 = 0
assert sizeof.SymbolTree_Leaf mod 8 = 0
assert sizeof.ValueDefinition mod 8 = 0

TREE_HEIGHT = 3
TREE_NODE_BITS = 5
assert 1 shl TREE_NODE_BITS <= 64
TREE_DEEPER_NODE = 1
TREE_MAXIMUM_HEIGHT = 32 / TREE_NODE_BITS
TREE_CROWDED_SLOT = 8	; foliage list length that calls for another level

FNV_PRIME = 16777619
FNV_OFFSET = 2166136261

SYMTREE_LOCAL = 1
SYMTREE_WITH_CASEINSENSITIVE_PARAMETERS = 2

NAMESPACE_UNATTACHED = 1
NAMESPACE_LABEL_FORWARDING = 2
NAMESPACE_CALM = 10h
NAMESPACE_LOCAL = 20h

SPECPARM_COUNTER = 1
SPECPARM_LIMIT = 2

FOLIAGE_WITH_TOKEN = 1

NAME_CASESENSITIVE = 0
NAME_CASEINSENSITIVE = 1
NAME_NUMERIC = 2
NAME_ABSTRACT = 3

SYMCLASS_EXPRESSION = 0
SYMCLASS_INSTRUCTION = 1
SYMCLASS_STRUCTURE = 2
SYMCLASS_PARAMETER = 3
SYMCLASS_CALM_LOCATION = 10h

SYM_CONSTANT = 1
SYM_VARIABLE = 2
SYM_PREDICTED = 4
SYM_PREDICTED_DEFINED = 8
SYM_USAGE_PREDICTED = 10h
SYM_PREDICTED_USED = 20h
SYM_LINK = 40h
SYM_LINK_PREDICTED = 80h

SYMX_INSTRUCTION_PREDICTED = 1

VALTYPE_RESERVED = 0
VALTYPE_SYMBOLIC = 1
VALTYPE_NUMERIC = 2
VALTYPE_STRING = 3
VALTYPE_FLOAT = 4
VALTYPE_ELEMENT = 5
VALTYPE_AREA = 6
VALTYPE_CALM = 7
VALTYPE_SYMBOLIC_SEQUENCE = 11h
VALTYPE_NUMERIC_SEQUENCE = 12h
VALTYPE_PLAIN = 20h
VALTYPE_NATIVE_COMMAND = 40h
VALTYPE_NATIVE_COMPARATOR = 41h
VALTYPE_NATIVE_FUNCTION = 42h
VALTYPE_NATIVE_PREPOSITION = 43h
VALTYPE_NATIVE_MATCHER = 44h

VAL_INTERNAL = 1
VAL_IN_USE = 2
VAL_UNCONDITIONAL = 4
VAL_NONRECURSIVE = 8
VAL_SHIFTABLE = 10h
VAL_DETACHED = 20h

RECOGNIZE_CASE_INSENSITIVE = 1
RECOGNIZE_DEFINITION = 2

recognize_symbol:
; in:
;  rbx - SymbolTree_Root (namespace), null for standard recognition regime
;  ecx = name length
;  rsi - name followed by two hashes (as in name token)
;  dl = SYMCLASS_#
;  dh = any combination of RECOGNIZE_# flags
;  [recognition_context.base_namespace] - namespace for standard recognition regime
;  [name_volatile] = non-zero when name is provided in a temporary storage
;  [name_token] = null or pointer to the contents of a preprocessed token
; out:
;  rbx - SymbolTree_Leaf
;  rdx - SymbolTree_Foliage
;  rdi - SymbolTree_Root
;  [name_volatile] zeroed when name has been moved to persistent storage
; note:
;  when RECOGNIZE_DEFINITION option is not selected and no defined symbol of requested class is found,
;  the provided result is as if RECOGNIZE_DEFINITION option was specified and expression class requested
	mov	[symbol_class],dl
	test	dh,RECOGNIZE_DEFINITION
	setnz	[symbol_expected]
	or	[symbol_required],1
	test	dh,RECOGNIZE_CASE_INSENSITIVE
	mov	al,NAME_CASEINSENSITIVE
	mov	edx,[rsi+rcx+4]
	mov	[case_insensitive_hash],edx
	jnz	name_kind_ok
	mov	al,NAME_CASESENSITIVE
	mov	edx,[rsi+rcx]
	mov	[case_sensitive_hash],edx
    name_kind_ok:
	mov	[name_kind],al
	test	rbx,rbx
	jz	standard_recognition
	call	scan_namespace
	jnc	symbol_recognized
	mov	[kept_symbol],rbx
	mov	[kept_symbol_flags],al
	mov	rdi,[symbol_root]
	cmp	[name_kind],NAME_CASEINSENSITIVE
	je	no_defined_symbol
	mov	[current_symbol],rbx
	mov	rbx,[rbx+SymbolTree_Leaf.fallback_neighbour]
	test	rbx,rbx
	jnz	check_namespace_fallback
	mov	[name_kind],NAME_CASEINSENSITIVE
	mov	edx,[case_insensitive_hash]
	mov	rbx,rdi
	call	scan_namespace
	mov	rax,[current_symbol]
	mov	[rax+SymbolTree_Leaf.fallback_neighbour],rbx
	jc	no_defined_symbol
    symbol_recognized:
	mov	rdi,[symbol_root]
	retn
    standard_recognition:
	mov	rbx,[recognition_context.base_namespace]
	call	scan_namespace
	jnc	symbol_recognized
	mov	[kept_symbol],rbx
	mov	[kept_symbol_flags],al
	mov	rdi,[symbol_root]
    find_in_wider_scope:
	mov	edx,[case_insensitive_hash]
	mov	[current_symbol],rbx
	cmp	[name_kind],NAME_CASEINSENSITIVE
	je	find_in_namespace_chain
	mov	rbx,[rbx+SymbolTree_Leaf.fallback_neighbour]
	test	rbx,rbx
	jnz	check_fallback_neighbour
	mov	[name_kind],NAME_CASEINSENSITIVE
	mov	rbx,[symbol_root]
	call	scan_namespace
	mov	rax,[current_symbol]
	mov	[rax+SymbolTree_Leaf.fallback_neighbour],rbx
	jnc	symbol_recognized
    no_neighbour_found:
	mov	rbx,[current_symbol]
	mov	[name_kind],NAME_CASESENSITIVE
	mov	edx,[case_sensitive_hash]
    find_in_namespace_chain:
	mov	rbx,[rbx+SymbolTree_Leaf.fallback_parent]
	test	rbx,rbx
	jnz	check_fallback_parent
	mov	rdi,[symbol_root]
	mov	rbx,[rdi+SymbolTree_Root.parent_branch]
	test	rbx,rbx
	jz	no_defined_symbol
	mov	rbx,[rbx+SymbolTree_Foliage.root]
	call	scan_namespace
	mov	rax,[current_symbol]
	mov	[rax+SymbolTree_Leaf.fallback_parent],rbx
	jc	find_in_wider_scope
	mov	rdi,[symbol_root]
	retn
    check_fallback_neighbour:
	call	get_available_value
	jc	no_neighbour_found
      fallback_neighbour_ok:
	mov	rdx,[rbx+SymbolTree_Leaf.branch]
	mov	rdi,[rdx+SymbolTree_Foliage.root]
	retn
    check_fallback_parent:
	call	get_available_value
	mov	rdx,[rbx+SymbolTree_Leaf.branch]
	mov	rdi,[rdx+SymbolTree_Foliage.root]
	mov	[symbol_root],rdi
	jc	find_in_wider_scope
	retn
    check_namespace_fallback:
	call	get_available_value
	jnc	fallback_neighbour_ok
    no_defined_symbol:
	cmp	[symbol_class],SYMCLASS_EXPRESSION
	je	return_kept_symbol
	mov	[symbol_class],SYMCLASS_EXPRESSION
	or	[symbol_expected],1
	mov	rbx,[kept_symbol]
	mov	rbx,[rbx+SymbolTree_Leaf.branch]
	mov	rdi,[rbx+SymbolTree_Foliage.root]
	jmp	scan_symbol_branch
    return_kept_symbol:
	mov	rbx,[kept_symbol]
	mov	rdx,[rbx+SymbolTree_Leaf.branch]
	mov	rdi,[rdx+SymbolTree_Foliage.root]
	mov	al,[kept_symbol_flags]
	mov	[rbx+SymbolTree_Leaf.flags],al
	retn

scan_namespace:
; in:
;  rbx - SymbolTree_Root
;  edx = hash
;  ecx = name length
;  rsi - name
;  [name_kind] = NAME_#
;  [name_volatile] = non-zero when name is provided in a temporary storage
;  [name_token] = null or pointer to the contents of a preprocessed token
;  [symbol_class] = SYMCLASS_#
;  [symbol_required] = non-zero when symbol needs to be added if not found
;  [symbol_expected] = non-zero when symbol needs not be checked for its value availability
; out:
;  rbx - SymbolTree_Leaf, null when nothing found
;  rdx - SymbolTree_Foliage, null when no such branch exists
;  [symbol_root] - SymbolTree_Root
;  [symbol_branch] - SymbolTree_Foliage
;  [name_volatile] zeroed when name has been moved to persistent storage
;  when [symbol_expected] = 0:
;   cf set when symbol not found or has no defined value
;   al = copy of symbol prediction flags before they were affected by this function
;  when [symbol_expected] = 1:
;   cf set when symbol not found
; preserves: rcx, [rsi]
	mov	[symbol_root],rbx
	mov	r8d,edx
	test	[rbx+SymbolTree_Root.attributes],SYMTREE_LOCAL
	jnz	scan_local_namespace
	add	rbx,sizeof.SymbolTree_Root
	; Unroll the dependent loads. On a miss EDI gives the number
	; of levels remaining and RBX + RAX*8 is the empty slot.
    repeat TREE_HEIGHT
	mov	eax,edx
	and	eax,(1 shl TREE_NODE_BITS)-1
	shr	edx,TREE_NODE_BITS
	mov	r10,[rbx+rax*8]
	mov	edi,TREE_HEIGHT-%+1
	test	r10,r10
	jz	unregistered_hash
	mov	rbx,r10
    end repeat
    examine_slot:
	; RBX is either a foliage list or a marked pointer to a node that
	; consumes the next hash bits. R9 counts rejected list entries.
	xor	r9d,r9d
	test	bl,TREE_DEEPER_NODE
	jnz	scan_deeper_node
    scan_foliage_branches:
	; Reject different full hashes before fetching name bytes. Equal
	; hashes still require a key comparison, including both abstract IDs.
	cmp	[rbx+SymbolTree_Foliage.name_hash],r8d
	jne	next_foliage_branch
	movzx	eax,[name_kind]
	cmp	[rbx+SymbolTree_Foliage.name_kind],al
	jne	next_foliage_branch
	cmp	[rbx+SymbolTree_Foliage.name_length],rcx
	jne	next_foliage_branch
	mov	rdi,[rbx+SymbolTree_Foliage.name_data]
	cmp	rsi,rdi
	je	scan_symbol_branch
	cmp	al,NAME_ABSTRACT
	je	next_foliage_branch
	jrcxz	scan_symbol_branch
    if defined FASMG_ZEN4
	include 'symbols_zen4.inc'
    else
	repe	cmpsb
	jne	names_not_identical
	mov	rsi,rdi
	mov	rcx,[rbx+SymbolTree_Foliage.name_length]
	sub	rsi,rcx
    end if
	and	[name_volatile],0
	mov	rdx,[name_token]
	test	rdx,rdx
	jz	scan_symbol_branch
	test	[rbx+SymbolTree_Foliage.flags],FOLIAGE_WITH_TOKEN
	jz	use_token_for_foliage
	sub	rsi,4
	mov	rax,[rdx]
	mov	[rdx],rsi
	mov	[rax+4+rcx+8],rsi
	add	rsi,4
	jmp	scan_symbol_branch
    use_token_for_foliage:
	mov	rsi,[rdx]
	add	rsi,4
	mov	[rbx+SymbolTree_Foliage.name_data],rsi
	or	[rbx+SymbolTree_Foliage.flags],FOLIAGE_WITH_TOKEN
	jmp	scan_symbol_branch
    hash_collision:
	add	rsi,rcx
	mov	rcx,[rbx+SymbolTree_Foliage.name_length]
	sub	rsi,rcx
    next_foliage_branch:
	inc	r9d
	mov	rax,[rbx+SymbolTree_Foliage.next]
	test	rax,rax
	jz	unregistered_name
	mov	rbx,rax
	jmp	scan_foliage_branches
    names_not_identical:
	cmp	al,NAME_CASEINSENSITIVE
	jne	hash_collision
	dec	rsi
	dec	rdi
	inc	rcx
    case_insensitive_compare:
	lodsb
	mov	dl,[rbp+rax]
	mov	al,[rdi]
	inc	rdi
	dec	rcx
	cmp	dl,[rbp+rax]
	jne	hash_collision
	test	rcx,rcx
	jnz	case_insensitive_compare
	mov	rcx,[rbx+SymbolTree_Foliage.name_length]
	sub	rsi,rcx
    scan_symbol_branch:
    ; in:
    ;  rbx - SymbolTree_Foliage
    ;  [symbol_class] = SYMCLASS_#
    ;  [symbol_required] = non-zero when symbol needs to be added if not found
    ;  [symbol_expected] = non-zero when symbol needs not be checked for its value availability
    ; out:
    ;  rbx - SymbolTree_Leaf, null when nothing found
    ;  rdx - SymbolTree_Foliage
    ;  [symbol_branch] - SymbolTree_Foliage
    ;  when [symbol_expected] = 0:
    ;	cf set when symbol not found or has no defined value
    ;	al = copy of symbol prediction flags before they were affected by this function
    ;  when [symbol_expected] = 1:
    ;	cf set when symbol not found
    ; preserves: rcx, rsi, rdi
	mov	[symbol_branch],rbx
	add	rbx,sizeof.SymbolTree_Foliage
	mov	dl,[symbol_class]
    scan_leaves:
	mov	al,[rbx+SymbolTree_Leaf.class]
	cmp	al,dl
	je	leaf_found
	mov	rax,[rbx+SymbolTree_Leaf.next]
	test	rax,rax
	jz	leaves_scanned
	mov	rbx,rax
	jmp	scan_leaves
    leaf_found:
	cmp	[symbol_expected],0
	jne	symbol_found
	call	get_available_value
	jnc	symbol_found
    no_defined_symbol_found:
	mov	rdx,[symbol_branch]
	stc
	retn
    symbol_found:
	mov	rdx,[symbol_branch]
	clc
	retn
    leaves_scanned:
	mov	al,[symbol_required]
	or	al,[symbol_expected]
	jnz	attach_symbol_leaf
	xor	ebx,ebx
	jmp	no_defined_symbol_found
    scan_deeper_node:
	dec	rbx
	assert	TREE_DEEPER_NODE = 1
	mov	eax,edx
	and	eax,(1 shl TREE_NODE_BITS)-1
	shr	edx,TREE_NODE_BITS
	mov	r10,[rbx+rax*8]
	mov	edi,1
	test	r10,r10
	jz	unregistered_hash
	mov	rbx,r10
	jmp	examine_slot
    unregistered_name:
	cmp	[symbol_required],0
	je	name_not_found
	cmp	r9d,TREE_CROWDED_SLOT
	jae	split_crowded_slot
    extend_foliage_list:
	push	r8 rcx
	lea	rbx,[rbx+SymbolTree_Foliage.next]
	jmp	attach_foliage_branch
    name_not_found:
	xor	ebx,ebx
	xor	edx,edx
	stc
	retn
    unregistered_hash:
	cmp	[symbol_required],0
	je	name_not_found
	push	r8 rcx
    expand_tree:
	; Set the bit only when installing a new slot. Hash collisions
	; extend a foliage list and go directly to attach_foliage_branch.
	bts	[rbx+SymbolTree_Node.occupied],rax
	lea	rbx,[rbx+rax*8]
	dec	edi
	jz	attach_foliage_branch
	mov	ecx,sizeof.SymbolTree_Node
	call	create_tree_element
	mov	[rbx],rax
	mov	rbx,rax
	mov	eax,edx
	and	eax,(1 shl TREE_NODE_BITS)-1
	shr	edx,TREE_NODE_BITS
	jmp	expand_tree
    attach_foliage_branch:
	mov	ecx,sizeof.SymbolTree_Foliage + sizeof.SymbolTree_Leaf
	call	create_tree_element
	mov	[rbx],rax
	mov	[symbol_branch],rax
	mov	rbx,rax
	pop	rcx r8
	mov	[rbx+SymbolTree_Foliage.name_hash],r8d
	mov	rax,[symbol_root]
	mov	[rbx+SymbolTree_Foliage.root],rax
	mov	al,[name_kind]
	mov	[rbx+SymbolTree_Foliage.name_kind],al
	mov	[rbx+SymbolTree_Foliage.name_length],rcx
	cmp	al,NAME_ABSTRACT
	je	symbol_name_stored
	mov	rdx,[name_token]
	test	rdx,rdx
	jnz	symbol_name_from_token
	cmp	[name_volatile],0
	je	symbol_name_stored
	call	store_string
	and	[name_volatile],0
	jmp	symbol_name_stored
    symbol_name_from_token:
	or	[rbx+SymbolTree_Foliage.flags],FOLIAGE_WITH_TOKEN
	mov	rsi,[rdx]
	add	rsi,4
    symbol_name_stored:
	mov	[rbx+SymbolTree_Foliage.name_data],rsi
	lea	rbx,[rbx+sizeof.SymbolTree_Foliage]
	jmp	fill_new_symbol_leaf
    split_crowded_slot:
	; Distribute the list over a new node and repeat the search. Names
	; with equal hashes cannot be separated and stay in one list.
	push	rcx rsi rbx
	mov	rbx,[symbol_root]
	mov	esi,TREE_HEIGHT
	test	[rbx+SymbolTree_Root.attributes],SYMTREE_LOCAL
	jz	regular_height_known
	mov	esi,1
      regular_height_known:
	add	rbx,sizeof.SymbolTree_Root
	mov	edx,r8d
	xor	ecx,ecx
      find_crowded_slot:
	; ECX = number of hash bits used, ESI = regular levels remaining
	mov	eax,edx
	and	eax,(1 shl TREE_NODE_BITS)-1
	shr	edx,TREE_NODE_BITS
	add	ecx,TREE_NODE_BITS
	lea	rdi,[rbx+rax*8]
	mov	rbx,[rdi]
	dec	esi
	jg	find_crowded_slot
	test	bl,TREE_DEEPER_NODE
	jz	crowded_slot_found
	dec	rbx
	jmp	find_crowded_slot
      crowded_slot_found:
	cmp	ecx,TREE_MAXIMUM_HEIGHT*TREE_NODE_BITS
	jae	slot_not_divisible
	push	r8 rcx
	mov	ecx,sizeof.SymbolTree_Node
	call	create_tree_element
	pop	rcx r8
	lea	rdx,[rax+TREE_DEEPER_NODE]
	mov	[rdi],rdx
      distribute_foliage:
	mov	edx,[rbx+SymbolTree_Foliage.name_hash]
	shr	edx,cl
	and	edx,(1 shl TREE_NODE_BITS)-1
	bts	[rax+SymbolTree_Node.occupied],rdx
	mov	rsi,[rax+rdx*8]
	mov	[rax+rdx*8],rbx
	mov	rdi,[rbx+SymbolTree_Foliage.next]
	mov	[rbx+SymbolTree_Foliage.next],rsi
	mov	rbx,rdi
	test	rbx,rbx
	jnz	distribute_foliage
	pop	rbx rsi rcx
	mov	rbx,[symbol_root]
	mov	edx,r8d
	jmp	scan_namespace
      slot_not_divisible:
	pop	rbx rsi rcx
	jmp	extend_foliage_list
    attach_symbol_leaf:
	push	rcx
	mov	ecx,sizeof.SymbolTree_Leaf
	call	create_tree_element
	mov	[rbx+SymbolTree_Leaf.next],rax
	mov	rbx,rax
	pop	rcx
    fill_new_symbol_leaf:
	mov	al,[symbol_class]
	mov	[rbx+SymbolTree_Leaf.class],al
	mov	rdx,[symbol_branch]
	cmp	al,SYMCLASS_PARAMETER
	jne	namespace_flags_updated
	cmp	[name_kind],NAME_CASEINSENSITIVE
	jne	namespace_flags_updated
	mov	rax,[rdx+SymbolTree_Foliage.root]
	or	[rax+SymbolTree_Root.attributes],SYMTREE_WITH_CASEINSENSITIVE_PARAMETERS
    namespace_flags_updated:
	mov	[rbx+SymbolTree_Leaf.branch],rdx
	cmp	[symbol_expected],0
	jne	symbol_found
	xor	al,al
	or	[rbx+SymbolTree_Leaf.flags],SYM_PREDICTED
	jmp	no_defined_symbol_found
    scan_local_namespace:
	add	rbx,sizeof.SymbolTree_Root
	mov	eax,edx
	and	eax,(1 shl TREE_NODE_BITS)-1
	shr	edx,TREE_NODE_BITS
	mov	r10,[rbx+rax*8]
	mov	edi,1
	test	r10,r10
	jz	unregistered_hash
	mov	rbx,r10
	jmp	examine_slot

get_abstract_symbol:
; in:
;  rax:rcx = symbol identifier
;  rbx - SymbolTree_Root, null for local scope
;  dl = SYMCLASS_#
; out:
;  rbx - SymbolTree_Leaf
;  rdx - SymbolTree_Foliage
;  rdi - SymbolTree_Root
	mov	[symbol_class],dl
	test	rbx,rbx
	jnz	scope_selected
	mov	rbx,[current_context.base_namespace]
    scope_selected:
	mov	rsi,rax
	mov	edx,FNV_OFFSET
	; A local anchor can be keyed by two addresses. Hash every byte
	; and keep both complete keys for comparison after hash collisions.
    repeat 2
	if % = 2
		mov	rax,rcx
	end if
	repeat 8
		movzx	r10d,al
		xor	edx,r10d
		imul	edx,FNV_PRIME
		if % < 8
			shr	rax,8
		end if
	end repeat
    end repeat
	mov	[name_kind],NAME_ABSTRACT
	or	[symbol_required],1
	or	[symbol_expected],1
	call	scan_namespace
	mov	rdi,[symbol_root]
	retn

create_tree_element:
; in: ecx = length of element
; out: rax - pointer to allocated and zeroed memory
; preserves: rbx, rcx, rdx, rsi, rdi
	sub	[tree_reserve_length],ecx
	jc	expand_tree_reserve
	mov	rax,[tree_reserve]
	add	[tree_reserve],rcx
	retn
    expand_tree_reserve:
	push	rcx rdx rdi
	mov	ecx,10000h
	call	malloc_fixed
	mov	rdx,[tree_blocks]
	mov	[tree_blocks],rax
	mov	[rax],rdx
	lea	rdi,[rax+8]
	sub	rcx,8
	mov	[tree_reserve],rdi
	mov	[tree_reserve_length],ecx
	mov	rdx,rax
	xor	eax,eax
	shr	ecx,2
	rep	stosd
	mov	rax,rdx
	pop	rdi rdx rcx
	jmp	create_tree_element

store_string:
; in: rsi - string, ecx = length
; out: rsi - stored string
; preserves: rbx, rcx, rdi
	mov	r10d,[storage_free_space_length]
	cmp	rcx,r10
	ja	expand_storage
    storage_ready:
	push	rcx rdi
	mov	rdi,[storage_free_space]
	add	[storage_free_space],rcx
	sub	[storage_free_space_length],ecx
    move_to_storage:
	mov	rax,rdi
	shr	ecx,1
	jnc	movsb_ok
	movsb
    movsb_ok:
	shr	ecx,1
	jnc	movsw_ok
	movsw
    movsw_ok:
	rep	movsd
	mov	rsi,rax
	pop	rdi rcx
	retn
    expand_storage:
	cmp	ecx,100h
	jae	store_long_string
	push	rcx
	mov	ecx,10000h
	call	malloc_fixed
	mov	rdx,[storage_blocks]
	mov	[storage_blocks],rax
	mov	[rax],rdx
	add	rax,8
	sub	rcx,8
	mov	[storage_free_space],rax
	mov	[storage_free_space_length],ecx
	pop	rcx
	jmp	storage_ready
    store_long_string:
	push	rcx
	add	rcx,8
	call	malloc_fixed
	mov	rdx,[storage_blocks]
	test	rdx,rdx
	jz	long_first_string
	mov	rcx,[rdx]
	mov	[rdx],rax
	mov	[rax],rcx
    long_string_storage_ready:
	add	rax,8
	mov	ecx,[rsp]
	push	rdi
	mov	rdi,rax
	jmp	move_to_storage
    long_first_string:
	mov	[storage_blocks],rax
	mov	[rax],rdx
	jmp	long_string_storage_ready

get_symbol_namespace:
; in:
;  rdx - SymbolTree_Foliage
; out:
;  rbx - SymbolTree_Root of child namespace
; preserves: rdx, rsi, rdi
	mov	rbx,[rdx+SymbolTree_Foliage.child_namespace]
	test	rbx,rbx
	jnz	symbol_namespace_ok
	mov	ecx,sizeof.SymbolTree_Root + sizeof.SymbolTree_Node
	call	create_tree_element
	mov	[rax+SymbolTree_Root.parent_branch],rdx
	mov	[rdx+SymbolTree_Foliage.child_namespace],rax
	mov	rbx,rax
    symbol_namespace_ok:
	retn
get_local_namespace:
; same as get_symbol_namespace
	mov	rbx,[rdx+SymbolTree_Foliage.child_namespace]
	test	rbx,rbx
	jnz	symbol_namespace_ok
	mov	ecx,sizeof.SymbolTree_Root + sizeof.SymbolTree_Node
	call	create_tree_element
	or	[rax+SymbolTree_Root.attributes],SYMTREE_LOCAL
	or	[rax+SymbolTree_Root.flags],NAMESPACE_LOCAL
	mov	[rdx+SymbolTree_Foliage.child_namespace],rax
	mov	rbx,rax
	retn

get_local_anchor:
; in:
;  rax = instruction identifier
;  rcx = context identifier
; out:
;  rdx - SymbolTree_Foliage where a local namespace can be anchored
	xor	ebx,ebx
	mov	dl,SYMCLASS_PARAMETER
	call	get_abstract_symbol
	mov	rax,[rbx+SymbolTree_Leaf.definition]
	test	rax,rax
	jz	create_anchor_counter
	mov	ecx,[current_pass]
	cmp	ecx,[rax+ValueDefinition.pass]
	je	increment_anchor_counter
	mov	[rax+ValueDefinition.pass],ecx
	and	[rax+ValueDefinition.value],0
	jmp	increment_anchor_counter
    create_anchor_counter:
	mov	ecx,sizeof.ValueDefinition
	call	create_tree_element
	mov	[rbx+SymbolTree_Leaf.definition],rax
	inc	[rax+ValueDefinition.reference_count]
	mov	[rax+ValueDefinition.type],VALTYPE_PLAIN
	mov	ecx,[current_pass]
	mov	[rax+ValueDefinition.pass],ecx
    increment_anchor_counter:
	mov	rcx,[rax+ValueDefinition.value]
	inc	[rax+ValueDefinition.value]
	jrcxz	local_anchor_ready
	mov	rax,rbx
	xor	ebx,ebx
	mov	dl,SYMCLASS_PARAMETER
	call	get_abstract_symbol
    local_anchor_ready:
	retn

get_available_value:
; in:
;  rbx - SymbolTree_Leaf
; out:
;  cf set if symbol is not considered defined
;  rdx - ValueDefinition
;  al = copy of symbol prediction flags before they were affected by this function
; preserves: rbx, rcx, rsi, rdi
	mov	rdx,[rbx+SymbolTree_Leaf.definition]
	test	[rbx+SymbolTree_Leaf.flags],SYM_VARIABLE
	jnz	get_variable_value
	test	rdx,rdx
	jz	symbol_predicted_undefined
	mov	al,[rdx+ValueDefinition.flags]
	test	al,VAL_INTERNAL
	jnz	symbol_defined
	not	al
	test	al,VAL_IN_USE + VAL_NONRECURSIVE
	jz	symbol_undefined
	mov	eax,[current_pass]
	mov	r10d,[rdx+ValueDefinition.pass]
	sub	rax,r10
	jz	symbol_defined
	cmp	eax,1
	ja	symbol_predicted_undefined
    symbol_predicted_defined:
	mov	al,[rbx+SymbolTree_Leaf.flags]
	or	[rbx+SymbolTree_Leaf.flags],SYM_PREDICTED + SYM_PREDICTED_DEFINED
       ; clc
	retn
    symbol_defined:
	mov	al,[rbx+SymbolTree_Leaf.flags]
	clc
	retn
    symbol_predicted_undefined:
	mov	al,[rbx+SymbolTree_Leaf.flags]
	or	al,SYM_PREDICTED
	and	al,not SYM_PREDICTED_DEFINED
	mov	r11b,[rbx+SymbolTree_Leaf.flags]
	mov	[rbx+SymbolTree_Leaf.flags],al
	mov	al,r11b
	stc
	retn
    get_variable_value:
	test	rdx,rdx
	jz	symbol_undefined
    inspect_definition:
	test	[rdx+ValueDefinition.flags],VAL_INTERNAL
	jnz	symbol_defined
	test	[rdx+ValueDefinition.flags],VAL_IN_USE
	jnz	try_previous_definition
	mov	eax,[current_pass]
	cmp	eax,[rdx+ValueDefinition.pass]
	je	symbol_defined
	cmp	rdx,[rbx+SymbolTree_Leaf.definition]
	je	retire_outdated_definition
      try_previous_definition:
	mov	rdx,[rdx+ValueDefinition.previous]
	test	rdx,rdx
	jnz	inspect_definition
    symbol_undefined:
	mov	al,[rbx+SymbolTree_Leaf.flags]
	stc
	retn
    retire_outdated_definition:
	mov	rax,rdx
	dec	[rdx+ValueDefinition.reference_count]
	mov	r11,[rbx+SymbolTree_Leaf.retired_definition]
	mov	[rbx+SymbolTree_Leaf.retired_definition],rdx
	mov	rdx,r11
	mov	r11,[rax+ValueDefinition.previous]
	mov	[rax+ValueDefinition.previous],rdx
	mov	rdx,r11
	mov	[rbx+SymbolTree_Leaf.definition],rdx
	jmp	get_variable_value

mark_symbol_as_used:
; in:
;  rbx - SymbolTree_Leaf
;  rdx - ValueDefinition, null when value is unavailable but used nonetheless
; preserves: rbx, rcx, rdx, rsi, rdi
; note:
;  normally setting SymbolTree_Leaf.last_use_pass is enough, but this function
;  improves prediction quality of USED operator;
	mov	eax,[current_pass]
	mov	[rbx+SymbolTree_Leaf.last_use_pass],eax
	test	rdx,rdx
	jz	mark_used_fallbacks
	retn
    mark_used_fallbacks:
	push	rbx rdx
      mark_fallback_neighbour:
	mov	rdx,[rbx+SymbolTree_Leaf.fallback_neighbour]
	test	rdx,rdx
	jz	mark_fallback_parent
	mov	[rdx+SymbolTree_Leaf.last_use_pass],eax
      mark_fallback_parent:
	mov	rbx,[rbx+SymbolTree_Leaf.fallback_parent]
	test	rbx,rbx
	jz	used_fallbacks_marked
	mov	[rbx+SymbolTree_Leaf.last_use_pass],eax
	jmp	mark_fallback_neighbour
      used_fallbacks_marked:
	pop	rdx rbx
	retn

use_available_value:
; same as get_available_value, but also includes operation of mark_symbol_as_used
	mov	eax,[current_pass]
	mov	[rbx+SymbolTree_Leaf.last_use_pass],eax
	call	get_available_value
	jc	use_unavailable_value
	retn
    use_unavailable_value:
	call	mark_used_fallbacks
	stc
	retn

create_constant_value_definition:
; in:
;  rbx - SymbolTree_Leaf
; out:
;  rdx - ValueDefinition possibly containing value to update, null if definition forbidden
; preserves: rbx, rsi, rdi
	test	[rbx+SymbolTree_Leaf.flags],SYM_VARIABLE
	jnz	symbol_already_defined
	or	[rbx+SymbolTree_Leaf.flags],SYM_CONSTANT
	mov	rax,[rbx+SymbolTree_Leaf.definition]
	test	rax,rax
	jz	add_value_definition
	test	[rax+ValueDefinition.flags],VAL_INTERNAL
	jnz	symbol_already_defined
	mov	ecx,[rax+ValueDefinition.pass]
	cmp	ecx,[current_pass]
	jne	reset_value
    symbol_already_defined:
	lea	rdx,[_conflicting_definition]
	call	register_error
	xor	edx,edx
	retn
update_value_definition:
; in:
;  rbx - SymbolTree_Leaf
; out:
;  rdx - ValueDefinition possibly containing value to update, null if definition forbidden
; preserves: rbx, rsi, rdi
	mov	rax,[rbx+SymbolTree_Leaf.definition]
	test	rax,rax
	jz	add_value_definition
	test	[rax+ValueDefinition.flags],VAL_INTERNAL
	jnz	value_redefinition
	mov	ecx,[rax+ValueDefinition.pass]
	cmp	ecx,[current_pass]
	jne	reset_value
	test	[rbx+SymbolTree_Leaf.flags],SYM_CONSTANT or SYM_LINK
	jnz	constant_redefined
	mov	rdx,rax
	or	[rbx+SymbolTree_Leaf.flags],SYM_VARIABLE
	test	[rbx+SymbolTree_Leaf.flags],SYM_PREDICTED
	jz	dynamic_value_definition_ready
	and	[rbx+SymbolTree_Leaf.flags],not SYM_PREDICTED
	test	[rbx+SymbolTree_Leaf.flags],SYM_PREDICTED_DEFINED
	jz	dynamic_value_definition_ready
	or	[next_pass_needed],1
    dynamic_value_definition_ready:
	cmp	[rdx+ValueDefinition.reference_count],1
	ja	dynamic_value_in_use
	retn
    dynamic_value_in_use:
	mov	rax,[rdx+ValueDefinition.previous]
	mov	[rbx+SymbolTree_Leaf.definition],rax
	dec	[rdx+ValueDefinition.reference_count]
	mov	rax,[rbx+SymbolTree_Leaf.retired_definition]
	mov	[rbx+SymbolTree_Leaf.retired_definition],rdx
	mov	[rdx+ValueDefinition.previous],rax
create_value_definition:
; in:
;  rbx - SymbolTree_Leaf
; out:
;  rdx - ValueDefinition possibly containing value to update, null if definition forbidden
; preserves: rbx, rsi, rdi
	mov	rax,[rbx+SymbolTree_Leaf.definition]
	test	rax,rax
	jz	add_value_definition
	test	[rax+ValueDefinition.flags],VAL_INTERNAL
	jnz	value_redefinition
	mov	ecx,[rax+ValueDefinition.pass]
	cmp	ecx,[current_pass]
	je	value_redefinition
    reset_value:
	test	[rbx+SymbolTree_Leaf.flags],SYM_LINK
	jnz	reset_link_value
	mov	rdx,[rbx+SymbolTree_Leaf.retired_definition]
      retire_previous_values:
	dec	[rax+ValueDefinition.reference_count]
	mov	r11,[rax+ValueDefinition.previous]
	mov	[rax+ValueDefinition.previous],rdx
	mov	rdx,r11
	xchg	rax,rdx
	test	rax,rax
	jz	previous_values_retired
	test	[rax+ValueDefinition.flags],VAL_INTERNAL
	jz	retire_previous_values
    previous_values_retired:
	mov	[rbx+SymbolTree_Leaf.definition],rdx
	mov	r11,[rdx+ValueDefinition.previous]
	mov	[rdx+ValueDefinition.previous],rax
	mov	rax,r11
	mov	[rbx+SymbolTree_Leaf.retired_definition],rax
	inc	[rdx+ValueDefinition.reference_count]
	cmp	[rdx+ValueDefinition.reference_count],1
	jne	add_value_definition
	test	[rbx+SymbolTree_Leaf.flags],SYM_VARIABLE
	jnz	reset_value_type
	retn
    reset_link_value:
	and	[rbx+SymbolTree_Leaf.flags],not (SYM_LINK or SYM_LINK_PREDICTED)
	mov	eax,[rbx+SymbolTree_Leaf.last_use_pass]
	cmp	eax,[current_pass]
	jne	reset_current_link_value
	or	[next_pass_needed],1
      reset_current_link_value:
	xor	r11d,r11d
	mov	rax,[rbx+SymbolTree_Leaf.definition]
	mov	[rbx+SymbolTree_Leaf.definition],r11
	dec	[rax+ValueDefinition.reference_count]
	jnz	reset_previous_link_value
	test	[rax+ValueDefinition.flags],VAL_DETACHED
	jz	reset_previous_link_value
	mov	rcx,rax
	mov	rax,[retired_definition]
	mov	[retired_definition],rcx
	mov	[rcx+ValueDefinition.previous],rax
      reset_previous_link_value:
	xor	r11d,r11d
	mov	rax,[rbx+SymbolTree_Leaf.retired_definition]
	mov	[rbx+SymbolTree_Leaf.retired_definition],r11
	test	rax,rax
	jz	add_value_definition
	dec	[rax+ValueDefinition.reference_count]
	jnz	add_value_definition
	test	[rax+ValueDefinition.flags],VAL_DETACHED
	jz	add_value_definition
	mov	rcx,rax
	mov	rax,[retired_definition]
	mov	[retired_definition],rcx
	mov	[rcx+ValueDefinition.previous],rax
	jmp	add_value_definition
    constant_redefined:
	lea	rdx,[_conflicting_definition]
	call	register_error
	xor	edx,edx
	retn
    value_redefinition:
	cmp	[rax+ValueDefinition.type],VALTYPE_ELEMENT
	je	constant_redefined
	test	[rbx+SymbolTree_Leaf.flags],SYM_CONSTANT or SYM_LINK
	jnz	constant_redefined
	test	[rbx+SymbolTree_Leaf.flags],SYM_VARIABLE
	jnz	add_value_definition
	or	[rbx+SymbolTree_Leaf.flags],SYM_VARIABLE
	test	[rbx+SymbolTree_Leaf.flags],SYM_PREDICTED
	jz	add_value_definition
	and	[rbx+SymbolTree_Leaf.flags],not SYM_PREDICTED
	test	[rbx+SymbolTree_Leaf.flags],SYM_PREDICTED_DEFINED
	jz	add_value_definition
	or	[next_pass_needed],1
    add_value_definition:
	lea	rcx,[rbx+SymbolTree_Leaf.retired_definition]
    retrieve_retired_value:
	mov	rax,[rcx]
	test	rax,rax
	jz	new_value_definition
	cmp	[rax+ValueDefinition.reference_count],0
	jne	retired_value_immutable
	inc	[rax+ValueDefinition.reference_count]
	mov	rdx,[rax+ValueDefinition.previous]
	mov	[rcx],rdx
	mov	[rax+ValueDefinition.type],VALTYPE_RESERVED
	jmp	adopt_value_definition
    retired_value_immutable:
	lea	rcx,[rax+ValueDefinition.previous]
	jmp	retrieve_retired_value
    new_value_definition:
	mov	ecx,sizeof.ValueDefinition
	call	create_tree_element
	mov	rcx,[value_definition_chain]
	mov	[value_definition_chain],rax
	mov	[rax+ValueDefinition.interlink],rcx
	assert	VALTYPE_RESERVED = 0
	inc	[rax+ValueDefinition.reference_count]
    adopt_value_definition:
	mov	rdx,rax
	mov	rax,[rbx+SymbolTree_Leaf.definition]
	mov	[rbx+SymbolTree_Leaf.definition],rdx
	mov	[rdx+ValueDefinition.previous],rax
	test	[rbx+SymbolTree_Leaf.flags],SYM_VARIABLE
	jnz	reset_value_type
	test	rax,rax
	jz	value_definition_ready
	mov	rcx,[rbx+SymbolTree_Leaf.retired_definition]
	mov	[rbx+SymbolTree_Leaf.retired_definition],rax
	mov	r11,[rax+ValueDefinition.previous]
	mov	[rax+ValueDefinition.previous],rcx
	mov	rcx,r11
	mov	[rdx+ValueDefinition.previous],rcx
       ; test	 ecx,ecx
       ; jnz	 internal_error
	mov	ecx,[rax+ValueDefinition.pass]
	mov	[rdx+ValueDefinition.pass],ecx
	mov	cl,[rax+ValueDefinition.type]
	mov	[rdx+ValueDefinition.type],cl
	mov	ecx,[rax+ValueDefinition.value_length]
	mov	[rdx+ValueDefinition.value_length],ecx
	jrcxz	value_definition_ready
	push	rsi rdi
	mov	rsi,[rax+ValueDefinition.value]
	mov	rdi,[rdx+ValueDefinition.value]
	cmp	ecx,[rdx+ValueDefinition.block_length]
	jbe	duplicate_value
	push	rdx
	cmp	[rdx+ValueDefinition.block_length],0
	je	reallocate_for_duplicate
	push	rcx
	xor	r11d,r11d
	mov	rax,[rdx+ValueDefinition.value]
	mov	[rdx+ValueDefinition.value],r11
	call	mfree
	pop	rcx
    reallocate_for_duplicate:
	mov	rdi,rcx
	call	malloc
	pop	rdx
	mov	[rdx+ValueDefinition.value],rax
	mov	[rdx+ValueDefinition.block_length],ecx
	mov	rcx,rdi
	mov	rdi,rax
    duplicate_value:
	rep	movsb
	pop	rdi rsi
    value_definition_ready:
	retn
    reset_value_type:
	mov	[rdx+ValueDefinition.type],VALTYPE_RESERVED
	retn

remove_value_definition:
; in:
;  rbx - SymbolTree_Leaf
;  rdx - ValueDefinition, null to remove the present value
;  rdi - SymbolTree_Leaf where to move the value, null for plain remove
; out:
;  cf set if there was no value to remove
;  when cf = 0:
;   rdx - ValueDefinition that got removed
; preserves: rbx, rsi, rdi
	test	[rbx+SymbolTree_Leaf.flags],SYM_VARIABLE
	jnz	variable_ready
	test	[rbx+SymbolTree_Leaf.flags],SYM_CONSTANT or SYM_LINK
	jnz	cannot_apply_to_constant
	or	[rbx+SymbolTree_Leaf.flags],SYM_VARIABLE
	test	[rbx+SymbolTree_Leaf.flags],SYM_PREDICTED
	jz	variable_ready
	and	[rbx+SymbolTree_Leaf.flags],not SYM_PREDICTED
	test	[rbx+SymbolTree_Leaf.flags],SYM_PREDICTED_DEFINED
	jz	variable_ready
	or	[next_pass_needed],1
    variable_ready:
	lea	rcx,[rbx+SymbolTree_Leaf.definition]
	test	rdx,rdx
	jnz	find_definition_to_remove
	mov	rdx,[rcx]
	test	rdx,rdx
	jz	no_definition_to_remove
	test	[rdx+ValueDefinition.flags],VAL_INTERNAL
	jnz	no_definition_to_remove
	cmp	[rdx+ValueDefinition.type],VALTYPE_RESERVED
	je	no_definition_to_remove
	mov	eax,[rdx+ValueDefinition.pass]
	cmp	eax,[current_pass]
	jne	no_definition_to_remove
    remove_definition:
	mov	rax,[rdx+ValueDefinition.previous]
	test	rdi,rdi
	jnz	move_definition
	mov	[rcx],rax
	mov	rax,[rbx+SymbolTree_Leaf.retired_definition]
	mov	[rdx+ValueDefinition.previous],rax
	dec	[rdx+ValueDefinition.reference_count]
	mov	[rbx+SymbolTree_Leaf.retired_definition],rdx
	clc
	retn
    move_definition:
	cmp	rdi,rdx
	je	definition_moved
	test	[rdi+SymbolTree_Leaf.flags],SYM_VARIABLE
	jnz	append_moved_definition
	test	[rdi+SymbolTree_Leaf.flags],SYM_CONSTANT or SYM_LINK
	jnz	cannot_apply_to_constant
	or	[rdi+SymbolTree_Leaf.flags],SYM_VARIABLE
	test	[rdi+SymbolTree_Leaf.flags],SYM_PREDICTED
	jz	append_moved_definition
	and	[rbx+SymbolTree_Leaf.flags],not SYM_PREDICTED
	test	[rbx+SymbolTree_Leaf.flags],SYM_PREDICTED_DEFINED
	jz	append_moved_definition
	or	[next_pass_needed],1
    append_moved_definition:
	mov	[rcx],rax
	mov	rax,[rdi+SymbolTree_Leaf.definition]
	mov	[rdx+ValueDefinition.previous],rax
	mov	[rdi+SymbolTree_Leaf.definition],rdx
    definition_moved:
	clc
	retn
    find_definition_to_remove:
	mov	rax,[rcx]
	cmp	rax,rdx
	je	remove_definition
	test	rax,rax
	jz	no_definition_to_remove
	lea	rcx,[rax+ValueDefinition.previous]
	jmp	find_definition_to_remove
    cannot_apply_to_constant:
	lea	rdx,[_cannot_apply_to_constant]
	call	register_error
    no_definition_to_remove:
	stc
	retn

copy_bytes:
; in: rsi - source, rdi - destination, rcx = length
; out: rsi, rdi advanced past the copied bytes, rcx = 0
; preserves: rax, rbx, rdx
; note:
;  Most values take a few bytes, where the startup of REP MOVSB dominates.
;  The last unit overlaps the previous one and no access leaves the given
;  range. Source and destination must not overlap.
	cmp	rcx,16
	jae	copy_vectors
	cmp	ecx,8
	jae	copy_two_qwords
	cmp	ecx,4
	jae	copy_two_dwords
	jrcxz	bytes_copied
	movzx	r10d,byte [rsi+rcx-1]
	cmp	ecx,1
	je	copy_last_byte
	movzx	r11d,word [rsi]
	mov	[rdi],r11w
      copy_last_byte:
	mov	[rdi+rcx-1],r10b
	jmp	bytes_copied
    copy_two_dwords:
	mov	r10d,[rsi]
	mov	r11d,[rsi+rcx-4]
	mov	[rdi],r10d
	mov	[rdi+rcx-4],r11d
	jmp	bytes_copied
    copy_two_qwords:
	mov	r10,[rsi]
	mov	r11,[rsi+rcx-8]
	mov	[rdi],r10
	mov	[rdi+rcx-8],r11
      bytes_copied:
	add	rsi,rcx
	add	rdi,rcx
	xor	ecx,ecx
	retn
    copy_vectors:
	cmp	rcx,128
	ja	copy_long_data
	movdqu	xmm1,[rsi+rcx-16]
	lea	r11,[rdi+rcx-16]
      copy_vector:
	movdqu	xmm0,[rsi]
	movdqu	[rdi],xmm0
	add	rsi,16
	add	rdi,16
	sub	ecx,16
	cmp	ecx,16
	ja	copy_vector
	movdqu	[r11],xmm1
	jmp	bytes_copied
    copy_long_data:
	rep	movsb
	retn

assign_value:
; in:
;  rbx - SymbolTree_Leaf
;  rdx - ValueDefinition prepared to receive the new value
;  rsi - value
;  ecx = length of value
;  [value_type] = VALTYPE_#
; preserves: rbx, rdx
; notes:
;  with VALTYPE_PLAIN ecx must be zero and rsi should contain the value directly
;  if rsi is null, requested length is allocated but not filled
	and	[rdx+ValueDefinition.flags],0
	mov	eax,[current_pass]
	mov	r10d,[rdx+ValueDefinition.pass]
	sub	rax,r10
	add	[rdx+ValueDefinition.pass],eax
	test	[rbx+SymbolTree_Leaf.flags],SYM_VARIABLE
	jnz	reuse_value_block
	cmp	eax,[current_pass]
	je	reuse_value_block
	mov	edi,[rbx+SymbolTree_Leaf.last_use_pass]
	cmp	edi,[current_pass]
	jne	reuse_value_block
	cmp	ecx,[rdx+ValueDefinition.value_length]
	je	update_value
	or	[next_pass_needed],1
    reuse_value_block:
	mov	[rdx+ValueDefinition.value_length],ecx
	mov	rdi,[rdx+ValueDefinition.value]
	cmp	ecx,[rdx+ValueDefinition.block_length]
	jbe	write_value
	push	rdx
	push	rcx
	cmp	[rdx+ValueDefinition.block_length],0
	je	new_value
	xor	r11d,r11d
	mov	rax,[rdx+ValueDefinition.value]
	mov	[rdx+ValueDefinition.value],r11
	call	mfree
    new_value:
	pop	rcx
	call	malloc
	pop	rdx
	mov	[rdx+ValueDefinition.value],rax
	mov	[rdx+ValueDefinition.block_length],ecx
	mov	rdi,rax
    write_value:
	mov	al,[value_type]
	mov	[rdx+ValueDefinition.type],al
	cmp	al,VALTYPE_PLAIN
	je	write_plain_value
	test	rsi,rsi
	jz	value_written
	mov	ecx,[rdx+ValueDefinition.value_length]
	call	copy_bytes
    value_written:
	retn
    write_plain_value:
	mov	r11,[rdx+ValueDefinition.value]
	mov	[rdx+ValueDefinition.value],rsi
	mov	rsi,r11
	cmp	[rdx+ValueDefinition.block_length],0
	je	value_written
	and	[rdx+ValueDefinition.block_length],0
	mov	rax,rsi
	call	mfree
	jmp	value_written
    rewrite_value:
	or	[next_pass_needed],1
	jmp	write_value
    update_value:
	mov	rdi,[rdx+ValueDefinition.value]
	cmp	eax,1
	ja	rewrite_value
	mov	al,[value_type]
	cmp	[rdx+ValueDefinition.type],al
	jne	rewrite_value
	jrcxz	value_written
	test	rsi,rsi
	jz	rewrite_value
	cmp	al,VALTYPE_SYMBOLIC
	je	update_symbolic_value
	cmp	al,VALTYPE_PLAIN
	je	update_plain_value
	mov	ecx,[rdx+ValueDefinition.value_length]
	repe	cmpsb
	je	value_updated
	inc	rcx
	dec	rsi
	dec	rdi
	or	[next_pass_needed],1
	rep	movsb
    value_updated:
	retn
    update_symbolic_value:
	mov	ecx,[rdx+ValueDefinition.value_length]
	push	rdx
	call	compare_symbolic_values
	pop	rdx
	jrcxz	value_updated
    value_changed:
	rep	movsb
    changed_value_updated:
	or	[next_pass_needed],1
	retn
    update_plain_value:
	mov	rax,[rdx+ValueDefinition.value]
	mov	[rdx+ValueDefinition.value],rsi
	cmp	rax,rsi
	jne	changed_value_updated
	retn

expand_value:
; in:
;  rdx - ValueDefinition
;  ebx = number of additional zero bytes to append to the value
; preserves: rbx, rdx, rsi
	mov	eax,[rdx+ValueDefinition.value_length]
	mov	rdi,[rdx+ValueDefinition.value]
	add	rdi,rax
	add	eax,ebx
	jc	out_of_memory
	cmp	eax,[rdx+ValueDefinition.block_length]
	jbe	append_zero_bytes
	mov	rcx,rax
	mov	rax,[rdx+ValueDefinition.value]
	push	rdx
	call	grow_stack
	pop	rdx
	mov	[rdx+ValueDefinition.value],rax
	mov	[rdx+ValueDefinition.block_length],ecx
	mov	rdi,rax
	mov	r10d,[rdx+ValueDefinition.value_length]
	add	rdi,r10
    append_zero_bytes:
	add	[rdx+ValueDefinition.value_length],ebx
	xor	al,al
	mov	rcx,rbx
	rep	stosb
	retn

update_value_link:
; in:
;  rbx - SymbolTree_Leaf
;  rdx - ValueDefinition to link
; preserves: rbx, rdx
; note: value must be from the current pass
	mov	rax,[rbx+SymbolTree_Leaf.definition]
	test	rax,rax
	jz	values_detached
	mov	ecx,[rax+ValueDefinition.pass]
	cmp	ecx,[current_pass]
	je	symbol_already_defined
	test	[rbx+SymbolTree_Leaf.flags],SYM_LINK
	jnz	update_established_link
    detach_and_retire_values:
	test	rax,rax
	jz	values_detached
	dec	[rax+ValueDefinition.reference_count]
	or	[rax+ValueDefinition.flags],VAL_DETACHED
	mov	rcx,rax
	mov	rax,[retired_definition]
	mov	[retired_definition],rcx
	mov	r11,[rcx+ValueDefinition.previous]
	mov	[rcx+ValueDefinition.previous],rax
	mov	rax,r11
	jmp	detach_and_retire_values
      values_detached:
	mov	[rbx+SymbolTree_Leaf.definition],rax
	mov	rax,[rbx+SymbolTree_Leaf.retired_definition]
    detach_retired_values:
	test	rax,rax
	jz	retired_values_detached
	or	[rax+ValueDefinition.flags],VAL_DETACHED
	mov	rcx,rax
	mov	rax,[retired_definition]
	mov	[retired_definition],rcx
	mov	r11,[rcx+ValueDefinition.previous]
	mov	[rcx+ValueDefinition.previous],rax
	mov	rax,r11
	jmp	detach_retired_values
      retired_values_detached:
	mov	[rbx+SymbolTree_Leaf.retired_definition],rax
	or	[rbx+SymbolTree_Leaf.flags],SYM_LINK
	jmp	link_new_value
    update_established_link:
	mov	ecx,[current_pass]
	cmp	ecx,[rbx+SymbolTree_Leaf.last_use_pass]
	jne	link_new_value
	or	[rbx+SymbolTree_Leaf.flags],SYM_LINK_PREDICTED
    link_new_value:
       ; cmp	 ecx,[rdx+ValueDefinition.pass]
       ; jne	 internal_error
	mov	rax,rdx
	inc	[rax+ValueDefinition.reference_count]
	mov	r11,[rbx+SymbolTree_Leaf.definition]
	mov	[rbx+SymbolTree_Leaf.definition],rax
	mov	rax,r11
	mov	r11,[rbx+SymbolTree_Leaf.retired_definition]
	mov	[rbx+SymbolTree_Leaf.retired_definition],rax
	mov	rax,r11
	test	rax,rax
	jz	link_updated
	dec	[rax+ValueDefinition.reference_count]
	jnz	link_updated
	test	[rax+ValueDefinition.flags],VAL_DETACHED
	jz	link_updated
	mov	rcx,rax
	mov	rax,[retired_definition]
	mov	[retired_definition],rcx
	mov	[rcx+ValueDefinition.previous],rax
      link_updated:
	retn

detect_mispredictions:
; in: rbx - SymbolTree_Root
; note:
;  while it is looking for mispredicted definitions, it also prepares the tree for the next pass
	mov	rdx,[tree_stack_base]
    browse_from_root:
	xor	eax,eax
	mov	[rbx+SymbolTree_Root.current_label],rax
	and	[rbx+SymbolTree_Root.flags],not NAMESPACE_LABEL_FORWARDING
	; Reserve enough for a full tree even for a local namespace.
	mov	rax,[tree_stack_end]
	sub	rax,TREE_MAXIMUM_HEIGHT*16+32
	cmp	rdx,rax
	jbe	tree_stack_prepared
	mov	rax,[tree_stack_base]
	sub	rdx,rax
	mov	rcx,[tree_stack_end]
	sub	rcx,rax
	add	rcx,TREE_MAXIMUM_HEIGHT*16+32
	push	rdx
	call	grow_stack
	pop	rdx
	add	rdx,rax
	mov	[tree_stack_base],rax
	add	rax,rcx
	mov	[tree_stack_end],rax
    tree_stack_prepared:
	; CL counts regular levels left, CH is this namespace's regular depth.
	; CL becomes negative inside of nodes that replaced crowded lists.
	mov	ecx,TREE_HEIGHT*101h
	test	[rbx+SymbolTree_Root.attributes],SYMTREE_LOCAL
	jz	browse_root_node
	mov	ecx,101h
    browse_root_node:
	add	rbx,sizeof.SymbolTree_Root
    browse_node:
	mov	rdi,[rbx+SymbolTree_Node.occupied]
	dec	cl
    browse_branch:
	; Consume the local copy in increasing slot order. The saved
	; iterator is the remaining mask, including across child scopes.
	bsf	rax,rdi
	jz	node_finished
	btr	rdi,rax
	mov	rsi,[rbx+rax*8]
	; The walk is limited by memory latency. Request the next entry,
	; both lines of it, while this one is processed.
	bsf	r10,rdi
	jz	last_branch_in_node
	mov	r10,[rbx+r10*8]
	prefetcht0 [r10]
	prefetcht0 [r10+64]
      last_branch_in_node:
	test	cl,cl
	jg	deeper_node
	test	sil,TREE_DEEPER_NODE
	jz	browse_foliage
	dec	rsi
	jmp	deeper_node
    browse_foliage:
	mov	rax,[rsi+SymbolTree_Foliage.child_namespace]
	test	rax,rax
	jz	subtree_browsed
	mov	[rdx],rbx
	mov	[rdx+8],rcx
	mov	[rdx+16],rsi
	mov	[rdx+24],rdi
	add	rdx,32
	mov	rbx,rax
	jmp	browse_from_root
    subtree_browsed:
	mov	rax,rsi
	add	rax,sizeof.SymbolTree_Foliage
    inspect_leaf:
	test	[rax+SymbolTree_Leaf.flags],SYM_LINK_PREDICTED
	jz	link_prediction_ok
	push	rax rcx rdx rsi rdi
	mov	rdx,[rax+SymbolTree_Leaf.definition]
	mov	rcx,[rax+SymbolTree_Leaf.retired_definition]
	mov	esi,dword [rdx+ValueDefinition.type]
	sub	esi,dword [rcx+ValueDefinition.type]
	test	esi,0FFh
	jnz	link_value_mispredicted
	mov	rsi,[rcx+ValueDefinition.value]
	mov	ecx,[rcx+ValueDefinition.value_length]
	mov	rdi,[rdx+ValueDefinition.value]
	mov	edx,[rdx+ValueDefinition.value_length]
	cmp	rcx,rdx
	jne	link_value_mispredicted
	jrcxz	reset_link_prediction
	repe	cmpsb
	je	reset_link_prediction
    link_value_mispredicted:
	or	[next_pass_needed],1
    reset_link_prediction:
	and	[rax+SymbolTree_Leaf.flags],not SYM_LINK_PREDICTED
	pop	rdi rsi rdx rcx rax
    link_prediction_ok:
	test	[rax+SymbolTree_Leaf.flags],SYM_VARIABLE
	jnz	inspect_next_leaf
	and	[rax+SymbolTree_Leaf.flags],not SYM_CONSTANT
	test	[rax+SymbolTree_Leaf.flags],SYM_PREDICTED or SYM_USAGE_PREDICTED
	jz	inspect_next_leaf
	push	rdx
	test	[rax+SymbolTree_Leaf.flags],SYM_PREDICTED
	jz	definition_prediction_ok
	mov	rdx,[rax+SymbolTree_Leaf.definition]
	test	rdx,rdx
	jz	detect_misprediction_of_undefined
	test	[rdx+ValueDefinition.flags],VAL_INTERNAL
	jnz	detect_misprediction_of_defined
	mov	edx,[rdx+ValueDefinition.pass]
	cmp	edx,[current_pass]
	je	detect_misprediction_of_defined
    detect_misprediction_of_undefined:
	test	[rax+SymbolTree_Leaf.flags],SYM_PREDICTED_DEFINED
	jz	reset_prediction
	or	[next_pass_needed],1
	jmp	reset_prediction
    detect_misprediction_of_defined:
	test	[rax+SymbolTree_Leaf.flags],SYM_PREDICTED_DEFINED
	jnz	reset_prediction
	or	[next_pass_needed],1
    reset_prediction:
	and	[rax+SymbolTree_Leaf.flags],not SYM_PREDICTED
    definition_prediction_ok:
	test	[rax+SymbolTree_Leaf.flags],SYM_USAGE_PREDICTED
	jz	usage_prediction_ok
	mov	edx,[rax+SymbolTree_Leaf.last_use_pass]
	cmp	edx,[current_pass]
	je	detect_misprediction_of_used
    detect_misprediction_of_unused:
	test	[rax+SymbolTree_Leaf.flags],SYM_PREDICTED_USED
	jz	reset_usage_prediction
	or	[next_pass_needed],1
	jmp	reset_usage_prediction
    detect_misprediction_of_used:
	test	[rax+SymbolTree_Leaf.flags],SYM_PREDICTED_USED
	jnz	reset_usage_prediction
	or	[next_pass_needed],1
    reset_usage_prediction:
	and	[rax+SymbolTree_Leaf.flags],not SYM_USAGE_PREDICTED
    usage_prediction_ok:
	pop	rdx
	jmp	inspect_next_leaf
    inspect_next_leaf:
	mov	rax,[rax+SymbolTree_Leaf.next]
	test	rax,rax
	jnz	inspect_leaf
	mov	rsi,[rsi+SymbolTree_Foliage.next]
	test	rsi,rsi
	jnz	browse_foliage
	jmp	browse_branch
    node_finished:
	inc	cl
	cmp	cl,ch
	je	tree_browsed
	sub	rdx,16
	mov	rbx,[rdx]
	mov	rdi,[rdx+8]
	jmp	browse_branch
    deeper_node:
	mov	[rdx],rbx
	mov	[rdx+8],rdi
	add	rdx,16
	mov	rbx,rsi
	jmp	browse_node
    tree_browsed:
	cmp	rdx,[tree_stack_base]
	je	complete_tree_browsed
	sub	rdx,32
	mov	rbx,[rdx]
	mov	rcx,[rdx+8]
	mov	rsi,[rdx+16]
	mov	rdi,[rdx+24]
	jmp	subtree_browsed
    complete_tree_browsed:
	retn
