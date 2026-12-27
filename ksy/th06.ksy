meta:
  id: th06
  file-extension: raw
  endian: le
  bit-endian: le
  imports:
    - th06_o
    - th06_c
    - th06_nc
seq:
  - id: magic
    contents: T6RP
  - id: version
    type: u2
  - id: body
    type:
      switch-on: |
        version == 0x0102 ? edition::original
        : version == 0x0103 ? edition::classic
        : version >= 0x010B ? edition::new_classic
        : edition::unknown
      cases:
        'edition::original': th06_o
        'edition::classic': th06_c
        'edition::new_classic': th06_nc
enums:
  edition:
    0: unknown
    1: original
    2: classic
    3: new_classic
