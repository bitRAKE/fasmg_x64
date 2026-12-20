
; State of the terminal renderer in console_vt.inc and of its host services.
; Initialized on use, so that a fatal error can be shown at any time.

    align 8
    shown_error dq ?
    shown_entry dq ?
    first_source_entry dq ?
    text_start dq ?
    processed_end dq ?
    mark_symbol dq ?			; SymbolTree_Foliage
    mark_start dq ?
    mark_end dq ?
    text_hash dq ?

    text_length dd ?
    number_of_frames dd ?
    number_of_hidden_frames dd ?
    frame_index dd ?
    gutter_width dd ?

    paint_column dd ?
    pending_spaces dd ?
    mark_column dd ?			; -1 when there is nothing to mark
    measure_limit dd ?
    window_first dd ?
    window_last dd ?

    text_format db ?
    string_type db ?
    paint_mode db ?			; PAINT_#
    paint_done db ?
    paint_style db ?			; STYLE_#
    token_style db ?
    token_marked db ?
    mark_seen db ?
    mark_class db ?			; MARK_#
    column_visible db ?
    continuation_bytes db ?
    processed_shown db ?
    blank_pending db ?

    ; provided by the host
    color_mode db ?			; COLOR_#
    terminal_active db ?
    align 4
    terminal_columns dd ?

    PAINT_CAPACITY = 4096
    paint_length dd ?
    paint_buffer rb PAINT_CAPACITY
