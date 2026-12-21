/* The source boot page is provisioned separately. Never include it in the image. */
_probe_boot = 0x08003800;
ASSERT(LOADADDR(.data) + SIZEOF(.data) <= _probe_boot, "LC3103 source overlaps boot page")
