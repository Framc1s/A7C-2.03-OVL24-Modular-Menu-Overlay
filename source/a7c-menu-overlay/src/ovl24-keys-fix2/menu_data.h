/* menu_data.h — 仿 A7C II 菜单树（R1 骨架示意内容）
 * 口径：结构对齐差距分析 §一 与参照截图 566/567/300；
 *      566/567 可读条目（对焦区域 12 项）与 300 可读条目（快门/静音 5 项）按图转录；
 *      其余条目为同义示意（OCR 噪声大，按图不按名），不平移任何 A7C II 资源。
 * 排除：间隔拍摄（R7）、确认框（R6）、Creative Look（R5）、Fn 宫格（R3）、
 *      对焦参数修改画面（用户排除，只保留列表行）。
 */
#ifndef MENU_DATA_H
#define MENU_DATA_H

#include "menu_types.h"

/* ===== 下钻子页（ITEM_ARROW 目标，depth=1） ===== */
static const menu_item_t pg_silence_items[] = {
    {"静音模式",        "开",       ITEM_VALUE, 0, NULL},
    {"快门声",          "标准",     ITEM_VALUE, 0, NULL},
    {"快门音量",        "3",        ITEM_VALUE, 0, NULL},
};
static const menu_page_t pg_silence = {"静音模式设置", pg_silence_items, 3};

static const menu_item_t pg_antiflicker_items[] = {
    {"防闪烁",          "自动",     ITEM_VALUE, 0, NULL},
    {"快门类型优先",    "机械快门", ITEM_VALUE, 0, NULL},
};
static const menu_page_t pg_antiflicker = {"防闪烁设置", pg_antiflicker_items, 2};

static const menu_item_t pg_area_limit_items[] = {
    {"限制区域",        "关",       ITEM_VALUE, 0, NULL},
    {"限制区域选择",    "中间固定", ITEM_VALUE, 1, NULL},
};
static const menu_page_t pg_area_limit = {"对焦区域限制", pg_area_limit_items, 2};

/* ===== ① ★我的菜单 ===== */
static const menu_item_t mymenu1_items[] = {
    /* OVL8: reference page 17 (我的菜单 > 我的菜单设置) state. */
    {"添加项目",        NULL,       ITEM_ARROW, 0, NULL},
    {"排序项目",        NULL,       ITEM_ARROW, 0, NULL},
    {"删除项目",        NULL,       ITEM_ARROW, 0, NULL},
    {"删除页面",        NULL,       ITEM_ARROW, 0, NULL},
    {"全部删除",        NULL,       ITEM_ARROW, 0, NULL},
    {"我的菜单显示",    NULL,       ITEM_ARROW, 0, NULL},
};
static const menu_item_t mymenu2_items[] = {
    {"添加项目",        NULL,       ITEM_ARROW, 0, NULL},
    {"选择位置",        NULL,       ITEM_ARROW, 0, NULL},
};
static const menu_item_t mymenu3_items[] = {
    /* OVL8 keeps the total item count at 170 for the shared image layout. */
    {"我的菜单显示设置", "开",      ITEM_VALUE, 1, NULL},
};
static const menu_page_t mymenu_pages[] = {
    {"我的菜单设置", mymenu1_items, 6},
    {"我的菜单",     mymenu2_items, 2},
    {"我的菜单 2",   mymenu3_items, 1},
};

/* ===== ② 主 ===== */
static const menu_item_t main1_items[] = {
    {"程序偏移",        "±0.0",     ITEM_VALUE, 0, NULL},
    {"文件格式",        "JPEG",     ITEM_VALUE, 1, NULL},
    {"静音模式设置",    NULL,       ITEM_ARROW, 1, &pg_silence},
    {"格式化",          NULL,       ITEM_ARROW, 0, NULL}, /* 原厂确认框→R6，未接管 */
    {"拍摄模式",        "单次拍摄", ITEM_VALUE, 1, NULL},
    {"显示旋转",        "自动",     ITEM_VALUE, 0, NULL},
};
static const menu_item_t main2_items[] = {
    {"文件夹选择",      "文件夹1",  ITEM_VALUE, 0, NULL},
    {"文件名",          "DSC",      ITEM_VALUE, 0, NULL},
    {"版本",            "ILCE-7C v2.03", ITEM_VALUE, 0, NULL},
    {"法律信息",        NULL,       ITEM_ARROW, 0, NULL},
};
static const menu_item_t main3_items[] = {
    {"显示屏亮度",      "手动",     ITEM_VALUE, 1, NULL},
    {"取景器亮度",      "自动",     ITEM_VALUE, 1, NULL},
    {"网格线",          "三分线",   ITEM_VALUE, 1, NULL},
    {"直方图",          "开",       ITEM_VALUE, 1, NULL},
    {"实时取景显示",    "设置效果开", ITEM_VALUE, 1, NULL},
};
static const menu_page_t main_pages[] = {
    {"主",   main1_items, 6},
    {"文件", main2_items, 4},
    {"显示", main3_items, 5},
};

