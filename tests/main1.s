# file: main1.s

.section my_code
main1:
    jmp kraj
    halt
kraj:
    halt

.section podaci
.word 5, kraj, 10
.skip 8

.end
