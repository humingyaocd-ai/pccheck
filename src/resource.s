.section .rsrc,"a",@progbits
.balign 4
root:
  .long 0,0
  .short 0,0,0,4
  .long 3,0x80000000+(icon_type-root)
  .long 14,0x80000000+(icon_group_id-root)
  .long 16,0x80000000+(version_id-root)
  .long 24,0x80000000+(manifest_id-root)
version_id:
  .long 0,0
  .short 0,0,0,1
  .long 1,0x80000000+(version_lang-root)
version_lang:
  .long 0,0
  .short 0,0,0,1
  .long 0x0804,(version_entry-root)
manifest_id:
  .long 0,0
  .short 0,0,0,1
  .long 1,0x80000000+(manifest_lang-root)
manifest_lang:
  .long 0,0
  .short 0,0,0,1
  .long 0x0804,(manifest_entry-root)
icon_group_id:
  .long 0,0
  .short 0,0,0,1
  .long 1,0x80000000+(icon_group_lang-root)
icon_group_lang:
  .long 0,0
  .short 0,0,0,1
  .long 0x0804,(icon_group_entry-root)
icon_group_entry:
  .long icon_group_payload,icon_group_end-icon_group_payload,0,0
version_entry:
  .long version_payload,version_end-version_payload,1200,0
manifest_entry:
  .long manifest_payload,manifest_end-manifest_payload,65001,0
version_payload:
  .incbin "version.bin"
version_end:
.balign 4
manifest_payload:
  .incbin "app.manifest"
manifest_end:
.balign 4
icon_group_payload:
  .incbin "icon-group.bin"
icon_group_end:
.balign 4
.include "icon-resources.s"