/* ===== ③ 拍摄 ===== */
static const menu_item_t shoot1_items[] = {
    {"JPEG影像尺寸",    "L:24M",    ITEM_VALUE, 1, NULL},
    {"JPEG影像质量",    "超精细",   ITEM_VALUE, 1, NULL},
    {"RAW文件类型",     "压缩",     ITEM_VALUE, 1, NULL},
    {"纵横比",          "3:2",      ITEM_VALUE, 1, NULL},
    {"长时间曝光NR",    "开",       ITEM_VALUE, 1, NULL},
    {"高ISO降噪NR",     "标准",     ITEM_VALUE, 1, NULL},
    {"色彩空间",        "sRGB",     ITEM_VALUE, 1, NULL},
    {"创意风格",        "标准",     ITEM_VALUE, 1, NULL},
    {"DRO/自动HDR",     "D-Range",  ITEM_VALUE, 1, NULL},
    {"黑电子电平",      "自动",     ITEM_VALUE, 0, NULL},
};
static const menu_item_t shoot2_items[] = {
    {"卡槽选择",        "卡槽1",    ITEM_VALUE, 1, NULL},
    {"记录静止影像",    "卡槽1",    ITEM_VALUE, 1, NULL},
    {"记录动态影像",    "卡槽1",    ITEM_VALUE, 1, NULL},
    {"切换媒体",        "自动",     ITEM_VALUE, 1, NULL},
    {"修复影像数据库",  NULL,       ITEM_ARROW, 0, NULL},
    {"格式化卡",        NULL,       ITEM_ARROW, 0, NULL}, /* 确认框→R6 */
};
static const menu_item_t shoot3_items[] = {
    {"文件序号",        "连续",     ITEM_VALUE, 0, NULL},
    {"静止影像文件名",  "DSC",      ITEM_VALUE, 0, NULL},
    {"动态影像文件名",  "C",        ITEM_VALUE, 0, NULL},
    {"空槽释放快门",    "允许",     ITEM_VALUE, 1, NULL},
};
static const menu_item_t shoot4_items[] = {
    {"照相模式",        "程序自动", ITEM_VALUE, 1, NULL},
    {"阶段曝光设置",    NULL,       ITEM_ARROW, 0, NULL},
    {"白平衡阶段曝光",  "关",       ITEM_VALUE, 0, NULL},
    {"DRO阶段曝光",     "关",       ITEM_VALUE, 0, NULL},
};
static const menu_item_t shoot5_items[] = {
    {"驱动模式",        "单次拍摄", ITEM_VALUE, 1, NULL},
    {"自拍定时",        "关",       ITEM_VALUE, 1, NULL},
    {"自拍定时(连拍)",  "关",       ITEM_VALUE, 1, NULL},
    {"连续阶段曝光",    "关",       ITEM_VALUE, 0, NULL},
    {"拍摄间隔优先",    "关",       ITEM_VALUE, 0, NULL},
};
/* 300 号页转录（拍摄 > 快门/静音） */
static const menu_item_t shoot6_items[] = {
    {"静音模式设置",    NULL,       ITEM_ARROW, 1, &pg_silence},
    {"快门类型",        "机械快门", ITEM_VALUE, 0, NULL},
    {"无镜头时释放快门", "允许",    ITEM_VALUE, 1, NULL},
    {"无存储卡时释放快门", "允许",  ITEM_VALUE, 1, NULL},
    {"防闪烁设置",      NULL,       ITEM_ARROW, 0, &pg_antiflicker},
};
static const menu_item_t shoot7_items[] = {
    {"录音",            "开",       ITEM_VALUE, 1, NULL},
    {"录音音量",        "20",       ITEM_VALUE, 1, NULL},
    {"风声抑制",        "自动",     ITEM_VALUE, 1, NULL},
    {"音频等级显示",    "开",       ITEM_VALUE, 1, NULL},
    {"耳机音量",        "10",       ITEM_VALUE, 1, NULL},
};
static const menu_page_t shoot_pages[] = {
    {"影像质量", shoot1_items, 10},
    {"媒体",     shoot2_items, 6},
    {"文件",     shoot3_items, 4},
    {"照相模式", shoot4_items, 4},
    {"拍摄模式", shoot5_items, 5},
    {"快门/静音", shoot6_items, 5},
    {"录音",     shoot7_items, 5},
};

