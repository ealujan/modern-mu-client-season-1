; FSIN, FCOS and FPATAN for MSVC x64, which has no inline assembly (X87Trigonometry.cpp). Microsoft x64 convention:
; the double's address in RCX, the 10 bytes of the result in RDX. The x87 stack ends empty, as it started.
.code

MuRetX87Sine PROC
    fld qword ptr [rcx]
    fsin
    fstp tbyte ptr [rdx]
    ret
MuRetX87Sine ENDP

MuRetX87Cosine PROC
    fld qword ptr [rcx]
    fcos
    fstp tbyte ptr [rdx]
    ret
MuRetX87Cosine ENDP

; atan(quotient / 1), as 0x4e947d..0x4e947f.
MuRetX87Arctangent PROC
    fld qword ptr [rcx]
    fld1
    fpatan
    fstp tbyte ptr [rdx]
    ret
MuRetX87Arctangent ENDP

END
