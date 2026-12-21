/* ovl18_api.h - OVL18 stock-composite image lifecycle: relocated API contract.
 *
 * Each .word in ovl18_api.S is a REFERENCE-LAYOUT virtual address:
 *   libObj:        0x05d00000 + raw dynsym st_value
 *   viewUnified2:  0x155e6000 + stock ELF virtual address (+1 for Thumb entry)
 * SMOD v2 RLC1 applies bias = runtime_library_base - reference_base per library.
 * No runtime address is hard-coded here.
 */
#ifndef OVL18_API_H
#define OVL18_API_H

#include <stdint.h>

enum ovl18_api_index {
    OVL18_API_SYS_GET_INSTANCE = 0,    /* WidgetSystem::sys_getInstance */
    OVL18_API_CREATE_LAYER,            /* WidgetSystem::createLayer(ID const&) */
    OVL18_API_LAYER_SET_ACTIVE,        /* Layer::setActive(bool) */
    OVL18_API_LAYER_SET_CLEAR,         /* Layer::setClear(bool) */
    OVL18_API_LAYER_MOVE_LAST,         /* LayerBase::moveLast() */
    OVL18_API_ID_GEN,                  /* ux::core::ID::genID(char const*) */
    OVL18_API_WIDGET_SET_LAYER,        /* Widget::setLayerID(ID const&) */
    OVL18_API_WIDGET_SET_POS,          /* Widget::setLocalPos(Vector2 const&) */
    OVL18_API_WIDGET_SET_MODE,         /* Widget::setMode(WidgetMode) */
    OVL18_API_WIDGET_SET_PARENT,       /* Widget::setParent(WidgetBase&) */
    OVL18_API_WIDGET_SET_SIZE,         /* Widget::setSize(float,float) */
    OVL18_API_WIDGET_SET_ANIMATE,      /* WidgetBase::setAnimate(bool) */
    OVL18_API_WIDGET_ON_ANIMATE_REF,   /* WidgetBase::onAnimate slot value */
    OVL18_API_ICON_CTOR,               /* GEN_Icon::GEN_Icon() */
    OVL18_API_ICON_SET_SIZE,           /* GEN_Icon::setSize(float,float) */
    OVL18_API_ICON_SET_IMAGE,          /* GEN_Icon::setImage(uint,bool) */
    OVL18_API_ICON_SET_INVALID,        /* GEN_Icon::setInvalidImage() */
    OVL18_API_ICON_APPLY_IMAGE,        /* GEN_Icon vtable+0x174 apply helper */
    OVL18_API_ICON_SPRITE_UPDATE,      /* GEN_Icon vtable+0x15c -> Sprite::update */
    OVL18_API_CREATE_IMAGE_PARAM_CTOR, /* libra::CreateImageParam::CreateImageParam(u16,u16,int) */
    OVL18_API_RESMGR_CREATE_IMAGE,     /* ResourceManager::createImage(param const&, ImageData*) */
    OVL18_API_RESMGR_GET_IMAGE_SIZE,   /* ResourceManager::getImageSize(uint,u16&,u16&) */
    OVL18_API_IMAGEDATA_CTOR,          /* libra::ImageData::ImageData() */
    OVL18_API_IMAGEDATA_DTOR,          /* libra::ImageData::~ImageData() */
    OVL18_API_IMAGEDATA_GET_RESID,     /* ImageData::getResID() */
    OVL18_API_IMAGEDATA_GET_WIDTH,     /* ImageData::getWidth() */
    OVL18_API_IMAGEDATA_GET_HEIGHT,    /* ImageData::getHeight() */
    OVL18_API_IMAGEDATA_GET_PIXFMT,    /* ImageData::getPixelFormat() */
    OVL18_API_IMAGEDATA_GET_GFX,       /* ImageData::sys_getImageData() */
    OVL18_API_GFX_GET_INTERNAL,        /* GraphicsImage::sys_getInternalObject(void*) */
    OVL18_API_BMP_WRITE_LOCK,          /* GRM_bitmapWriteLockBits */
    OVL18_API_BMP_WRITE_UNLOCK,        /* GRM_bitmapWriteUnlockBits */
    OVL18_API_LIBOBJ_OPEN,             /* libObj PLT open (ARM, even) */
    OVL18_API_LIBOBJ_READ,             /* libObj PLT read (ARM, even) */
    OVL18_API_LIBOBJ_LSEEK,            /* libObj PLT lseek (ARM, even) */
    OVL18_API_LIBOBJ_CLOSE,            /* libObj PLT close (ARM, even) */
    OVL18_API_LIBOBJ_WRITE,            /* libObj PLT write (ARM, even) */
    OVL18_API_LIBOBJ_STELLA_LOG,       /* libObj PLT stella_print_log (ARM, even) */
    OVL18_API_LIBOBJ_MALLOC,           /* libObj PLT malloc (ARM, even) */
    OVL18_API_LIBOBJ_FREE,             /* libObj PLT free (ARM, even) */
    OVL18_API_APPWIDGET_CREATE_OWNLIST,/* AppWidgetBase::createOwnList() */
    OVL18_API_APPWIDGET_PUSH_OWNITEM,  /* AppWidgetBase::pushOwnListItem(AppWidgetBase*) */
    OVL18_API_APPWIDGET_DELETE_OWNLIST,/* AppWidgetBase::deleteOwnList() */
    OVL18_API_FOOTER_CTOR,             /* PAS_FooterGuide::PAS_FooterGuide() (viewUnified2) */
    OVL18_API_FOOTER_DTOR,             /* PAS_FooterGuide::~PAS_FooterGuide() (viewUnified2) */
    OVL18_API_FOOTER_LAYOUT,           /* PAS_FooterGuide::setSize(float,float) (viewUnified2) */
    OVL18_API_FOOTER_SET_IMAGE,        /* PAS_FooterGuide::setImage(uint) thunk (viewUnified2) */
    OVL18_API_GFX_UPDATE_RESOURCE,     /* GraphicsEngine::updateResource() */
    OVL18_API_COUNT
};

extern const uint32_t ovl18_api[OVL18_API_COUNT] __attribute__((visibility("hidden")));

#define OVL18_API_PTR(i) ((uintptr_t)ovl18_api[(i)])

#endif /* OVL18_API_H */
