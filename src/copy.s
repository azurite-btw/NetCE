; void copy_forward(void *dst, const void *src, size_t n)
; Copies at least one byte, always from the first to the last. If dst is just after src, this repeats what
; is between them.

	.assume	adl = 1
	.section	.text._copy_forward, "ax", @progbits
	.global	_copy_forward

_copy_forward:
	ld	iy, 0
	add	iy, sp
	ld	de, (iy + 3)
	ld	hl, (iy + 6)
	ld	bc, (iy + 9)
	ldir
	ret
