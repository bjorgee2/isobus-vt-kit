# Tested terminals

Generated from [`terminals/terminals.json`](../terminals/terminals.json) by
`tools/gen_terminals.py`. Add a terminal there, not here.

| Terminal | VT version | Data mask | Soft keys | Virtual / physical keys | Fonts | Status |
|---|---|---|---|---|---|---|
| Ag Leader Integra | 3 | 600×600 | 72×72 | 64 / 10 | not recorded | verified |
| Ag Leader InCommand Go | 3 | 480×480 | 82×82 | 64 / 12 | all | verified |

## Ag Leader Integra

**Setup:** Connect to the display's ISOBUS (CAN B). Setup > Display > ISOBUS Settings > Enable Virtual Terminal.

- Rejects a pool that uses VT version 4 vertical justification bits (reserved in version 3).
- Stores pools by version label and loads them from memory on later connections.
- Requests the address claim directly (destination-specific) about once a minute.

## Ag Leader InCommand Go

**Setup:** Universal Terminal (UT) must be enabled in the display setup.

- Soft keys are 82 px: a 72 px design scaled by AgIsoStack++ loses its 12x16 key font (scale 1.14 maps 12x16 to 8x12). Lay the pool out for the terminal instead.
- Requests Product Identification (PGN 64653).
