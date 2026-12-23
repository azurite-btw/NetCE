; void glyph_draw(uint8_t *dst, const uint8_t *rows, uint8_t height, uint8_t color)
; Draws the set pixels of one character to a 320-pixel-wide buffer. Drawing nothing for the
; background, and stopping at the last set pixel of each row, makes this much faster than GraphX.

	.assume	adl = 1
	.section	.data._glyph_draw, "ax", @progbits	; In RAM, also in the app. Flash is slower.
	.global	_glyph_draw

_glyph_draw:
	ld	iy, 0
	add	iy, sp
	push	ix
	ld	hl, (iy + 3)		; dst
	ld	ix, (iy + 6)		; rows
	ld	b, (iy + 9)		; height
	ld	c, (iy + 12)		; color
	ld	de, 320
.Lrow:
	ld	a, (ix)
	inc	ix
	or	a, a
	jr	z, .Lnext
	push	hl
.Lpixel:
	add	a, a			; The next pixel is now in carry. Zero means no more pixels.
	jr	nc, .Lclear
	ld	(hl), c
.Lclear:
	inc	hl			; Does not change the flags.
	jr	nz, .Lpixel
	pop	hl
.Lnext:
	add	hl, de
	djnz	.Lrow
	pop	ix
	ret
