SECTIONS {
 .legacy_entry 0x3ed5a0 : { *(.legacy_entry) }
 .legacy_exit  0x3ed5d0 : { *(.legacy_exit) }
 .class_tail   0x3ed64b : { *(.class_tail) }
 .legacy_roll  0x3ed7b4 : { *(.legacy_roll) }
 ASSERT(SIZEOF(.legacy_entry) <= 32, "entry exceeds known span")
 ASSERT(SIZEOF(.legacy_exit) <= 48, "exit exceeds known span")
 ASSERT(SIZEOF(.class_tail) <= 127, "class selector exceeds known span")
 ASSERT(SIZEOF(.legacy_roll) <= 60, "roll exceeds known span")
}
