# QRCode

A copy of [ricmoo/QRCode](https://github.com/ricmoo/QRCode) 0.0.1 (PlatformIO
registry `ricmoo/QRCode@0.0.1`), MIT licence, see `LICENSE.txt`.

Changed in this copy: `qrcode_initBytes` and `qrcode_initText` return -1 for a
version outside 1 to 40, an unknown error correction level, or data that does
not fit the symbol (`bb_appendBits` never writes past its buffer), and
`qrcode.h` takes `bool` from `<stdbool.h>` in C. A symbol that fits is
encoded exactly as before.
