# setjmp and longjmp that begin with the same four instructions as the game's library
    .globl guest_setjmp
    .type guest_setjmp,@function
guest_setjmp:
    addi 3,3,15
    rldicr 3,3,0,59
    std 1,0(3)
    std 2,8(3)
    .irp n,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    std \n,(\n-11)*8(3)
    stfd \n,(\n+9)*8(3)
    .endr
    mflr 0
    std 0,336(3)
    mfcr 0
    std 0,344(3)
    li 3,0
    blr
    .globl guest_longjmp
    .type guest_longjmp,@function
guest_longjmp:
    addi 3,3,15
    rldicr 3,3,0,59
    ld 1,0(3)
    ld 2,8(3)
    .irp n,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
    ld \n,(\n-11)*8(3)
    lfd \n,(\n+9)*8(3)
    .endr
    ld 0,336(3)
    mtlr 0
    ld 0,344(3)
    mtcrf 255,0
    mr 3,4
    blr
