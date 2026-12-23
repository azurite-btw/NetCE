; void *user_memory_take(size_t size)
; Takes RAM after the program's libraries, which the startup code of an app frees at the end.
; Returns NULL if there is not enough. Only for the app: it has no variables of its own there.

	.assume	adl = 1
	.section	.text._user_memory_take, "ax", @progbits
	.global	_user_memory_take

	.equ	ti.flags, 0xD00080
	.equ	ti.asm_prgm_size, 0xD0118C
	.equ	ti.userMem, 0xD1A881
	.equ	ti.EnoughMem, 0x02051C
	.equ	ti.InsertMem, 0x020514

_user_memory_take:
	pop	de
	pop	hl			; size
	push	hl
	push	de
	push	ix
	ld	iy, ti.flags
	push	hl
	call	ti.EnoughMem		; hl = size. Sets carry if there is less.
	pop	hl
	jr	c, .Lnone
	push	hl
	ld	de, (ti.asm_prgm_size)
	ld	hl, ti.userMem
	add	hl, de
	ex	de, hl
	pop	hl
	push	hl
	push	de
	call	ti.InsertMem		; hl = size, de = address
	pop	de
	pop	bc
	ld	hl, (ti.asm_prgm_size)
	add	hl, bc
	ld	(ti.asm_prgm_size), hl
	ex	de, hl
	pop	ix
	ret
.Lnone:
	pop	ix
	or	a, a
	sbc	hl, hl
	ret
