; expect: illegal instruction
; options: -e3
first mistake
db 300
dd missing_name
second mistake
dd 4 * (3 + 2
