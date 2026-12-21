/* OVL24 text rasterisation API table (libObj.so, FW 2.03 reference base 0x05d00000).
 * Three libObj TextSprite helpers are referenced by the bridge so GEN_Label
 * text is fully committed on the UI thread instead of one native present late:
 *   TextSprite::drawText()        RVA 0x626a22  VA 0x06326a23 (Thumb)
 *   TextSprite::freezeDrawText()  RVA 0x625882  VA 0x06325883 (Thumb)
 *   TextSprite text-layout/image commit helper (stock 0x6263b4, the same
 *   routine invoked by the native 0x62694e path) RVA 0x6263b4  VA 0x063263b5.
 * A reused GEN_Label keeps its previous raster image at TextSprite+0xa4;
 * setTextDirect only stages the new string at +0x98.  Calling the layout
 * commit helper between drawText() and freezeDrawText() turns the staged
 * string into the new glyph image before the UI draws the page.
 * The packer RLC1 scanner converts these absolute words into runtime
 * libObj-base relocations exactly like the existing OVL18/OVL21 API tables. */
    .syntax unified
    .thumb
    .section .text
    .balign 4
    .global ovl24_text_api
    .hidden ovl24_text_api
    .type ovl24_text_api, %object
ovl24_text_api:
    .word 0x06326a23
    .word 0x06325883
    .word 0x063263b5
    .size ovl24_text_api, .-ovl24_text_api