/* ===== ④ 曝光·颜色 ===== */
static const menu_item_t expo1_items[] = {
    {"曝光补偿",        "±0.0",     ITEM_VALUE, 1, NULL},
    {"ISO",             "自动",     ITEM_VALUE, 1, NULL},
    {"ISO范围",         "100-51200", ITEM_VALUE, 1, NULL},
    {"自动ISO最小快门速度", "标准", ITEM_VALUE, 1, NULL},
    {"曝光步级",        "1/3EV",    ITEM_VALUE, 0, NULL},
    {"多框NR降噪",      "关",       ITEM_VALUE, 0, NULL},
    {"软键自定义",      NULL,       ITEM_ARROW, 0, NULL},
    {"曝光补偿(转盘)",  "开",       ITEM_VALUE, 0, NULL},
};
static const menu_item_t expo2_items[] = {
    {"白平衡模式",      "自动",     ITEM_VALUE, 1, NULL},
    {"色温/滤光片",     "5500K",    ITEM_VALUE, 1, NULL},
    {"白平衡阶段曝光",  "关",       ITEM_VALUE, 0, NULL},
    {"优先设定(人物)",  "开",       ITEM_VALUE, 1, NULL},
};
static const menu_item_t expo3_items[] = {
    {"测光模式",        "多重",     ITEM_VALUE, 1, NULL},
    {"测光阶段曝光",    "关",       ITEM_VALUE, 0, NULL},
    {"高光重点测光",    "开",       ITEM_VALUE, 1, NULL},
    {"AE-L",            "开",       ITEM_VALUE, 0, NULL},
};
static const menu_item_t expo4_items[] = {
    {"对比度",          "0",        ITEM_VALUE, 1, NULL},
    {"高光",            "0",        ITEM_VALUE, 1, NULL},
    {"阴影",            "0",        ITEM_VALUE, 1, NULL},
    {"褪色",            "0",        ITEM_VALUE, 1, NULL},
    {"饱和度",          "0",        ITEM_VALUE, 1, NULL},
    {"锐度",            "0",        ITEM_VALUE, 1, NULL},
    {"清晰度",          "0",        ITEM_VALUE, 1, NULL},
};
static const menu_page_t expo_pages[] = {
    {"曝光", expo1_items, 8},
    {"白平衡", expo2_items, 4},
    {"测光", expo3_items, 4},
    {"色调", expo4_items, 7},
};

