/* ovl18_api.S - OVL18 relocated libObj/viewUnified2 API table + EventQueue trampoline. */
.syntax unified
.thumb
.section .text

.balign 4
.global ovl18_api
.hidden ovl18_api
ovl18_api:
    .word 0x06317025   /* [0]  WidgetSystem::sys_getInstance */
    .word 0x0631723d   /* [1]  WidgetSystem::createLayer(ID const&) */
    .word 0x06315423   /* [2]  Layer::setActive(bool) */
    .word 0x0631544d   /* [3]  Layer::setClear(bool) */
    .word 0x06327629   /* [4]  LayerBase::moveLast() */
    .word 0x0633cbfd   /* [5]  ux::core::ID::genID(char const*) */
    .word 0x06313801   /* [6]  Widget::setLayerID(ID const&) */
    .word 0x06313751   /* [7]  Widget::setLocalPos(Vector2 const&) */
    .word 0x063137c1   /* [8]  Widget::setMode(WidgetMode) */
    .word 0x06313a77   /* [9]  Widget::setParent(WidgetBase&) */
    .word 0x06313d1d   /* [10] Widget::setSize(float,float) */
    .word 0x0632cc49   /* [11] WidgetBase::setAnimate(bool) */
    .word 0x0632c8eb   /* [12] WidgetBase::onAnimate slot ref */
    .word 0x05e2ec95   /* [13] GEN_Icon::GEN_Icon() */
    .word 0x05e2ebf3   /* [14] GEN_Icon::setSize(float,float) */
    .word 0x05e2e971   /* [15] GEN_Icon::setImage(uint,bool) */
    .word 0x05e2eb75   /* [16] GEN_Icon::setInvalidImage() */
    .word 0x05e2e9bb   /* [17] GEN_Icon vtable+0x174 apply-image helper */
    .word 0x05e2eb65   /* [18] GEN_Icon vtable+0x15c -> Sprite::update */
    .word 0x0655df3b   /* [19] libra::CreateImageParam::CreateImageParam(u16,u16,int) */
    .word 0x0631086d   /* [20] ResourceManager::createImage(param const&,ImageData*) */
    .word 0x06310b51   /* [21] ResourceManager::getImageSize(uint,u16&,u16&) */
    .word 0x0655a717   /* [22] libra::ImageData::ImageData() */
    .word 0x0655a857   /* [23] libra::ImageData::~ImageData() */
    .word 0x0655a95b   /* [24] ImageData::getResID() */
    .word 0x0655aa07   /* [25] ImageData::getWidth() */
    .word 0x0655a9eb   /* [26] ImageData::getHeight() */
    .word 0x0655a881   /* [27] ImageData::getPixelFormat() */
    .word 0x0655a785   /* [28] ImageData::sys_getImageData() */
    .word 0x0634118d   /* [29] GraphicsImage::sys_getInternalObject(void*) */
    .word 0x06384ea5   /* [30] GRM_bitmapWriteLockBits */
    .word 0x06384eb5   /* [31] GRM_bitmapWriteUnlockBits */
    .word 0x05e0daf0   /* [32] libObj PLT open (ARM, even) */
    .word 0x05e0fa40   /* [33] libObj PLT read (ARM, even) */
    .word 0x05e0e3d0   /* [34] libObj PLT lseek (ARM, even) */
    .word 0x05e09808   /* [35] libObj PLT close (ARM, even) */
    .word 0x05e085f0   /* [36] libObj PLT write (ARM, even) */
    .word 0x05e0faac   /* [37] libObj PLT stella_print_log (ARM, even) */
    .word 0x05e0a1ac   /* [38] libObj PLT malloc (ARM, even) */
    .word 0x05e0d74c   /* [39] libObj PLT free (ARM, even) */
    .word 0x05e4ce0d   /* [40] AppWidgetBase::createOwnList() */
    .word 0x05e4d423   /* [41] AppWidgetBase::pushOwnListItem(AppWidgetBase*) */
    .word 0x05e4d3d5   /* [42] AppWidgetBase::deleteOwnList() */
    /* viewUnified2 reference VAs = 0x155e6000 + stock ELF VA (+1 Thumb) */
    .word 0x15dcbb21   /* [43] PAS_FooterGuide ctor (ELF 0x7e5b20, Thumb) */
    .word 0x15dcbab9   /* [44] PAS_FooterGuide dtor (ELF 0x7e5ab8, Thumb) */
    .word 0x15dcba49   /* [45] PAS_FooterGuide layout/setSize (ELF 0x7e5a48, Thumb) */
    .word 0x15dcba25   /* [46] PAS_FooterGuide setImage thunk (ELF 0x7e5a24, Thumb) */
    .word 0x06312dcb   /* [47] GraphicsEngine::updateResource() */

.section .note.GNU-stack,"",%progbits
