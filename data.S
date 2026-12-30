# Puts assets.bin (all pictures, models and sounds) inside the program.
    .data
    .balign 64
    .globl assets
assets:
    .incbin "assets.bin"
    .balign 64