/* ===== ⑤ AF·MF（面包屑「对焦」，566 口径） ===== */
/* 566/567 号页转录（对焦 > 对焦区域，12 项，长列表滚动素材） */
static const menu_item_t af1_items[] = {
    {"对焦区域",        "中间固定", ITEM_VALUE, 1, NULL},
    {"对焦区域限制",    NULL,       ITEM_ARROW, 1, &pg_area_limit},
    {"切换垂直和水平AF区", "关",      ITEM_DISABLED, 0, NULL},
    {"对焦边框颜色",    "白",       ITEM_VALUE, 1, NULL},
    {"AF区域注册功能",  "关",       ITEM_VALUE, 1, NULL},
    {"删除注册的AF区域", NULL,      ITEM_ARROW, 1, NULL}, /* 确认路径→原厂 */
    {"AF区域自动清除",  "关",       ITEM_VALUE, 1, NULL},
    {"跟踪时的区域显示", "关",      ITEM_VALUE, 1, NULL},
    {"AF-C区域显示",    "开",       ITEM_VALUE, 1, NULL},
    {"相位检测区域",    "关",       ITEM_VALUE, 0, NULL},
    {"对焦点的循环",    "不循环",   ITEM_VALUE, 1, NULL},
    {"AF边框移动距离",  "标准",     ITEM_VALUE, 1, NULL},
};
static const menu_item_t af2_items[] = {
    {"AF中的被摄体识别", "开",      ITEM_VALUE, 1, NULL},
    {"识别目标",        "人/动物/鸟", ITEM_VALUE, 1, NULL},
    {"切换识别目标设置", "开",      ITEM_VALUE, 1, NULL},
    {"被摄体识别框显示", "开",      ITEM_VALUE, 1, NULL},
    {"右眼/左眼选择",   "自动",     ITEM_VALUE, 1, NULL},
    {"人体姿态识别",    "开",       ITEM_VALUE, 1, NULL},
};
static const menu_item_t af3_items[] = {
    {"对焦放大",        "开",       ITEM_VALUE, 1, NULL},
    {"自动放大",        "关",       ITEM_VALUE, 1, NULL},
    {"放大对焦时间",    "2秒",      ITEM_VALUE, 1, NULL},
    {"放大初始倍率",    "1.0倍",    ITEM_VALUE, 1, NULL},
    {"放大位置",        "中心",     ITEM_VALUE, 1, NULL},
    {"对焦放大时间",    "标准",     ITEM_VALUE, 0, NULL},
};
static const menu_item_t af4_items[] = {
    {"峰值显示",        "开",       ITEM_VALUE, 1, NULL},
    {"峰值水平",        "中",       ITEM_VALUE, 1, NULL},
    {"峰值色彩",        "红",       ITEM_VALUE, 1, NULL},
};
static const menu_item_t af5_items[] = {
    {"AF-S优先级设置",  "对焦",     ITEM_VALUE, 1, NULL},
    {"AF-C优先级设置",  "平衡",     ITEM_VALUE, 1, NULL},
    {"对焦确认",        "开",       ITEM_VALUE, 1, NULL},
    {"AF辅助照明",      "自动",     ITEM_VALUE, 1, NULL},
    {"AF时人脸/眼睛优先", "开",     ITEM_VALUE, 1, NULL},
    {"预对焦",          "关",       ITEM_VALUE, 1, NULL},
};
static const menu_page_t af_pages[] = {
    {"对焦区域", af1_items, 12},
    {"被摄体识别", af2_items, 6},
    {"对焦辅助", af3_items, 6},
    {"峰值显示", af4_items, 3},
    {"对焦设置", af5_items, 6},
};

/* ===== ⑥ 播放 ===== */
static const menu_item_t play1_items[] = {
    {"播放目标",        "卡槽1",    ITEM_VALUE, 1, NULL},
    {"显示旋转",        "自动",     ITEM_VALUE, 1, NULL},
    {"放大倍率",        "1.0倍",    ITEM_VALUE, 1, NULL},
    {"放大初始倍率",    "1.0倍",    ITEM_VALUE, 1, NULL},
    {"连续播放",        "关",       ITEM_VALUE, 1, NULL},
};
static const menu_item_t play2_items[] = {
    {"保护",            NULL,       ITEM_ARROW, 1, NULL},
    {"删除",            NULL,       ITEM_ARROW, 1, NULL},
    {"删除日期范围",    NULL,       ITEM_ARROW, 0, NULL},
    {"评分",            NULL,       ITEM_ARROW, 1, NULL},
};
static const menu_item_t play3_items[] = {
    {"自动检视",        "2秒",      ITEM_VALUE, 1, NULL},
    {"显示影像信息",    "开",       ITEM_VALUE, 1, NULL},
    {"影像索引",        "开",       ITEM_VALUE, 1, NULL},
    {"幻灯片播放",      NULL,       ITEM_ARROW, 1, NULL},
    {"跳转播放",        "关",       ITEM_VALUE, 1, NULL},
};
static const menu_page_t play_pages[] = {
    {"播放显示", play1_items, 5},
    {"保护/删除", play2_items, 4},
    {"播放设置", play3_items, 5},
};

