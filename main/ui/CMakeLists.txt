SET(SOURCES screens/ui_screenPump.c
    screens/ui_screenCalib.c
    screens/ui_ScreenWiFi.c
    screens/ui_AccessSetting.c
    ui.c
    components/ui_comp_hook.c
    ui_helpers.c
    ui_events.c
    images/ui_img_battery_png.c
    images/ui_img_company_header_png.c
    images/ui_img_piston_tim_e_png.c
    images/ui_img_piston_tim_b_png.c
    images/ui_img_icn_settings_png.c
    images/ui_img_icn_wifi_png.c
    images/ui_img_thingsboard_32_png.c
    images/ui_img_charts_32_png.c
    images/ui_img_dig0_png.c
    images/ui_img_dig1_png.c
    images/ui_img_dig2_png.c
    images/ui_img_dig3_png.c
    images/ui_img_dig4_png.c
    images/ui_img_dig5_png.c
    images/ui_img_dig6_png.c
    images/ui_img_dig7_png.c
    images/ui_img_dig8_png.c
    images/ui_img_dig9_png.c
    images/ui_img_digbck_png.c
    images/ui_img_digenter_png.c
    images/ui_img_returnmain_png.c
    images/ui_img_start_png.c
    images/ui_img_stop_png.c
    images/ui_img_elong01sec__png.c
    images/ui_img_retract_png.c
    images/ui_img_save_png.c
    fonts/ui_font_Consola_44.c
    fonts/ui_font_Consola_84.c)

add_library(ui ${SOURCES})
