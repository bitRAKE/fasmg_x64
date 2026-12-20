# Error detection and presentation

This is the design of error reporting in [the x86_64 core](../x86_64), for
anyone porting it to another host or adding a renderer. It covers the
interfaces of [errors.inc](../x86_64/errors.inc) and
[console.inc](../x86_64/console.inc), the `*_vt.inc` alternatives for color
terminals, the measurements behind them and the work that remains.

[The x86_32 core](../x86_32) keeps the upstream design and text. Nothing here
applies to it, except that its output is the reference for plain messages.

## Principles

1. **Detection does not know about presentation.** `errors.inc` records facts.
   A console file turns them into text. Every build therefore rejects the same
   sources, whichever console it uses.
2. **Errors are provisional.** A pass may report errors that a later pass
   resolves. An error counts only when its pass ends with `next_pass_needed`
   clear. Registration must never print, and reaching the error limit must not
   stop a pass, because a misprediction found later would still discard it all.
3. **Rejection is hot, rendering is cold.** The paths taken by an ignored or
   surplus error cost a few instructions and no memory. Once the pass count is
   settled, rendering may walk a line several times.
4. **Plain text is an interface.** Editors and scripts parse it. It stays byte
   for byte identical to x86_32, and is what redirected output always gets.
5. **Source text is untrusted.** A terminal renderer never forwards control
   characters from a source, a file name or an `err` message.

## Source layout

| File | Role | Included by |
| --- | --- | --- |
| `errors.inc` | Registry of errors | every host |
| `messages.inc` | Text of plain messages | every host |
| `console.inc` | Display data and plain renderer | hosts without a terminal renderer |
| `console_vt.inc` | Terminal renderer. Includes `console.inc` for the plain one | instead of `console.inc` |
| `messages_vt.inc` | Styles, labels, hints and marking rules | after `messages.inc` |
| `variables_vt.inc` | Uninitialized state of the renderer | after `variables.inc` |
| `linux/system_vt.inc` | Terminal services of the Linux host | after `system.inc` |
| `windows/system_vt.inc` | Terminal services of the Windows host | after `system.inc` |
| `windows/fasmg_vt.asm` | Entry point. Defines `CONSOLE_VT` and includes `fasmg.asm` | |

There is no `errors_vt.inc`, by the first principle. Anything a renderer wants
to know about an error belongs in the `Error` record, for every build.

## errors.inc

### Registration

| Routine | Use it when | Text in RDX | Line |
| --- | --- | --- | --- |
| `register_error` | an instruction fails | ASCIIZ from `messages.inc` | current |
| `register_delayed_error` | the cause is an earlier place, such as an unclosed block. RSI is its SourceContext | ASCIIZ from `messages.inc` | none |
| `register_volatile_error` | the text is built at run time, as by `err` | 32-bit length and data, copied | current |

All three take the symbol or string for a `%i` or `%s` in RBX. A message may
have one of them. `%i` expects a SymbolTree_Leaf and `%s` an ASCIIZ string in
persistent storage. They return the `Error` in RDX, or null when it was not
stored, and preserve RAX, RBX, RCX, RSI and RDI. R8–R11 are volatile.

```asm
	lea	rdx,[_undefined_symbol]
	mov	rbx,[current_symbol]
	call	register_error

	call	register_volatile_error
	test	rdx,rdx
	jz	error_not_stored
	or	[rdx+Error.flags],ERR_CUSTOM
```

Callers carry on with the next instruction. They must not treat a null result
as success.

**Leave RSI at the parser's cursor** when calling `register_error` from a
parser. Its distance from the line start becomes `Error.position`. A routine
that has RSI elsewhere needs no special care, since an address outside of the
line is recorded as unknown.

`discard_errors` empties the registry and must be called before every pass, as
`assembly_pass` does, and at shutdown.

### State

| Name | Meaning |
| --- | --- |
| `first_error` | Head of the list, null when the pass succeeded |
| `last_error_link` | Address of the null link to fill next |
| `number_of_errors` | Stored errors |
| `number_of_omitted_errors` | Errors beyond `maximum_number_of_errors` |
| `maximum_number_of_errors` | Set by the host, at least 1 |

### The record

| Field | Content |
| --- | --- |
| `flags` | `ERR_CUSTOM` for `err`. The message is then literal, not a template |
| `message` | ASCIIZ. For a fixed message its address identifies the error |
| `symbol` | Argument of the template |
| `preprocessed_data`, `preprocessed_length` | Copy of the line after substitution |
| `position` | Offset into that copy, -1 when unknown |
| `next` | The next error, in order of detection |
| *(after the record)* | SourceContext with all its entries, outermost first |

