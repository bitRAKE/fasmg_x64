
; Styles, labels and hints of the terminal renderer in console_vt.inc.

; Every sequence starts with a reset, so each style is complete on its own.
; Only the 16 basic colors are used, because terminal themes keep these
; legible against their background.
STYLE_NORMAL = 0
STYLE_SEVERITY = 1
STYLE_MESSAGE = 2
STYLE_GUTTER = 3
STYLE_LOCATION = 4
STYLE_NUMBER = 5
STYLE_STRING = 6
STYLE_COMMENT = 7
STYLE_CONTROL = 8
STYLE_HELP = 9

STYLE_SEQUENCE_LENGTH = 12

style_sequences:
    irp sequence, 'm', '0;1;31m', '0;1m', '0;36m', '0;1m', '0;35m', '0;33m', '0;32m', '0;7m', '0;1;32m'
	db 27,'[',sequence
	db %*STYLE_SEQUENCE_LENGTH - ($ - style_sequences) dup 0
    end irp

_vt_error db 'error',0
_vt_custom_error db 'custom error',0
_vt_colon db ': ',0
_vt_arrow db '--> ',0
_vt_note db '= ',0
_vt_bar db '|',0
_vt_ellipsis db '...',0
_vt_help db 'help: ',0
_vt_included_from db 'included from ',0
_vt_in_macro db 'in macro ',0
_vt_in_assemble db 'in assemble ',0
_vt_in_calm db 'in calm ',0
_vt_in_eval db 'in eval',0
_vt_processed db 'processed as',0
_vt_hidden_frames db ' more frames (-v1 shows all)',0
_vt_more_lines db '(continued)',0
_vt_omitted_errors db ' more not shown (-e raises the limit)',0

; What to mark when only the position of a parser is known.
MARK_ARGUMENT = 0		; the argument which ended there
MARK_PLACE = 1			; the place itself, where something is missing
MARK_NAME = 2			; the first name which is not a label
MARK_LINE = 3			; everything up to there

; Message, hint or null, mark. A hint has to be true for every place which
; registers the message.
message_details:
    irp <message,hint,mark>, _undefined_symbol,_hint_undefined_symbol,MARK_ARGUMENT, \
			     _illegal_instruction,_hint_illegal_instruction,MARK_NAME, \
			     _unexpected_instruction,0,MARK_LINE, \
			     _missing_argument,0,MARK_PLACE, \
			     _missing_closing_parenthesis,0,MARK_PLACE, \
			     _missing_closing_chevron,0,MARK_PLACE, \
			     _invalid_expression,0,MARK_PLACE, \
			     _invalid_identifier,0,MARK_PLACE, \
			     _source_file_not_found,_hint_source_file_not_found,MARK_ARGUMENT, \
			     _missing_end_quote,_hint_missing_end_quote,MARK_PLACE, \
			     _missing_end_directive,_hint_missing_end_directive,MARK_ARGUMENT, \
			     _conflicting_definition,_hint_conflicting_definition,MARK_ARGUMENT, \
			     _cannot_apply_to_constant,_hint_cannot_apply_to_constant,MARK_ARGUMENT, \
			     _misused_variable_term,_hint_misused_variable_term,MARK_ARGUMENT, \
			     _values_not_comparable,_hint_values_not_comparable,MARK_ARGUMENT, \
			     _stack_limit_exceeded,_hint_stack_limit_exceeded,MARK_LINE, \
			     _code_cannot_be_generated,_hint_code_cannot_be_generated,MARK_ARGUMENT
	dq message,hint
	db mark
    end irp
	dq 0

_hint_undefined_symbol db 'check the name and namespace, and that a symbol defined repeatedly is not used earlier',0
_hint_illegal_instruction db 'processor instructions come from macros, has the right set been included?',0
_hint_source_file_not_found db 'tried next to the current source file, then as written, then INCLUDE when it applies',0
_hint_missing_end_quote db 'inside a quoted string, write the delimiting quote twice',0
_hint_missing_end_directive db 'the block opened on this line is never closed',0
_hint_conflicting_definition db 'labels and := define constants, use = for a value that changes',0
_hint_cannot_apply_to_constant db 'labels and := define constants, use =: for a value to be restored',0
_hint_misused_variable_term db 'only the constant part of an expression like this has a numeric value',0
_hint_values_not_comparable db 'the difference still contains a variable term, its sign is unknown',0
_hint_stack_limit_exceeded db 'is the recursion unbounded? if not, -r raises the limit',0
_hint_code_cannot_be_generated db 'values kept changing between passes, -p raises the limit',0
