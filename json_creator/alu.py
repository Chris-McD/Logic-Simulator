# Simple 8-bit ALU: eight copies of a 1-bit slice with a ripple carry.
#
#   S1 S0  operation
#    0  0  A + B
#    0  1  A - B
#    1  0  A AND B
#    1  1  A OR B
#
# A0, B0 and R0 are the least significant bits.
# Carry:   carry out of ADD. For SUB, on means no borrow (A >= B, unsigned).
#          Always off for AND and OR.
# NonZero: on when any result bit is on.

subcircuits = {
    "AluSlice": {
        "inputs": [
            ("A", (0, 0)),
            ("B", (0, 80)),
            ("Cin", (0, 160)),
            ("S0", (0, 240)),
            ("S1", (0, 320)),
        ],
        "outputs": [("R", (840, 80)), ("Cout", (840, 240))],
        "gates": [
            # Adder. S0 inverts B, which gives A - B when Cin of bit 0 is on.
            ("XOR", "bInv", (120, 80)),
            ("XOR", "half", (240, 0)),
            ("XOR", "sum", (360, 0)),
            ("AND", "gen", (360, 160)),
            ("AND", "prop", (360, 240)),
            ("OR", "carry", (480, 240)),
            # Logic: A AND B, plus the bits where A and B differ if S0 is on.
            ("AND", "both", (240, 320)),
            ("XOR", "differ", (120, 400)),
            ("AND", "addDiffer", (240, 400)),
            ("XOR", "logic", (480, 320)),
            # Select: S1 off passes sum, S1 on flips it wherever logic differs.
            ("XOR", "change", (600, 160)),
            ("AND", "select", (720, 160)),
            ("XOR", "result", (720, 80)),
        ],
        "nets": [
            ("B", "bInv"), ("S0", "bInv"),
            ("A", "half"), ("bInv", "half"),
            ("half", "sum"), ("Cin", "sum"),
            ("A", "gen"), ("bInv", "gen"),
            ("half", "prop"), ("Cin", "prop"),
            ("gen", "carry"), ("prop", "carry"),
            ("carry", "Cout"),

            ("A", "both"), ("B", "both"),
            ("A", "differ"), ("B", "differ"),
            ("differ", "addDiffer"), ("S0", "addDiffer"),
            ("both", "logic"), ("addDiffer", "logic"),

            ("sum", "change"), ("logic", "change"),
            ("change", "select"), ("S1", "select"),
            ("sum", "result"), ("select", "result"),
            ("result", "R"),
        ],
    },
    "Flags": {
        "inputs": [
            ("R0", (0, 0)),
            ("R1", (0, 60)),
            ("R2", (0, 120)),
            ("R3", (0, 180)),
            ("R4", (0, 240)),
            ("R5", (0, 300)),
            ("R6", (0, 360)),
            ("R7", (0, 420)),
            ("Cout", (0, 500)),
            ("S1", (0, 560)),
        ],
        "outputs": [("NonZero", (480, 210)), ("Carry", (480, 500))],
        "gates": [
            ("OR", "or01", (120, 30)),
            ("OR", "or23", (120, 150)),
            ("OR", "or45", (120, 270)),
            ("OR", "or67", (120, 390)),
            ("OR", "or03", (240, 90)),
            ("OR", "or47", (240, 330)),
            ("OR", "or07", (360, 210)),
            # Turn the carry off during AND and OR.
            ("AND", "mask", (120, 560)),
            ("XOR", "carry", (240, 500)),
        ],
        "nets": [
            ("R0", "or01"), ("R1", "or01"),
            ("R2", "or23"), ("R3", "or23"),
            ("R4", "or45"), ("R5", "or45"),
            ("R6", "or67"), ("R7", "or67"),
            ("or01", "or03"), ("or23", "or03"),
            ("or45", "or47"), ("or67", "or47"),
            ("or03", "or07"), ("or47", "or07"),
            ("or07", "NonZero"),
            ("Cout", "mask"), ("S1", "mask"),
            ("Cout", "carry"), ("mask", "carry"),
            ("carry", "Carry"),
        ],
    },
}