Names and values referenced from the record stay valid until the next
`discard_errors`. A renderer runs after the last pass, so it may use them all.

### Meaning of the position

The position is **the end of what the parser has read**, not the culprit.
In the test corpus it was typically past the failing argument and sometimes
past the following comma. A caret at that place would point at 257 here:

```
db 255, 256, 257
```

Renderers must convert it. `locate_mark` in `console_vt.inc` selects the
argument that ended there. Per-message exceptions are in `messages_vt.inc`:

| Rule | Marks | Examples |
| --- | --- | --- |
| *symbol* | Every matching name, when the message has `%i` | undefined symbol |
| `MARK_ARGUMENT` | The argument that ended at the position | value out of range |
| `MARK_PLACE` | The position, where something is missing | missing argument |
| `MARK_NAME` | The first name that is not a label | illegal instruction |
| `MARK_LINE` | From the instruction to the position | unexpected instruction |

With no position there is no mark. A missing caret is better than a wrong one.

## console.inc

A console file must define these for the core and the host.

| Routine | Contract |
| --- | --- |
| `display_string_data` | Output of `display`. RDX is a 32-bit length and data. Preserves RSI |
| `display_single_byte_data` | The same for a number. Preserves RSI |
| `show_display_data` | Write gathered `display` text. Call before any error text |
| `show_errors` | Render the whole list. Nothing to do when it is empty |
| `show_fatal_error` | RBX is ASCIIZ text. Must work before `assembly_init` and after any failure, including one inside a renderer |
| `itoa` | EDX:EAX to decimal text in RSI, ECX |

`console.inc` also offers these to a renderer built upon it.

| Routine | Contract |
| --- | --- |
| `put_error_text` | Append RSI, ECX to the pending error text. ECX zero means ASCIIZ. Preserves RBX and RSI |
| `flush_error_text` | Write it out. Preserves RBX and RSI |
| `get_symbol_name` | Full name of SymbolTree_Foliage RBX in RSI, ECX. Temporary storage |

The plain renderer writes once per error, after its last line. A crash inside
the renderer can lose only the error being composed. `display` text goes to
standard output and errors to standard error. Nothing is written to standard
output between two flushes, so the order on a shared terminal is preserved.

A host provides `display_string` and `display_error_string`. Both take RSI and
ECX, write immediately and preserve RBX and RSI. The main program follows this
order:

1. `assembly_pass` until it returns with CF set
2. `show_display_data`
3. when `first_error` is not null, `show_errors` and exit code 2
4. `assembly_shutdown`, which releases the records

`fatal_error` calls `show_fatal_error` and exits with code 3.

## Terminal renderer

```
error: symbol 'undefined_size' is undefined or out of scope
  --> nested-macros.asm:16
   |
16 | record packet, tag, 4, payload, undefined_size
   |
   = in macro record [9]
   = in macro field [1]
   |
 1 | name: rb size
   |
   = processed as
   |
   | rb undefined_size
   |    ^^^^^^^^^^^^^^
   = help: check the name and namespace, and that a symbol defined repeatedly is not used earlier
```

| Element | Rule |
| --- | --- |
| `-->` | The innermost file, as `path:line`, which editors turn into a link |
| `=` | Other entries in the same order as plain output, outermost first |
| Source line | Shown for the same entries as in plain output: the innermost file and the innermost entry, but not the line with `err` itself. `-v1` adds the line of every entry that has one. CALM instructions have none |
| `processed as` | Left out when preprocessing changed nothing. The carets then go below the source line |
| `...` | Columns or stack frames left out. A window follows the first mark. `-v1` shows every frame |
| `help` | Only for messages where one sentence is true at every place that registers them |
| `?` in reverse video | A control character, including C1 in UTF-8 |
| Last row | `N more not shown`, when the limit of `-e` was reached |

Colors are limited to the basic palette, because terminal themes keep that
legible on light and dark backgrounds. The message and structure carry the
meaning, so nothing is lost without color.

### How a line is drawn

The line may be hundreds of megabytes long, so it is never copied. The same
walker runs once per mode, and `paint_text` decides what to do with a column:

| Mode | Effect |
| --- | --- |
| `PAINT_HASH` | Digest of the visible text, to detect an unchanged line |
| `PAINT_MEASURE` | Find the column of the first mark, stop soon after |
| `PAINT_TEXT` | Write the columns within the window |
| `PAINT_MARKS` | Write carets or spaces for the same columns |

Text and carets cannot drift apart, since the same code counts both.

### Selection of a renderer

