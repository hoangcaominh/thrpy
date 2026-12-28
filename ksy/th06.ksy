meta:
  id: th06
  file-extension: raw
  endian: le
  bit-endian: le
  imports:
    - body_th06
    - body_th06c
    - body_th06nc_v107
    - body_th06nc_v108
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
        : version >= 0x0200 ? edition::new_classic_v108
        : version >= 0x010F ? edition::new_classic_v107
        : edition::unknown
      cases:
        'edition::original': body_th06
        'edition::classic': body_th06c
        'edition::new_classic_v107': body_th06nc_v107
        'edition::new_classic_v108': body_th06nc_v108
enums:
  edition:
    0: unknown
    1: original
    2: classic
    3: new_classic_v107
    4: new_classic_v108
