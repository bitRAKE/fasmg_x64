characters db 256 dup ?

maximum_number_of_errors dd ?
maximum_depth_of_stack dd ?

variables:

    temporary_value dd 4 dup ?

    source_file dq ?

    include_paths dq ?

    storage_blocks dq ?
    storage_free_space dq ?
    storage_free_space_length dd ?

    align 8
    tree_blocks dq ?
    tree_reserve dq ?
    tree_reserve_length dd ?

    align 8
    value_definition_chain dq ?
    retired_definition dq ?

    file_source_cache dq ?
    memory_source_cache dq ?
    file_data_cache dq ?

    operator_table dq ?
    root_namespace dq ?
    root_parameter_namespace dq ?
    local_parameter_namespace dq ?
    interceptor_symbol dq ?
    label_interceptor_symbol dq ?
    other_interceptor_symbol dq ?
    proxy_number dd ?

    align 8
    source_context dq ?
    source_context_maximum_length dd ?
    current_pass dd ?
    current_context RecognitionContext
    local_namespace dq ?
    parameter_namespace dq ?

    directives_stack dq ?
    directives_stack_base dq ?
    directives_stack_end dq ?

    current_counter dq ?
    counters_stack_base dq ?
    counters_stack_end dq ?

    first_error dq ?
    last_error_link dq ?
    number_of_errors dd ?
    number_of_omitted_errors dd ?

    current_area dq ?
    output_areas Workspace
    initial_output_area_entry dq ?
    current_output_area_entry dq ?
    prior_uninitialized_length dq ?
    virtual_area dq ?
    auxiliary_output_areas dq ?
    void_symbol dq ?

    base_path dq ?
    output_extension dq ?
    output_extension_length dd ?
    output_failures dd ?

    preprocessing_workspace Workspace
    assembly_workspace Workspace
    identifier_workspace Workspace
    value_workspace Workspace
    expression_workspace Workspace
    calculation_workspace Workspace
    auxiliary_workspace Workspace

    line_start dq ?
    line_end dq ?
    line_embeddings dq ?
    line_embeddings_maximum_length dd ?
    number_of_line_embeddings dd ?
    preprocessed_context dq ?
    line_context dq ?
    embedded_context dq ?
    number_of_enclosings dd ?

    align 8
    recognition_context RecognitionContext
    name_token dq ?
    case_sensitive_hash dd ?
    case_insensitive_hash dd ?
    kept_symbol dq ?
    current_symbol dq ?
    tree_stack_base dq ?
    tree_stack_end dq ?
    symbol_root dq ?
    symbol_branch dq ?

    source_end dq ?
    symbol_start dq ?
    symbol_data dq ?
    symbol_value_start dq ?
    symbol_value_end dq ?

    interceptor dq ?
    label_branch dq ?
    label_leaf dq ?
    label_interceptor dq ?
    label_instruction_start dq ?
    label_instruction_context dq ?

    display_buffer dq ?
    display_buffer_length dd ?
    display_data_length dd ?

    macro_buffer dq ?
    macro_buffer_length dd ?
    align 8
    macro_leaf dq ?
    macro_end_position dq ?

    component_symbol dq ?
    component_value dq ?
    component_whitespace dd ?

    align 8
    alm_namespace dq ?
    alm_adjusted_context RecognitionContext
    calm_code_buffer Workspace
    calm_code_cursor dq ?
    calm_literals_buffer Workspace
    calm_literals_cursor dq ?
    calm_auxiliary_buffer Workspace
    calm_auxiliary_cursor dq ?
    calm_line_number dd ?
    calm_instruction_number dd ?
    calm_value dq ?
    calm_literals dq ?
    calm_source_pointer dq ?
    calm_rollback_offset dd ?
    align 8
    calm_preprocessed_source dq ?
    calm_preprocessed_source_offset dd ?

    align 8
    value_position dq ?
    kept_value dq ?
    converter_position dd ?
    expression_position dd ?
    expression_end dq ?
    operator_stack dq ?
    operator_stack_position dq ?
    operator_stack_base dq ?
    operator_stack_end dq ?
    calculation_position dq ?
    source_term dq ?
    destination_term dq ?
    temporary_terms dq ?
    free_temporary_terms dq ?
    temporary_floats dq ?
    iterations dd ?
    exponent dd ?
    multiplier dd ?
    divisor dd ?
    long_dividend_term dq ?
    long_divisor_term dq ?
    long_divisor_length dd ?
    align 8
    division_temporary_terms dq ?
    mantissa_tail dd ?
    predicted_shift dd ?
    subexpression_end dq ?

    condition_stack dq ?
    condition_stack_base dq ?
    condition_stack_end dq ?
    initial_parentheses dd ?
    align 8
    comparator dq ?
    outer_expression dq ?

    assembly_stack_base dq ?
    assembly_stack_end dq ?
    previous_symbol_end dq ?
    further_whitespace dd ?
    zero_digits dd ?
    decimal_places dd ?
    literal_exponent dd ?
    update_function dq ?
    argument_start dq ?
    macro_parameters_context dq ?
    new_local_namespace dq ?
    file_name dq ?
    string_end dq ?
    message_end dq ?
    data_area_symbol dq ?
    data_area dq ?
    data_offset dd ?
    align 8
    file_offset dq ?
    data_length dd ?
    align 8
    local_path dq ?

    error_line_start dq ?
    error_line_end dq ?
    error_symbol dq ?
    error_position dq ?
    last_source_entry dq ?
    last_file_source_entry dq ?
    preprocessed_text_end dq ?

    source_text dq ?
    source_text_length dd ?
    align 8
    tokenization_buffer dq ?
    tokenization_buffer_length dd ?
    align 8
    buffer_end_offset dq ?
    file_data dq ?
    file_cache_pointer dq ?

    address_length dd ?
    data_unit_length dd ?
    uninitialized_length dq ?

    directive_block dq ?
    number_of_iterations dd ?
    number_of_parameters dd ?
    number_of_values dd ?
    parameter_index dd ?
    value_index dd ?
    align 8
    value dq ?
    value_length dd ?
    metadata_length dd ?
    sequence_header_cursor dq ?
    sequence_header_length dd ?
    align 8
    expression_sequence_cursor dq ?
    expression_sequence_end dq ?
    context_boundary dq ?
    whitespace_boundary dq ?
    transforming_namespace dq ?

    pattern_start dq ?
    pattern_end dq ?
    matched_context dq ?
    substitutions_end dq ?
    stored_position dq ?
    stored_substitution dq ?
    stored_context dq ?
    stored_pattern dq ?
    brackets dd ?

    align 8
    instruction_value dq ?
    instruction_branch dq ?
    instruction_body dq ?

    number_of_lines dd ?

    output_executable db ?

    preprocessing_mode db ?
    assembly_mode db ?
    next_pass_needed db ?
    shift_tracking db ?

    name_kind db ?
    name_volatile db ?
    symbol_class db ?
    symbol_required db ?
    symbol_expected db ?
    kept_symbol_flags db ?
    chosen_class db ?
    expected_class db ?
    symbol_definition db ?
    symbol_independent db ?
    recognizer_setting db ?
    label_independent db ?
    value_type db ?
    waiting_for_digit db ?
    literal_exponent_sign db ?
    literal_fractional_part db ?
    float_literal_status db ?
    use_raw_values db ?

    last_token db ?
    breakpoint_token db ?
    current_component db ?
    kept_value_in_workspace db ?
    leave_opening_parentheses db ?
    operation_argument_expected db ?
    term_type db ?
    bit_shift db ?
    shift_overflow db ?
    multiplier_sign db ?
    high_bits_count db ?
    first_sign db ?
    second_sign db ?
    comparator_priority db ?
    result_type db ?
    defined_element db ?

    source_context_affected db ?
    raw_value db ?
    substitution_active db ?
    stored_substitution_activity db ?
    unprocessed_matching db ?
    whitespace_matching db ?
    macro_definition_active db ?
    macro_flags db ?
    macro_greedy db ?
    calm_definition_active db ?

    size_specified db ?

    message_volatile db ?
    displayed_byte db ?

    alm_statement db ?
    calm_result db ?
    hidden_context db ?
    contextless_processing db ?
    wildcard_modifier db ?

variables_end:

    trace_mode db ?

    ERROR_TEXT_CAPACITY = 4096
    error_text_length dd ?
    error_text rb ERROR_TEXT_CAPACITY
