/* overlay10_api.S - OVL15 relocated extra state/input API + EventQueue trampoline.
 * Same 12 words as the verified OVL5D/OVL7/OVL8 table (byte-identical values). */
.syntax unified
.thumb
.section .text

.balign 4
.global ovl15_extra_api
.hidden ovl15_extra_api
ovl15_extra_api:
    .word 0x062f05ef   /* [0]  libObj +0x5f05ef  WidgetLayouter::getWidget */
    .word 0x063138a1   /* [1]  libObj +0x6138a1  Widget::Widget() */
    .word 0x0632cc49   /* [2]  libObj +0x62cc49  WidgetBase::setAnimate(bool) */
    .word 0x0632c8eb   /* [3]  libObj +0x62c8eb  WidgetBase::onAnimate() */
    .word 0x15a8a87d   /* [4]  viewUnified2 +0x4a487d getFnMenuExistenceStatus */
    .word 0x15a8a025   /* [5]  viewUnified2 +0x4a4025 getMenuExistenceStatus */
    .word 0x0632cb0d   /* [6]  libObj +0x62cb0d  WidgetBase inherited mode */
    .word 0x16158540   /* [7]  viewUnified2 +0xb72540 PAS_MenuListTab vtable+8 */
    .word 0x15a8a7e1   /* [8]  viewUnified2 +0x4a47e1 getPbExistenceStatus */
    .word 0x15a8a3bd   /* [9]  viewUnified2 +0x4a43bd getHalfShutterRelease */
    .word 0x065c2361   /* [10] libObj +0x8c2361  InfraInput::GetInstance */
    .word 0x065c2ac1   /* [11] libObj +0x8c2ac1  InfraInput::GetEventStatus */

.balign 4
.global ovl15_evq_push_trampoline
.hidden ovl15_evq_push_trampoline
.thumb_func
ovl15_evq_push_trampoline:
    b.w ovl15_fullmenu_evq_push_hook

.balign 4
.global ovl15_orig_evq_push
.hidden ovl15_orig_evq_push
.thumb_func
ovl15_orig_evq_push:
    push {r4, r7, lr}
    sub sp, #12
    add r7, sp, #0
    mov r4, r0
    str r1, [r7, #4]
    ldr pc, .L_ovl15_evq_resume
.balign 4
.L_ovl15_evq_resume:
    .word 0x0659ffe1

.section .note.GNU-stack,"",%progbits