/* ===== ⑦ 网络 ===== */
static const menu_item_t net1_items[] = {
    {"网络功能",        "关",       ITEM_VALUE, 1, NULL},
    {"飞行模式",        "开",       ITEM_VALUE, 1, NULL},
    {"智能手机连接",    "关",       ITEM_VALUE, 1, NULL},
    {"Wi-Fi",           "关",       ITEM_VALUE, 1, NULL},
};
static const menu_item_t net2_items[] = {
    {"发送到计算机",    "关",       ITEM_VALUE, 1, NULL},
    {"FTP传输功能",     "关",       ITEM_VALUE, 1, NULL},
    {"传输/远程",       "关",       ITEM_VALUE, 1, NULL},
};
static const menu_item_t net3_items[] = {
    {"蓝牙功能",        "关",       ITEM_VALUE, 1, NULL},
    {"蓝牙遥控",        "关",       ITEM_VALUE, 1, NULL},
    {"配对",            NULL,       ITEM_ARROW, 0, NULL},
};
static const menu_page_t net_pages[] = {
    {"网络功能", net1_items, 4},
    {"传输",     net2_items, 3},
    {"蓝牙",     net3_items, 3},
};

/* ===== ⑧ 设置 ===== */
static const menu_item_t setup1_items[] = {
    {"显示屏亮度",      "手动",     ITEM_VALUE, 1, NULL},
    {"显示屏色温",      "标准",     ITEM_VALUE, 1, NULL},
    {"显示框",          "关",       ITEM_VALUE, 1, NULL},
    {"取景器帧率",      "标准",     ITEM_VALUE, 1, NULL},
};
static const menu_item_t setup2_items[] = {
    {"操作音",          "标准",     ITEM_VALUE, 1, NULL},
    {"操作音量",        "3",        ITEM_VALUE, 1, NULL},
    {"快门声",          "标准",     ITEM_VALUE, 1, NULL},
};
static const menu_item_t setup3_items[] = {
    {"触摸操作",        "开",       ITEM_VALUE, 1, NULL},
    {"触摸面板/Pad",    "开",       ITEM_VALUE, 1, NULL},
    {"变焦环方向",      "标准",     ITEM_VALUE, 1, NULL},
    {"转盘锁定",        "关",       ITEM_VALUE, 1, NULL},
    {"转盘方向",        "标准",     ITEM_VALUE, 1, NULL},
};
static const menu_item_t setup4_items[] = {
    {"自动关机",        "10分钟",   ITEM_VALUE, 1, NULL},
    {"自动关机温度",    "标准",     ITEM_VALUE, 1, NULL},
    {"节电检视",        "开",       ITEM_VALUE, 1, NULL},
    {"USB连接",         "自动",     ITEM_VALUE, 1, NULL},
    {"USB供电",         "开",       ITEM_VALUE, 1, NULL},
    {"语言",            "简体中文", ITEM_VALUE, 1, NULL},
    {"日期时间设置",    "2026-12-13", ITEM_VALUE, 1, NULL},
    {"区域",            "北京",     ITEM_VALUE, 1, NULL},
};
static const menu_page_t setup_pages[] = {
    {"显示", setup1_items, 4},
    {"声音", setup2_items, 3},
    {"操作", setup3_items, 5},
    {"系统", setup4_items, 8},
};

/* ===== 全景 ===== */
__attribute__((visibility("hidden")))
const menu_category_t g_menu[] = {
    {"★",      "我的菜单", 0x999999, mymenu_pages, 3},
    {"主",    "主",       0xDDDDDD, main_pages,   3},
    {"拍摄",  "拍摄",     0xCC2233, shoot_pages,  7},
    {"曝光·颜色", "曝光/颜色", 0xDD4499, expo_pages, 4},
    {"AF·MF", "对焦",     0x9933DD, af_pages,     5},
    {"播放",  "播放",     0x0066DD, play_pages,   3},
    {"网络",  "网络",     0x118833, net_pages,    3},
    {"设置",  "设置",     0x997700, setup_pages,  4},
};
__attribute__((visibility("hidden")))
const int g_menu_category_count = 8;

#endif /* MENU_DATA_H */