| Condition, the first that applies | Result |
| --- | --- |
| `-c0` | plain |
| Standard error is not a terminal | plain, unless `-c1` |
| `NO_COLOR` is set and not empty | plain, unless `-c1` |
| The terminal rejects VT sequences | plain |
| otherwise | terminal renderer |

### Host services

A host for `console_vt.inc` defines `COLOR_AUTO` = 0, `COLOR_NEVER` = 1 and
`COLOR_ALWAYS` = 2, sets `[color_mode]`, and provides three routines.

| Routine | Contract |
| --- | --- |
| `terminal_open` | Set CF to select plain output. Otherwise set `[terminal_columns]` and `[terminal_active]`. No effect when already open |
| `terminal_write` | Write UTF-8 text RSI, ECX. A character is never divided between calls, an escape sequence may be. Preserves RBX |
| `terminal_close` | Restore everything that `terminal_open` changed, clear `[terminal_active]` |

On Windows the console gets UTF-16 through WriteConsoleW. The output code page
is shared by all processes on a console, so it is left alone. The console mode
is changed only while errors are written. On Linux `terminal_open` asks for the
attributes and the size of the terminal, and `terminal_write` is a plain write.
Output is also plain when `TERM` is missing or `dumb`.

## Extending

**Add a message.** Define it in `messages.inc` and register it. If its position
needs other than `MARK_ARGUMENT`, or a hint would help, add a row to
`message_details`. Add a source to [tests/diagnostics](../../tests/diagnostics)
with an `; expect:` line. The tests fail for a message without one.

**Add a renderer**, for instance JSON for an editor or CI annotations. Follow
`console_vt.inc`: include `console.inc` in a namespace, export the routines in
the table above and replace `show_errors` and `show_fatal_error`. Use the
`Error` record as documented and leave `errors.inc` alone.

## Measurements

Median of 5 runs, whole process, standard error to a pipe, 2026-12-20.
*Before* is commit `4b6bd0f`. All three produced identical bytes.

| Source | Before | fasmg | fasmg-vt |
| --- | ---: | ---: | ---: |
| No errors, 1 line | 4.7 ms | 4.6 ms | 4.6 ms |
| 1 bad line | 4.8 ms | 4.8 ms | 5.1 ms |
| 20,000 bad lines, `-e1` | 6.5 ms | 6.6 ms | 6.5 ms |
| 20,000 bad lines, `-e200` | 13.3 ms | 6.9 ms | 7.2 ms |
| 20,000 bad lines, `-e2000` | 98.8 ms | 9.1 ms | 8.3 ms |
| 20,000 bad lines, `-e20000` | 802 ms | 31 ms | 28 ms |
| The same, then a second pass | 1323 ms | 35 ms | 31 ms |
| x64 headers, 3,000 instructions, error on the last line | 25.5 ms | 25.0 ms | 24.7 ms |

Differences below about 0.5 ms are noise. Two changes account for the rest:

* Registration walked the list of stored errors, which is quadratic. It now
  compares two counters and appends through `last_error_link`.
* The plain renderer called WriteFile for each token. It now writes once for
  each error.

With the default `-e1` detection was already fast and remains so. Process
startup dominates small sources.

## Status

Implemented in the Windows and Linux x86_64 hosts: everything above. Verified by
[tests/diagnostics.py](../../tests/diagnostics.py), which compares plain output
with Win32 and also runs the renderer in a pseudoconsole, and by
[tests/linux.py](../../tests/linux.py), which does the same on Linux.

Planned, in order of value:

1. **Positions from evaluators.** 15 of the 44 sources in the corpus get no
   mark, four of them by design (`err` and an unclosed block). Most others fail in `calculate_parsed_expression` or the tokenizer
   of numbers, which do not have the line cursor in RSI. The callers do. Let
   them store it in a variable before parsing an argument, for `register_error`
   to use when RSI is outside of the line. That is one store per expression, so
   benchmark it with `tests/external.py --benchmark`.
2. **Secondary locations.** For a conflicting definition, show the first one.
   This requires a place of definition in symbols, at a cost in memory for every
   symbol. Measure before committing to it.
3. **Other hosts.** A host for macOS needs only the three services above.
4. **Suggestions for misspelled names.** Rendering is cold, so a scan of the
   namespace is affordable once per error.

Known limits:

* One code point is counted as one column. Carets are short by one for each
  double-width character, and long for each combining one.
* Indentation and runs of spaces are not part of tokenized source, so a line is
  shown with single spaces. Plain output has the same limit.
* Bidirectional control characters are not replaced.
* Standard output, including the logo, summary and `display`, has no styles.
