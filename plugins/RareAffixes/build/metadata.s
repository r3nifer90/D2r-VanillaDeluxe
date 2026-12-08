.section .rsrc,"dr"
root:
.long 0,0
.short 0,0,0,1
.long 10,0x80000000+(type-root)
type:
.long 0,0
.short 0,0,0,1
.long 1001,0x80000000+(lang-root)
lang:
.long 0,0
.short 0,0,0,1
.long 0x409,entry-root
entry:
.rva abi
.long 4,0,0
abi:
.long 4
