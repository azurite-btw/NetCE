; void image_draw(uint8_t *dst, const uint8_t *src, uint8_t pairs, uint8_t rows, uint8_t color, int skip)
; Draws an image with two pixels per byte, the left one in the upper half. color is the palette entry of
; its color 0, a multiple of 16. skip is what remains of each row of the 320-pixel-wide buffer.

	.assume	adl = 1
	.section	.data._image_draw, "ax", @progbits	; In RAM, also in the app. Flash is slower.
	.global	_image_draw

_image_draw:
	ld	iy, 0
	add	iy, sp
	ld	de, (iy + 3)		; dst
	ld	hl, (iy + 6)		; src
	ld	c, (iy + 15)		; color
.Lrow:
	ld	b, (iy + 9)		; pairs
.Lpair:
	ld	a, (hl)
	rrca
	rrca
	rrca
	rrca
	and	a, 15
	or	a, c
	ld	(de), a
	inc	de
	ld	a, (hl)
	and	a, 15
	or	a, c
	ld	(de), a
	inc	de
	inc	hl
	djnz	.Lpair
	ex	de, hl
	push	bc
	ld	bc, (iy + 18)		; skip
	add	hl, bc
	pop	bc
	ex	de, hl
	dec	(iy + 12)		; rows
	jr	nz, .Lrow
	ret
