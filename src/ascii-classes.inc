%ifndef ASCII_CLASSES_INC
%define ASCII_CLASSES_INC

; C locale bracket classes. Each name is followed by inclusive byte
; ranges and a 255 terminator.
%macro ascii_class_ranges 0
    db "alnum",0,'0','9','A','Z','a','z',255
    db "alpha",0,'A','Z','a','z',255
    db "blank",0,9,9,32,32,255
    db "cntrl",0,0,31,127,127,255
    db "digit",0,'0','9',255
    db "graph",0,33,126,255
    db "lower",0,'a','z',255
    db "print",0,32,126,255
    db "punct",0,33,47,58,64,91,96,123,126,255
    db "space",0,9,13,32,32,255
    db "upper",0,'A','Z',255
    db "xdigit",0,'0','9','A','F','a','f',255
%endmacro

%endif
