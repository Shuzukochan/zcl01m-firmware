#include "lang_vi.h"

#include <stddef.h>
#include <string.h>

typedef struct {
    const char *english;
    const char *vietnamese;
} lang_vi_entry_t;

/* Upper-case only: the OLED font has no lower-case glyphs. Keep each string
 * within 12 glyphs (compact 64 px) and prefer 10 or fewer (regular 64 px). */
static const lang_vi_entry_t s_vi[] = {
    /* Home menu */
    {"POWER", "CÔNG SUẤT"},
    {"T°C", "NHIỆT ĐỘ"},
    {"PRESET", "CÀI SẴN"},
    {"INFO", "THÔNG TIN"},
    {"START", "BẮT ĐẦU"},
    {"SETUP", "CÀI ĐẶT"},
    {"CLOCK", "ĐỒNG HỒ"},
    {"DELAYED", "HẸN GIỜ"},

    /* Settings menu */
    {"SETTINGS", "CÀI ĐẶT"},
    {"LANGUAGE", "NGÔN NGỮ"},
    {"SOUND", "ÂM THANH"},
    {"SHOW", "HIỆN"},
    {"SCREEN ON", "SÁNG MÀN"},
    {"SLEEP MIN", "PHÚT NGỦ"},
    {"OLED TIME", "TẮT MÀN"},
    {"TIMEZONE", "MÚI GIỜ"},
    {"FIRMWARE", "PHẦN MỀM"},
    {"FACTORY", "KHÔI PHỤC"},
    {"LIVE DATA", "SỐ LIỆU"},
    {"TIMER SCREEN", "MÀN HẸN GIỜ"},
    {"COOK MODE", "KHI NẤU"},
    {"SLEEP CLOCK", "ĐỒNG HỒ NGỦ"},
    {"VERSION", "PHIÊN BẢN"},
    {"ON", "BẬT"},
    {"OFF", "TẮT"},
    {"MIN", "PHÚT"},
    {"H", "G"},
    {"PRESS SAVE", "NHẤN LƯU"},

    /* Cooking screen */
    {"TEMP", "NHIỆT ĐỘ"},
    {"PROFILE", "CÀI SẴN"},
    {"SET %3uC", "ĐẶT %3uC"},
    {"NOW %3uC", "HIỆN %3uC"},
    {"GEAR %02u", "MỨC %02u"},
    {"OUT  %02u", "THỰC %02u"},
    {"HOLD LIMIT", "GIỚI HẠN 35"},
    {"PAUSE", "TẠM DỪNG"},
    {"SMALL", "NHỎ"},

    /* Cooking states (cooking_state_name) */
    {"SLEEP", "NGỦ"},
    {"IDLE", "SẴN SÀNG"},
    {"READY", "CHUẨN BỊ"},
    {"STARTING", "ĐANG BẬT"},
    {"COOKING", "ĐANG NẤU"},
    {"PAUSED", "TẠM DỪNG"},
    {"NO_PAN", "KHÔNG NỒI"},
    {"STOPPING", "ĐANG TẮT"},
    {"COMPLETE", "HOÀN TẤT"},
    {"FAULT", "LỖI"},

    /* Timer and delayed start */
    {"TIMER", "HẸN GIỜ"},
    {"SECONDS", "GIÂY"},
    {"MINUTES", "PHÚT"},
    {"HOURS", "GIỜ"},
    {"DISABLE?", "TẮT?"},
    {"CENTER YES", "GIỮA: CÓ"},
    {"IN", "SAU"},
    {"AT", "LÚC"},
    {"START IN", "BẬT SAU"},
    {"START AT", "BẬT LÚC"},
    {"TIME", "THỜI GIAN"},
    {"NOT SET", "CHƯA ĐẶT"},

    /* Presets */
    {"EMPTY", "TRỐNG"},
    {"STAGES", "BƯỚC"},
    {"CENTER START", "GIỮA: NẤU"},

    /* Wi-Fi */
    {"STATUS", "TRẠNG THÁI"},
    {"PASSWORD", "MẬT KHẨU"},
    {"CONNECTED", "ĐÃ KẾT NỐI"},
    {"NO LAN", "MẤT MẠNG"},
    {"CLOCK OK", "GIỜ OK"},
    {"NO CLOCK", "CHƯA CÓ GIỜ"},
    {"WI-FI SETUP", "CÀI WI-FI"},
    {"WI-FI OFF", "WI-FI TẮT"},
    {"AP READY", "AP SẴN SÀNG"},
    {"OPEN WEB", "MỞ WEB"},
    {"AP PASSWORD", "MẬT KHẨU AP"},

    /* Firmware / factory reset / warnings */
    {"PWR BOARD", "BO NGUỒN"},
    {"RESET ALL", "XÓA HẾT"},
    {"HOLD CENTER", "GIỮ NÚT GIỮA"},
    {"CANCEL", "HỦY"},
    {"FACTORY RESET", "KHÔI PHỤC"},
    {"DONE", "XONG"},
    {"RESTART", "KHỞI ĐỘNG"},
    {"WARNING", "CẢNH BÁO"},
    {"UNKNOWN", "KHÔNG RÕ"},
    {"PRESS", "NHẤN"},
    {"ANY KEY", "PHÍM BẤT KỲ"},
};

const char *lang_vi(const char *english)
{
    if (english == NULL) return "";
    for (size_t i = 0; i < sizeof(s_vi) / sizeof(s_vi[0]); ++i) {
        if (strcmp(s_vi[i].english, english) == 0) return s_vi[i].vietnamese;
    }
    return english;
}
