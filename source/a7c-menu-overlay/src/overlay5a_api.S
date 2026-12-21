/* overlay5a_api.S — OVL-5A presentation-only relocated libObj API table.
 *
 * A7C FW 2.03 dynsym RVAs in reference layout (libObj.so ref base 0x05d00000).
 * OVL-5A installs NO hooks and ships NO trampoline and NO touch/key APIs:
 *   - slot 2 (getMousePosInFramebuffer) is zero and never relocated
 *   - slots 18..21 are zero (no _Znwj / Event / EventManager / g_pEvtMgr)
 * core.c reloc_apply() relocates only non-zero words inside the libObj range.
 */
.syntax unified
.thumb
.section .text

.balign 4
.global ov_libobj_api
.hidden ov_libobj_api
ov_libobj_api:
    .word 0x06317025   /* [0]  WidgetSystem::sys_getInstance */
    .word 0x0631723d   /* [1]  WidgetSystem::createLayer(ID const&) */
    .word 0x00000000   /* [2]  touch API DISABLED in OVL-5A */
    .word 0x06315423   /* [3]  Layer::setActive(bool) */
    .word 0x0631544d   /* [4]  Layer::setClear(bool) */
    .word 0x06327629   /* [5]  LayerBase::moveLast() */
    .word 0x0633cbfd   /* [6]  ux::core::ID::genID(char const*) */
    .word 0x05e64271   /* [7]  GEN_Panel::GEN_Panel() */
    .word 0x05e646b3   /* [8]  GEN_Panel::setSize(float,float) */
    .word 0x05e641a9   /* [9]  GEN_Panel::setColorDirect(CColor const&) */
    .word 0x05e64697   /* [10] GEN_Panel::setEdgeSize(float,float) */
    .word 0x05e64173   /* [11] GEN_Panel::setEdgeColorDirect(CColor const&) */
    .word 0x05e159e1   /* [12] GEN_Label::GEN_Label() */
    .word 0x05e16021   /* [13] GEN_Label::setSize(float,float) */
    .word 0x05e1556f   /* [14] GEN_Label::setTextDirect(char const*) */
    .word 0x05e1564f   /* [15] GEN_Label::setFont(unsigned) */
    .word 0x06313801   /* [16] Widget::setLayerID(ID const&) */
    .word 0x06313751   /* [17] Widget::setLocalPos(Vector2 const&) */
    .word 0x00000000   /* [18] key synthesis DISABLED (no touch/key dispatch) */
    .word 0x00000000   /* [19] Event ctor DISABLED */
    .word 0x00000000   /* [20] EventManager::push DISABLED */
    .word 0x00000000   /* [21] g_pEvtMgr DISABLED */

.section .note.GNU-stack,"",%progbits