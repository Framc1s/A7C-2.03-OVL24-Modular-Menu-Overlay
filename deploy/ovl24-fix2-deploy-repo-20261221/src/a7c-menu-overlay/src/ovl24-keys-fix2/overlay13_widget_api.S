/* overlay10_api_widget.S - OVL15 extra native widget API table (A7C FW 2.03).
 * Identical 7-word OVL8 whitelist; every RVA verified from 2.03 libObj dynsym.
 *   [0] 0x06313789  Widget::setFilterColor(CColor const&)
 *   [1] 0x063137a5  Widget::setLocalScale(Vector2 const&)
 *   [2] 0x05e15629  GEN_Label::setFontSize(unsigned)
 *   [3] 0x05e15603  GEN_Label::setFontStyle(unsigned)
 *   [4] 0x05e155dd  GEN_Label::setHorizontalAlign(unsigned)
 *   [5] 0x05e1572b  GEN_Label::setVerticalAlign(WGT_VerticalAlign)
 *   [6] 0x0631376d  Widget::setFilterAlpha(unsigned char)
 */
.syntax unified
.thumb
.section .text

.balign 4
.global ovl15_widget_api
.hidden ovl15_widget_api
ovl15_widget_api:
    .word 0x06313789
    .word 0x063137a5
    .word 0x05e15629
    .word 0x05e15603
    .word 0x05e155dd
    .word 0x05e1572b
    .word 0x0631376d

.section .note.GNU-stack,"",%progbits