gates = [
    ("SWITCH", "S0", (0, -200)),
    ("SWITCH", "S1", (0, -120)),

    ("SWITCH", "A0", (0, 0)),
    ("SWITCH", "B0", (0, 80)),
    ("AluSlice", "Bit0", (300, 0)),
    ("LED", "R0", (900, 0)),

    ("SWITCH", "A1", (0, 200)),
    ("SWITCH", "B1", (0, 280)),
    ("AluSlice", "Bit1", (300, 200)),
    ("LED", "R1", (900, 200)),

    ("SWITCH", "A2", (0, 400)),
    ("SWITCH", "B2", (0, 480)),
    ("AluSlice", "Bit2", (300, 400)),
    ("LED", "R2", (900, 400)),

    ("SWITCH", "A3", (0, 600)),
    ("SWITCH", "B3", (0, 680)),
    ("AluSlice", "Bit3", (300, 600)),
    ("LED", "R3", (900, 600)),

    ("SWITCH", "A4", (0, 800)),
    ("SWITCH", "B4", (0, 880)),
    ("AluSlice", "Bit4", (300, 800)),
    ("LED", "R4", (900, 800)),

    ("SWITCH", "A5", (0, 1000)),
    ("SWITCH", "B5", (0, 1080)),
    ("AluSlice", "Bit5", (300, 1000)),
    ("LED", "R5", (900, 1000)),

    ("SWITCH", "A6", (0, 1200)),
    ("SWITCH", "B6", (0, 1280)),
    ("AluSlice", "Bit6", (300, 1200)),
    ("LED", "R6", (900, 1200)),

    ("SWITCH", "A7", (0, 1400)),
    ("SWITCH", "B7", (0, 1480)),
    ("AluSlice", "Bit7", (300, 1400)),
    ("LED", "R7", (900, 1400)),

    ("Flags", "Flags", (600, 1600)),
    ("LED", "NonZero", (900, 1600)),
    ("LED", "Carry", (900, 1680)),
]

nets = [
    ("A0", "Bit0.A"), ("B0", "Bit0.B"),
    ("S0", "Bit0.S0"), ("S1", "Bit0.S1"),
    ("S0", "Bit0.Cin"),  # the extra 1 that subtraction needs
    ("Bit0.R", "R0"), ("Bit0.R", "Flags.R0"),

    ("A1", "Bit1.A"), ("B1", "Bit1.B"),
    ("S0", "Bit1.S0"), ("S1", "Bit1.S1"),
    ("Bit0.Cout", "Bit1.Cin"),
    ("Bit1.R", "R1"), ("Bit1.R", "Flags.R1"),

    ("A2", "Bit2.A"), ("B2", "Bit2.B"),
    ("S0", "Bit2.S0"), ("S1", "Bit2.S1"),
    ("Bit1.Cout", "Bit2.Cin"),
    ("Bit2.R", "R2"), ("Bit2.R", "Flags.R2"),

    ("A3", "Bit3.A"), ("B3", "Bit3.B"),
    ("S0", "Bit3.S0"), ("S1", "Bit3.S1"),
    ("Bit2.Cout", "Bit3.Cin"),
    ("Bit3.R", "R3"), ("Bit3.R", "Flags.R3"),

    ("A4", "Bit4.A"), ("B4", "Bit4.B"),
    ("S0", "Bit4.S0"), ("S1", "Bit4.S1"),
    ("Bit3.Cout", "Bit4.Cin"),
    ("Bit4.R", "R4"), ("Bit4.R", "Flags.R4"),

    ("A5", "Bit5.A"), ("B5", "Bit5.B"),
    ("S0", "Bit5.S0"), ("S1", "Bit5.S1"),
    ("Bit4.Cout", "Bit5.Cin"),
    ("Bit5.R", "R5"), ("Bit5.R", "Flags.R5"),

    ("A6", "Bit6.A"), ("B6", "Bit6.B"),
    ("S0", "Bit6.S0"), ("S1", "Bit6.S1"),
    ("Bit5.Cout", "Bit6.Cin"),
    ("Bit6.R", "R6"), ("Bit6.R", "Flags.R6"),

    ("A7", "Bit7.A"), ("B7", "Bit7.B"),
    ("S0", "Bit7.S0"), ("S1", "Bit7.S1"),
    ("Bit6.Cout", "Bit7.Cin"),
    ("Bit7.R", "R7"), ("Bit7.R", "Flags.R7"),

    ("Bit7.Cout", "Flags.Cout"), ("S1", "Flags.S1"),
    ("Flags.NonZero", "NonZero"), ("Flags.Carry", "Carry"),
]
